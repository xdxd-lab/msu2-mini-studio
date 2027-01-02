#include "msu2app/controller.hpp"
#include "msu2app/flash.hpp"
#include "msu2app/serial_guard.hpp"
#include "msu2/delta.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <iterator>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <streambuf>
#include <unistd.h>

using namespace std::chrono_literals;
namespace {
void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template<class F> void wait_until(F predicate, std::chrono::seconds timeout=5s) {
    const auto deadline=std::chrono::steady_clock::now()+timeout;
    while (!predicate()) {
        if (std::chrono::steady_clock::now()>deadline) throw std::runtime_error("offline edge test wait timed out");
        std::this_thread::sleep_for(2ms);
    }
}
// A deliberately delayed reply belongs to the first transport. The second
// transport never generates a reply of its own for its first window.
struct RecoveryProbe {
    bool deliver_old=false;
    std::vector<std::uint8_t> held, payload;
    unsigned delivered=0;
};
struct Shared {
    std::unique_ptr<RecoveryProbe> probe;
    std::atomic<unsigned> opens{0}, leases{0}, windows{0}, reads{0}, erases{0}, commits{0};
    std::atomic<unsigned> write_calls{0}, payload_writes{0}, payload_bytes{0}, idle_banners{0}, protocol_before_idle_banner{0};
    std::atomic<unsigned> fail_windows{0};
    std::atomic<unsigned> fail_window_number{0};
    std::atomic<unsigned> malformed_window_number{0};
    std::atomic<bool> hold_failed_window{false}, failed_window_ready{false}, hold_reopen{false};
    std::atomic<bool> fail_recovery_payload_after_chunk{false};
    std::atomic<bool> fail_payload_after_chunk{false};
    std::atomic<unsigned> queue_residual_after_payload_window{0};
    std::atomic<unsigned> destroyed_transports{0}, overlapping_leases{0};
    std::atomic<bool> fail_every_window{false}, fail_backup{false}, hold_read{false}, read_started{false};
    std::atomic<bool> hold_window{false}, window_started{false}, hold_commit{false}, commit_started{false};
    std::atomic<unsigned> late_ack_mode{0};
    std::atomic<bool> recovery_handshake_seen{false};
    std::atomic<bool> recovery_echo_seen{false};
    std::atomic<unsigned> captures_after_recovery_echo{0};
    std::atomic<unsigned> delivered_late_acks{0};
    std::atomic<bool> fail_recovery_handshake{false};
    std::atomic<unsigned> fail_handshakes{0};
    std::atomic<bool> fail_first_handshake{false}, hold_handshake{false};
    std::atomic<unsigned> handshake_writes{0}, identity_calls{0};
    std::atomic<unsigned> full_windows{0};
    std::string identity="fake-device";
    std::vector<std::string> identity_script;
    std::atomic<bool> silent_open{false}, collide_handshake{false}; // no broadcast after opening; a broadcast instead of the echo
    std::atomic<bool> allow_idle_banner{false}, idle_read_started{false};
    std::atomic<unsigned> source_fail_at{1000000};
    std::atomic<unsigned> source_calls{0}, source_delay_ms{0};
    bool scripted_source=false;
    msu2::Image source_base, source_changed;
    bool flash=false, sector_erase=false;
    std::mutex mutex;
    std::vector<std::pair<unsigned,std::vector<std::uint8_t>>> window_packets;
    std::vector<std::pair<unsigned,std::vector<std::uint8_t>>> payload_frames;
    std::vector<std::vector<std::size_t>> payload_lengths; // write lengths, one list per acknowledged window
    std::vector<msu2::Image> captures_started_after_recovery_echo;
    std::vector<std::uint8_t> memory=std::vector<std::uint8_t>(msu2app::flash_total_bytes,0xAA);
};

class DiagnosticGate final:public std::stringbuf {
public:
    void arm(){std::lock_guard<std::mutex> lock(mutex_);armed_=true;}
    bool wait_blocked(){std::unique_lock<std::mutex> lock(mutex_);return wake_.wait_for(lock,5s,[&]{return entered_;});}
    void release(){std::lock_guard<std::mutex> lock(mutex_);released_=true;wake_.notify_all();}
    std::atomic<unsigned> flushes{0},active{0};
    std::atomic<bool> timed_out{false};
protected:
    int sync() override {
        Active active_flush(active);
        std::unique_lock<std::mutex> lock(mutex_);
        if(armed_&&!entered_){entered_=true;wake_.notify_all();if(!wake_.wait_for(lock,15s,[&]{return released_;})){timed_out=true;return -1;}}
        ++flushes;
        return 0;
    }
private:
    struct Active {std::atomic<unsigned>& value;explicit Active(std::atomic<unsigned>& v):value(v){++value;}~Active(){--value;}};
    std::mutex mutex_;std::condition_variable wake_;bool armed_=false,entered_=false,released_=false;
};

constexpr auto diagnostic_overflow_warning="診斷緩衝已滿，部分診斷事件遺失";
struct Fake final:msu2::Transport {
    std::shared_ptr<Shared> shared;
    std::deque<std::uint8_t> incoming{0,'M','S','N','0','1'};
    std::array<std::uint8_t,256> staging{};
    std::thread::id owner=std::this_thread::get_id();
    std::chrono::steady_clock::time_point last_tx=std::chrono::steady_clock::now();
    bool idle_banner_delivered=false;
    bool payload_expected=false;
    bool deferred_late_ack=false;
    unsigned polls_after_echo=0;
    bool probing_window=false;
    unsigned instance;
    unsigned accepted_payload_chunks=0;
    explicit Fake(std::shared_ptr<Shared> s):shared(std::move(s)),instance(++shared->opens) {
        if(instance>1&&shared->destroyed_transports.load()!=instance-1)throw std::runtime_error("old fake transport was not destroyed before recovery open");
        if(shared->leases.load()!=1)++shared->overlapping_leases;
        if(shared->silent_open)incoming.clear();
        if(instance>1&&shared->hold_reopen)gate(shared->hold_reopen);
        if(instance>1&&(shared->late_ack_mode.load()&1u))incoming.insert(incoming.begin(),{2,3});
    }
    ~Fake() override {++shared->destroyed_transports;}
    void require_owner() { check(owner==std::this_thread::get_id(),"transport must remain on its worker thread"); }
    std::size_t read(std::uint8_t* out,std::size_t capacity,msu2::Milliseconds timeout) override {
        require_owner();
        // The first poll after the echo is the handshake tail check. Deliver on
        // the second, which is the precheck of the next display window.
        if(deferred_late_ack&&!timeout.count()&&incoming.empty()&&++polls_after_echo==2){
            const msu2::Command late{2,3,7,0,0,0};reply(late.data());deferred_late_ack=false;++shared->delivered_late_acks;
        }
        if(probing_window&&shared->probe->deliver_old&&!shared->probe->delivered){
            auto& probe=*shared->probe;
            check(incoming.empty()&&probe.held.size()==6&&capacity>=6,"invalid deferred ACK input");
            std::copy(probe.held.begin(),probe.held.end(),out);
            ++probe.delivered;
            return probe.held.size();
        }
        if(incoming.empty()&&std::chrono::steady_clock::now()-last_tx>=4500ms){
            shared->idle_read_started=true;
            if(shared->allow_idle_banner&&!idle_banner_delivered){
                incoming.insert(incoming.end(),{0,'M','S','N','0','1'});
                idle_banner_delivered=true;++shared->idle_banners;
            }
        }
        if(incoming.empty()) {std::this_thread::sleep_for(std::min(timeout,msu2::Milliseconds{1}));return 0;}
        const auto count=std::min(capacity,incoming.size());
        for(std::size_t i=0;i<count;++i){out[i]=incoming.front();incoming.pop_front();}
        for(std::size_t i=0;i+4<count;++i)if(out[i]=='M'&&out[i+1]=='S'&&out[i+2]=='N'&&out[i+3]=='C'&&out[i+4]=='N'&&instance>1)shared->recovery_echo_seen=true;
        return count;
    }
    void discard_input() override {require_owner();incoming.clear();}
    void reply(const std::uint8_t* bytes) {incoming.insert(incoming.end(),bytes,bytes+6);}
    void gate(std::atomic<bool>& held){
        const auto deadline=std::chrono::steady_clock::now()+5s;
        while(held){
            if(std::chrono::steady_clock::now()>deadline)throw std::runtime_error("fake operation gate was not released");
            std::this_thread::sleep_for(1ms);
        }
    }
    void write_all(const std::uint8_t* bytes,std::size_t count,msu2::Milliseconds) override {
        require_owner();
        ++shared->write_calls;
        if(std::chrono::steady_clock::now()-last_tx>=4500ms&&!idle_banner_delivered)
            ++shared->protocol_before_idle_banner;
        last_tx=std::chrono::steady_clock::now();idle_banner_delivered=false;
        if(count==18&&bytes[0]==2&&bytes[1]==0&&bytes[6]==2&&bytes[7]==1&&bytes[12]==2&&bytes[13]==3){
            probing_window=false;
            payload_expected=false;
            ++shared->windows;
            if(bytes[2]==0&&bytes[3]==0&&bytes[4]==0&&bytes[5]==0&&bytes[8]==0&&bytes[9]==160&&bytes[10]==0&&bytes[11]==80)++shared->full_windows;
            {std::lock_guard<std::mutex> lock(shared->mutex);shared->window_packets.emplace_back(instance,std::vector<std::uint8_t>(bytes,bytes+count));}
            shared->window_started=true;gate(shared->hold_window);
            if(shared->probe&&shared->windows<=2){
                check(instance==shared->windows,"probe requires one window on each connection");
                if(instance==1)shared->probe->held.assign(bytes+12,bytes+18);
                else probing_window=true;
                return;
            }
            if(shared->fail_every_window)return;
            if(shared->fail_window_number&&shared->windows==shared->fail_window_number){
                if(shared->hold_failed_window){
                    shared->failed_window_ready=true;
                    gate(shared->hold_failed_window);
                }
                return;
            }
            if(shared->malformed_window_number&&shared->windows==shared->malformed_window_number){
                const msu2::Command malformed{8,1,0,0,0,0x1b};reply(malformed.data());return;
            }
            if(shared->fail_windows){--shared->fail_windows;return;}
            payload_expected=true;
            {std::lock_guard<std::mutex> lock(shared->mutex);shared->payload_frames.emplace_back(instance,std::vector<std::uint8_t>{});shared->payload_lengths.emplace_back();}
            const msu2::Command response{2,3,7,0,0,0};reply(response.data());return;
        }
        if(count==6&&std::equal(bytes,bytes+count,msu2::handshake_command.begin())){
            payload_expected=false;
            ++shared->handshake_writes;
            if(shared->collide_handshake){const msu2::Command banner{0,'M','S','N','0','1'};reply(banner.data());return;}
            if(instance==1&&shared->fail_first_handshake)return;
            if(instance>1){shared->recovery_handshake_seen=true;gate(shared->hold_handshake);
                const msu2::Command late{2,3,7,0,0,0};
                if(shared->fail_recovery_handshake)return;
                if(shared->fail_handshakes){--shared->fail_handshakes;reply(late.data());return;}
                const auto mode=shared->late_ack_mode.load();
                if(mode&2u)for(int i=0;i<3;++i)incoming.push_back(bytes[i]);
                if(mode&2u)incoming.insert(incoming.end(),{2,3});
                if(mode&2u)for(int i=3;i<6;++i)incoming.push_back(bytes[i]);
                else reply(bytes);
                if(mode&4u)deferred_late_ack=true;
                return;
            }
            reply(bytes);return;
        }
        // Count writes even when the fake never acknowledged this window.
        if(probing_window){
            auto& data=shared->probe->payload;
            data.insert(data.end(),bytes,bytes+count);
            return;
        }
        if(payload_expected){
            if(shared->fail_payload_after_chunk&&accepted_payload_chunks>=1)throw std::runtime_error("simulated partial payload write failure");
            if(shared->fail_recovery_payload_after_chunk&&instance>1&&accepted_payload_chunks>=1)throw std::runtime_error("simulated recovery payload write failure");
            ++accepted_payload_chunks;++shared->payload_writes;shared->payload_bytes+=count;
            if(shared->queue_residual_after_payload_window==shared->windows){
                shared->queue_residual_after_payload_window=0;
                incoming.insert(incoming.end(),{2,3,7,0,0,0});
            }
            std::lock_guard<std::mutex> lock(shared->mutex);
            if(!shared->payload_lengths.empty())shared->payload_lengths.back().push_back(count);
            if(!shared->payload_frames.empty()&&shared->payload_frames.back().first==instance)shared->payload_frames.back().second.insert(shared->payload_frames.back().second.end(),bytes,bytes+count);
            return;
        }
        if(!shared->flash)return;
        check(count%6==0,"flash command must be six-byte aligned");
        for(std::size_t i=0;i<count;i+=6){const auto* c=bytes+i;
            if(c[0]==4){check(c[1]<64,"flash staging index");std::copy_n(c+2,4,staging.begin()+c[1]*4);}
            else if(c[0]==3&&c[1]==0){
                const auto n=++shared->reads;
                shared->read_started=true;
                gate(shared->hold_read);
                if(shared->fail_backup&&n==10&&shared->erases==0)throw std::runtime_error("simulated backup read failure");
                const auto address=(unsigned(c[2])<<16)|(unsigned(c[3])<<8)|c[4];
                const msu2::Command response{3,0,c[2],c[3],c[4],shared->memory.at(address)};reply(response.data());
            } else if(c[0]==3&&c[1]==2){
                ++shared->erases;const auto page=(unsigned(c[2])<<8)|c[3];const auto pages=(unsigned(c[4])<<8)|c[5];
                const auto first=shared->sector_erase?(page/16)*16:page;
                const auto end=shared->sector_erase?((page+pages+15)/16)*16:page+pages;
                std::fill(shared->memory.begin()+first*256,shared->memory.begin()+end*256,0xFF);reply(c);
            } else if(c[0]==3&&c[1]==3){
                ++shared->commits;const auto page=(unsigned(c[2])<<16)|(unsigned(c[3])<<8)|c[4];
                std::copy(staging.begin(),staging.end(),shared->memory.begin()+page*256);
                shared->commit_started=true;gate(shared->hold_commit);reply(c);
            }
        }
    }
};
msu2app::Dependencies dependencies(const std::shared_ptr<Shared>& shared){
    msu2app::Dependencies d;
    d.lease=[shared](const std::string&)->std::shared_ptr<void>{
        ++shared->leases;
        return std::shared_ptr<void>(new int(0),[shared](void* p){--shared->leases;delete static_cast<int*>(p);});
    };
    d.transport=[shared](const std::string&)->std::unique_ptr<msu2::Transport>{return std::make_unique<Fake>(shared);};
    d.source=[shared](const msu2app::Settings& s,unsigned id){
        const bool started_after_echo=shared->recovery_echo_seen.load();
        if(id>=shared->source_fail_at)throw std::runtime_error("simulated source capture failure");
        std::this_thread::sleep_for(std::chrono::milliseconds(shared->source_delay_ms.load()));
        ++shared->source_calls;
        if(started_after_echo)++shared->captures_after_recovery_echo;
        auto image=shared->scripted_source?(id==0?shared->source_base:shared->source_changed):
                   (s.prepared_image?*s.prepared_image:msu2::make_pattern("moving",id));
        if(started_after_echo){std::lock_guard<std::mutex> lock(shared->mutex);shared->captures_started_after_recovery_echo.push_back(image);}
        return image;
    };
    d.device_identity=[shared](const std::string&){
        const auto n=shared->identity_calls++;
        return n<shared->identity_script.size()?shared->identity_script[n]:shared->identity;
    };
    return d;
}
msu2app::Settings settings(){
    msu2app::Settings s;s.port="/dev/offline-edge-msu2";s.source="moving";s.fps=30;s.timeout_ms=20;s.hold_open_ms=0;return s;
}
std::string read_file(const std::filesystem::path& path){
    std::ifstream input(path,std::ios::binary);check(bool(input),"expected evidence file missing");
    return std::string(std::istreambuf_iterator<char>(input),{});
}
void wait_idle(const msu2app::Controller& app,std::chrono::seconds timeout=8s){wait_until([&]{return !app.snapshot().busy;},timeout);}
bool full_window(const std::vector<std::uint8_t>& b){return b[2]==0&&b[3]==0&&b[4]==0&&b[5]==0&&b[8]==0&&b[9]==160&&b[10]==0&&b[11]==80;}
// Call after the worker is idle. settings.auto_reconnect is set in most callers
// to show that the legacy preference cannot reopen a latched connection.
void check_latched(const msu2app::Controller& app,const Shared& shared,unsigned opens){
    const auto state=app.snapshot();
    check(state.guard_stopped&&!state.guard_reason.empty()&&state.message==state.guard_reason,"failure must latch the guard and show its reason");
    check(!state.connected&&!state.streaming&&shared.leases==0,"latched guard must release the connection and lease");
    check(shared.opens==opens,"latched guard must not reopen the port by itself");
}
void connect_manually(msu2app::Controller& app,const msu2app::Settings& s){
    app.connect(s);wait_idle(app);
    const auto state=app.snapshot();
    check(state.connected&&!state.guard_stopped&&state.guard_reason.empty(),"manual connect to the same device must clear the guard");
    check(!state.streaming,"manual connect must not resume sending by itself");
}
void test_pause_waiting(const std::string& root){
    auto shared=std::make_shared<Shared>();msu2app::Controller app(root,dependencies(shared));auto s=settings();s.fps=1;
    app.start_stream(s);wait_until([&]{return app.snapshot().sent==1;});
    // Consumer is waiting for the second frame; the next capture slot is 1 s away.
    std::this_thread::sleep_for(50ms);app.pause(true);
    wait_until([&]{return app.snapshot().paused;},1s);
    check(app.snapshot().state=="paused","UI must expose paused while the producer is idle");
    const auto sent=app.snapshot().sent;
    std::this_thread::sleep_for(50ms);check(app.snapshot().sent==sent,"pause cannot send another frame");
    // This is the UI's exact toggle operation; it must resume successfully.
    app.pause(!app.snapshot().paused);wait_until([&]{return app.snapshot().sent>sent;},3s);
    app.stop();wait_until([&]{return !app.snapshot().busy;});
    check(app.snapshot().connected&&shared->leases==1,"stream stop retains an exclusive connection");
    app.disconnect();wait_until([&]{return shared->leases==0;});
}
void test_failure_csv(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=1;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(settings());wait_until([&]{return !app.snapshot().busy;});
    check(app.snapshot().ack_timeouts==1&&!app.snapshot().connected,"failed window must be classified as ACK timeout");
    std::ifstream csv(std::filesystem::path(app.snapshot().log_directory)/"stream_1.csv");
    check(bool(csv),"stream CSV evidence missing");std::string line;
    check(bool(std::getline(csv,line)),"CSV header missing");
    const auto columns=std::count(line.begin(),line.end(),',')+1;
    check(columns==22,"CSV header must expose all 22 documented columns");
    unsigned rows=0;
    while(std::getline(csv,line)){++rows;check(std::count(line.begin(),line.end(),',')+1==columns,"failed CSV row must retain every header column");}
    check(rows==1,"failed first frame must appear in the evidence");
}
void test_reconnect_reference(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=1;auto s=settings();s.auto_reconnect=true;s.priority="center3";
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_idle(app);
    check_latched(app,*shared,1);
    check(app.snapshot().ack_timeouts==1&&app.snapshot().reconnects==0,"window timeout is counted once without a reconnect");
    connect_manually(app,s);
    check(shared->windows==1,"manual connect alone must not send a display window");
    app.start_stream(s);wait_until([&]{return app.snapshot().sent>=3;});app.stop();wait_idle(app);
    const auto state=app.snapshot();
    check(state.connected&&state.reconnects==1&&state.ack_timeouts==1&&state.handshake_failures==0&&state.transport_errors==0&&state.reply_errors==0,"manual recovery preserves error categories");
    check(shared->opens==2&&shared->leases==1,"manual recovery replaces the lease without leaking it");
    std::lock_guard<std::mutex> lock(shared->mutex);
    const auto first=std::find_if(shared->window_packets.begin(),shared->window_packets.end(),[](const auto& packet){return packet.first==2;});
    check(first!=shared->window_packets.end()&&full_window(first->second),"first frame after manual recovery must refresh the complete reference");
}
void test_reconnect_bound(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_every_window=true;auto s=settings();s.auto_reconnect=true;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_idle(app);
    // Longer than the former first backoff step of 500 ms.
    std::this_thread::sleep_for(700ms);
    check_latched(app,*shared,1);
    check(shared->windows==1&&shared->payload_bytes==0,"a latched stream must not retry the window");
    check(app.snapshot().ack_timeouts==1&&app.snapshot().handshake_failures==0,"first failed window remains classified as ACK timeout");
    app.stop();app.disconnect();
    wait_until([&]{const auto state=app.snapshot();return std::any_of(state.logs.begin(),state.logs.end(),[](const auto& line){return line.find("已中斷連線")!=std::string::npos;});});
    check(app.snapshot().guard_stopped,"Stop and Disconnect cannot clear the guard");
    auto flash=s;flash.source="image";flash.prepared_image=std::make_shared<const msu2::Image>(msu2::make_pattern("bars"));
    app.start_stream(s);app.send_image(s);app.flash_image(flash,3826);app.download_image(s,3826,root);
    check(!app.snapshot().busy&&shared->opens==1,"only Connect is accepted while the guard is latched");
}
// Frame 0 is noise, later frames change three distant 5x5 spots. A full noise
// frame is costly, so the planner sends three separate rectangles.
void script_three_changes(Shared& shared){
    shared.scripted_source=true;shared.source_base=msu2::make_pattern("noise",0);shared.source_changed=shared.source_base;
    for(const auto& point:std::array<std::pair<int,int>,3>{{{1,1},{71,40},{152,73}}})for(int y=point.second;y<point.second+5;++y)for(int x=point.first;x<point.first+5;++x){
        const auto offset=static_cast<std::size_t>((y*shared.source_changed.width+x)*3);
        for(int c=0;c<3;++c)shared.source_changed.rgb[offset+c]^=0xff;
    }
    std::vector<std::uint8_t> before,after;msu2::to_rgb565(shared.source_base,before);msu2::to_rgb565(shared.source_changed,after);
    msu2::DeltaPlanner planner;planner.commit(before);
    check(planner.plan(after,msu2::Encoding::pair,false).patches.size()==3,"fixture must produce three rectangles");
}
void test_guard_second_window(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->malformed_window_number=3;
    auto s=settings();s.auto_reconnect=true;s.fps=10;
    script_three_changes(*shared);
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return app.snapshot().guard_stopped;},5s);
    wait_until([&]{return !app.snapshot().busy;});
    const auto state=app.snapshot();
    check(state.guard_stopped&&state.reply_errors==1&&state.ack_timeouts==0,"abnormal reply in the second changed block must latch a reply error");
    check(shared->opens==1&&shared->windows==3&&!state.connected&&shared->leases==0,"second changed block anomaly must prevent a later rectangle and release the connection");
    check(state.sent==1,"the partial second image must not increment the completed image count");
    std::lock_guard<std::mutex> lock(shared->mutex);
    check(shared->window_packets.size()==3,"the frame must contain one initial full window and exactly two attempted changed blocks");
    check(full_window(shared->window_packets[0].second),"initial image must establish the full reference");
    check(!full_window(shared->window_packets[1].second)&&!full_window(shared->window_packets[2].second),"changed window must be local, not another full frame");
}
void test_guard_partial_payload(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_payload_after_chunk=true;
    auto s=settings();s.auto_reconnect=true;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return !app.snapshot().busy;});
    const auto state=app.snapshot();
    check(state.guard_stopped&&state.transport_errors==1,"write failure after a partial payload must guard-stop as transport error");
    check(shared->payload_bytes==54&&shared->payload_writes==1&&state.sent==0&&shared->opens==1,"partial physical write cannot be counted as a completed frame or automatically retried");
    check(!state.connected&&shared->leases==0,"partial payload failure must release transport and lease");
}
// Every display path of the App: full and partial, one and several rectangles,
// still image and stream, both encodings, including a stop in the middle.
void test_write_split(const std::string& root){
    for(const bool pair:{true,false})for(const auto split:{msu2::WriteSplit::spread,msu2::WriteSplit::fixed}){
        auto shared=std::make_shared<Shared>();auto s=settings();s.pair=pair;s.fps=30;
        check(s.write_split==msu2::WriteSplit::spread,"the App must select planned writes by default");
        s.write_split=split;script_three_changes(*shared);
        msu2app::Controller app(root,dependencies(shared));
        app.start_stream(s);wait_until([&]{return app.snapshot().sent>=2;});app.stop();wait_idle(app);
        auto still=s;still.source="image";still.prepared_image=std::make_shared<const msu2::Image>(msu2::make_pattern("bars"));
        shared->scripted_source=false;app.send_image(still);wait_idle(app);
        auto moving=s;moving.source="moving";moving.priority="center3";
        app.start_stream(moving);wait_until([&]{return app.snapshot().sent>=6;});app.stop();wait_idle(app);
        check(!app.snapshot().guard_stopped&&shared->opens==1,"write split test must stay on one healthy connection");
        const auto before=shared->windows.load();
        {
            auto other=still;other.write_split=split==msu2::WriteSplit::spread?msu2::WriteSplit::fixed:msu2::WriteSplit::spread;
            app.send_image(other);wait_idle(app);
            check(shared->opens==2&&shared->windows==before+1,"another write split must open a new session");
            std::lock_guard<std::mutex> lock(shared->mutex);
            check(shared->payload_lengths.back().front()==(other.write_split==msu2::WriteSplit::spread?54u:60u),"the new session must use the other write split");
            shared->payload_lengths.pop_back();shared->window_packets.pop_back();
        }
        std::lock_guard<std::mutex> lock(shared->mutex);
        check(shared->payload_lengths.size()==before&&shared->payload_lengths.size()>=10,"every window must have a payload");
        std::size_t partial=0;
        for(std::size_t i=0;i<shared->payload_lengths.size();++i){
            const auto& writes=shared->payload_lengths[i];std::size_t total=0;for(const auto n:writes)total+=n;
            std::vector<std::size_t> expected;
            if(split==msu2::WriteSplit::spread){const auto plan=msu2::plan_payload_writes(total);expected.assign(plan.begin(),plan.end());}
            else{expected.assign(total/60,60);if(total%60)expected.push_back(total%60);}
            check(writes==expected,"each window must use the selected write split for its complete payload");
            partial+=!full_window(shared->window_packets[i].second);
        }
        check(partial>=3,"fixture must include partial windows");
    }
}
void test_guard_residual_before_window(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->queue_residual_after_payload_window=2;
    auto s=settings();s.fps=10;
    script_three_changes(*shared);
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return app.snapshot().guard_stopped;},5s);wait_until([&]{return !app.snapshot().busy;});
    const auto state=app.snapshot();
    check(state.guard_stopped&&state.reply_errors==1,"queued input found by read(0) before a later block must latch reply error");
    check(shared->windows==2&&state.sent==1&&shared->opens==1&&shared->leases==0,"queued residual must stop before transmitting the later block");
}
void test_guard_stop_competes_with_stop_request(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->malformed_window_number=1;shared->hold_window=true;
    auto s=settings();s.auto_reconnect=true;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return shared->window_started.load();});
    app.stop();shared->hold_window=false;
    wait_until([&]{return !app.snapshot().busy;});
    const auto state=app.snapshot();
    check(state.guard_stopped&&state.reply_errors==1,"a concurrent user Stop cannot clear a detected malformed window reply");
    check(shared->opens==1&&!state.connected&&shared->leases==0,"Stop racing with a reply error cannot trigger automatic reopen");
    app.send_image(s);
    check(!app.snapshot().busy&&shared->opens==1,"guard latch rejects send until explicit connect");
}
void test_pair_late_ack_recovery(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=1;
    auto s=settings();s.auto_reconnect=true;s.priority="center3";
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_idle(app);
    check_latched(app,*shared,1);
    auto rejected_connect=[&](unsigned mode,bool only_late_ack,unsigned opens,unsigned handshakes){
        shared->late_ack_mode=mode;shared->fail_handshakes=only_late_ack;
        app.connect(s);wait_idle(app);check_latched(app,*shared,opens);
        check(shared->handshake_writes==handshakes,"wrong number of MSNCN commands for a late ACK");
        const auto reason=app.snapshot().guard_reason;
        check(reason.find("手動重連未成功：握手回覆異常")!=std::string::npos&&reason.find("response")==std::string::npos,"failed manual recovery must be visible in plain words");
    };
    rejected_connect(1,false,2,1); // before the banner: nothing is transmitted
    rejected_connect(0,true,3,2);  // instead of the echo
    rejected_connect(2,false,4,3); // inside the echo
    check(app.snapshot().ack_timeouts==1&&app.snapshot().handshake_failures==3&&app.snapshot().reconnects==0,"late ACK cannot be reclassified as a valid handshake or window completion");
    check(shared->windows==1,"a late ACK without a clean MSNCN echo must not lead to a window");
    // After a complete handshake: the next window's precheck finds it.
    shared->late_ack_mode=4;connect_manually(app,s);
    app.start_stream(s);wait_idle(app);check_latched(app,*shared,5);
    check(shared->delivered_late_acks==1&&shared->windows==1&&app.snapshot().reply_errors==1,"late ACK queued before a window must stop with zero window bytes");
    shared->late_ack_mode=0;connect_manually(app,s);
    app.start_stream(s);wait_until([&]{return app.snapshot().sent>=2;});app.stop();wait_idle(app);
    std::lock_guard<std::mutex> lock(shared->mutex);
    check(std::all_of(shared->payload_frames.begin(),shared->payload_frames.end(),[](const auto& frame){return frame.first==6;}),"failed window ACKs must not transmit Pair payload bytes");
    check(full_window(shared->window_packets.at(1).second),"recovery must establish a full Pair reference after late ACK noise");
}
void test_pair_ack_after_discard(const std::string& root,bool deliver_old){
    auto shared=std::make_shared<Shared>();
    shared->probe=std::make_unique<RecoveryProbe>();
    shared->probe->deliver_old=deliver_old;
    auto s=settings();s.auto_reconnect=true;
    s.prepared_image=std::make_shared<msu2::Image>(msu2::make_pattern("moving",0));
    std::vector<std::uint8_t> rgb;
    msu2::to_rgb565(*s.prepared_image,rgb);
    msu2::EncodedFrame expected;
    msu2::encode_frame(rgb,{},msu2::Encoding::pair,expected);
    std::string log_dir;
    {
        msu2app::Controller app(root,dependencies(shared));
        log_dir=app.snapshot().log_directory;
        app.start_stream(s);wait_idle(app);
        check_latched(app,*shared,1);
        connect_manually(app,s);
        app.start_stream(s);
        wait_until([&]{auto st=app.snapshot();return st.sent||st.ack_timeouts>=2||!st.busy;});
        app.stop();wait_idle(app);
        check(app.snapshot().guard_stopped!=deliver_old,"only the missing reply can latch: an old ACK after the window looks current");
        const auto st=app.snapshot();
        check(st.reconnects>=1&&shared->full_windows>=2,"expected a full-window retry");
        check(st.ack_timeouts>=(deliver_old?1u:2u),"missing ACK timeout");
    }
    const auto& probe=*shared->probe;
    check(probe.delivered==unsigned(deliver_old),"wrong number of old replies injected");
    if(deliver_old)check(probe.payload==expected.payload,"old ACK alone should reproduce a full host write");
    else check(probe.payload.empty(),"host sent payload without any ACK");
    const auto csv=read_file(std::filesystem::path(log_dir)/"diagnostics.csv");
    check(csv.find(",log,lost,")==std::string::npos&&csv.find(",log,end,")!=std::string::npos,"incomplete recovery trace");
    const auto first=csv.find(",rx,window_ack,timeout,");
    check(first!=std::string::npos,"missing first timeout");
    const auto retry=csv.find(",rx,window_ack,",first+1);
    check(retry!=std::string::npos,"missing retry");
    const std::string prefix=deliver_old?",rx,window_ack,ok,":",rx,window_ack,timeout,";
    check(csv.compare(retry,prefix.size(),prefix)==0,"wrong retry ACK result");
    const auto start=retry+prefix.size();
    const auto frame=csv.substr(start,csv.find(',',start)-start);
    // Attribute only the second window. Later work before Stop is unrelated.
    const auto patch=frame+",0,";
    const auto tx=csv.rfind(",tx,window_write,ok,"+patch,retry);
    check(tx!=std::string::npos&&tx>first&&csv.compare(start,patch.size(),patch)==0,"wrong recovery patch");
    const std::string stage=deliver_old?",payload,write,ok,":",fail,window_ack,exception,";
    const auto result=csv.find(stage+patch,retry);
    const std::string done=deliver_old?",frame,done,sent,":",frame,done,failed,";
    const auto end=csv.find(done+frame+",-1,",result);
    check(result<end&&end<csv.find(",tx,window_write,",retry),"wrong outcome for retry frame");
    std::cout<<"Recovery reply="<<(deliver_old?"old-only":"none")<<" frame="<<frame
             <<" payload_bytes="<<probe.payload.size()<<" log="<<log_dir<<'\n';
}
void test_pair_identity_recovery(const std::string& root){
    // Guard recovery must reach the same verified device. The initial open reads
    // the identity twice (before and after opening), a recovery three times.
    auto fail_then_connect=[&](std::vector<std::string> script,unsigned opens,unsigned handshakes,bool recovers,const char* reason){
        auto shared=std::make_shared<Shared>();shared->fail_windows=1;shared->identity_script=std::move(script);
        auto s=settings();s.auto_reconnect=true;
        msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_idle(app);
        check_latched(app,*shared,1);
        if(recovers)connect_manually(app,s);
        else{
            app.connect(s);wait_idle(app);check_latched(app,*shared,opens);
            check(app.snapshot().guard_reason.find(reason)!=std::string::npos,"failed recovery must say why and what to do");
        }
        check(shared->opens==opens&&shared->handshake_writes==handshakes,"wrong open or handshake count for this identity");
        check(shared->windows==1,"recovery alone must never send a window");
    };
    fail_then_connect({},2,2,true,"");
    fail_then_connect({"known","known","different"},1,1,false,"裝置識別與原裝置不同");
    fail_then_connect({"known","known",""},1,1,false,"目前無法辨識原裝置");
    fail_then_connect({"known","known","known","different"},1,1,false,"取得共用鎖後無法確認原裝置");
    fail_then_connect({"known","known","known","known","different"},2,1,false,"開啟序列埠時無法確認原裝置");
    // No unique identity: usable until the first failure, then the message must
    // name the only way out, because the same device can never be confirmed.
    fail_then_connect({"","",""},1,1,false,"重新啟動 App");
    {
        auto shared=std::make_shared<Shared>();shared->identity_script={"",""};auto s=settings();
        msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
        wait_until([&]{return app.snapshot().sent>=1;});app.stop();wait_idle(app);
        check(shared->opens==1&&app.snapshot().connected,"initial unknown identity is accepted for use");
    }
    {
        // Wrong port first. It never completed a handshake, so it must not bind
        // the guard and block the real device.
        auto shared=std::make_shared<Shared>();shared->fail_first_handshake=true;shared->identity_script={"wrong","wrong"};
        auto s=settings();msu2app::Controller app(root,dependencies(shared));app.connect(s);wait_idle(app);
        check_latched(app,*shared,1);
        check(app.snapshot().handshake_failures==1&&app.snapshot().guard_reason.find("請確認選對裝置")!=std::string::npos,"first handshake failure must ask for the right device");
        app.send_image(s);check(!app.snapshot().busy&&shared->opens==1,"unverified failure still requires Connect");
        connect_manually(app,s);
        check(shared->opens==2&&app.snapshot().reconnects==0,"a different device may be connected after an unverified failure");
        app.send_image(s);wait_idle(app);check(app.snapshot().sent==1,"the newly verified device is usable");
        // From now on the verified device is the original device.
        shared->fail_windows=1;app.send_image(s);wait_idle(app);check_latched(app,*shared,2);
        shared->identity="other";app.connect(s);wait_idle(app);check_latched(app,*shared,2);
    }
    {
        // Cancelling during the handshake of device B must not bind the guard to B.
        auto shared=std::make_shared<Shared>();shared->fail_first_handshake=true;shared->hold_handshake=true;
        shared->identity_script={"wrong","wrong","B","B"};
        auto s=settings();msu2app::Controller app(root,dependencies(shared));app.connect(s);wait_idle(app);
        app.connect(s);wait_until([&]{return shared->recovery_handshake_seen.load();});
        app.stop();shared->hold_handshake=false;wait_idle(app);check_latched(app,*shared,2);
        connect_manually(app,s); // identity is now the default one, neither "wrong" nor "B"
        check(shared->opens==3,"a cancelled unverified recovery leaves the device choice open");
    }
}
void test_pair_failed_ack_has_no_payload(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=1;auto s=settings();
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_until([&]{return !app.snapshot().busy;});
    check(shared->opens==1&&shared->windows==1&&shared->payload_writes==0&&shared->payload_bytes==0,"failed Pair window ACK must emit no payload and must not retry on the same connection");
    check(!app.snapshot().connected&&shared->leases==0,"failed Pair window ACK releases the transport and exclusive lease");
}
void test_pair_diff_timeout_recovery(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_window_number=3;
    auto s=settings();s.auto_reconnect=true;s.priority="center3";
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_idle(app);check_latched(app,*shared,1);
    check(app.snapshot().sent>=1,"the initial full frame was completed before the failure");
    connect_manually(app,s);app.start_stream(s);
    wait_until([&]{std::lock_guard<std::mutex> lock(shared->mutex);return std::count_if(shared->window_packets.begin(),shared->window_packets.end(),[](const auto& p){return p.first==2;})>=2&&app.snapshot().sent>=4;},8s);
    app.stop();wait_until([&]{return !app.snapshot().busy;});
    const auto state=app.snapshot();
    check(state.ack_timeouts==1&&state.connected&&state.sent>=4,"manual recovery after a differential ACK timeout must send fresh frames");
    check(shared->opens==2&&shared->handshake_writes==2&&shared->leases==1,"same identified fake must rehandshake with one live lease");
    check(shared->destroyed_transports>=1&&shared->overlapping_leases==0,"failed transport must be destroyed and its lease released before recovery open");
    std::lock_guard<std::mutex> lock(shared->mutex);
    auto full=[](const std::vector<std::uint8_t>& b){return b[2]==0&&b[3]==0&&b[4]==0&&b[5]==0&&b[8]==0&&b[9]==160&&b[10]==0&&b[11]==80;};
    std::vector<std::vector<std::uint8_t>> initial,recovered;
    for(const auto& p:shared->window_packets)(p.first==1?initial:recovered).push_back(p.second);
    check(initial.size()>=3&&full(initial[0])&&!full(initial[1]),"initial traffic must establish a full Pair reference and send a real differential");
    check(initial.size()==3,"the injected third window must time out after two successful initial windows");
    check(std::count_if(shared->payload_frames.begin(),shared->payload_frames.end(),[](const auto& p){return p.first==1;})==2,"failed window must have no payload while earlier successful windows retain theirs");
    check(recovered.size()>=2&&full(recovered[0])&&!full(recovered[1]),"recovery must begin with a full payload window and then resume differentials");
    const auto recovered_payload=std::find_if(shared->payload_frames.begin(),shared->payload_frames.end(),[](const auto& p){return p.first==2;});
    check(recovered_payload!=shared->payload_frames.end()&&shared->captures_after_recovery_echo>0,"recovery full payload must follow a fresh post-handshake source capture");
    bool matches_fresh_source=false;
    for(const auto& image:shared->captures_started_after_recovery_echo){std::vector<std::uint8_t> rgb;msu2::to_rgb565(image,rgb);msu2::EncodedFrame encoded;msu2::encode_frame(rgb,{},msu2::Encoding::pair,encoded);if(encoded.payload==recovered_payload->second){matches_fresh_source=true;break;}}
    check(matches_fresh_source,"recovery first full payload must match a source frame captured after the handshake echo");
}

void test_pair_recovery_during_diagnostic_overflow(const std::string& root){
    const char* previous=std::getenv("MSU2_DIAGNOSTICS");const bool had_previous=previous;
    const std::string previous_value=previous?previous:"";
    check(setenv("MSU2_DIAGNOSTICS","2",1)==0,"could not enable detailed diagnostics");
    DiagnosticGate gate;auto shared=std::make_shared<Shared>();
    // A full Pair frame emits enough level-2 payload events to fill the
    // diagnostic queue before the injected later window timeout.
    constexpr unsigned failed_window=45;
    shared->fail_window_number=failed_window;
    shared->hold_failed_window=true;
    shared->hold_reopen=true;
    auto deps=dependencies(shared);
    deps.diagnostic_output=[&]{return std::make_unique<std::ostream>(&gate);};
    std::string log_dir;std::uint64_t final_sent=0,final_bytes=0,first_sent=0,first_bytes=0;
    {
        msu2app::Controller app(root,std::move(deps));
        struct ReleaseOnExit {
            DiagnosticGate& gate;
            Shared& shared;
            ~ReleaseOnExit(){
                shared.hold_failed_window=false;
                shared.hold_reopen=false;
                gate.release();
            }
        } release_on_exit{gate,*shared};
        log_dir=app.snapshot().log_directory;
        check(gate.flushes>=1,"diagnostic writer did not flush startup rows");
        gate.arm();check(gate.wait_blocked(),"diagnostic writer did not reach flush gate");
        auto s=settings();s.auto_reconnect=true;s.differential=false;s.timeout_ms=20;s.chunk=60;
        app.start_stream(s);
        // Stop the fake before withholding the ACK, then again before the
        // recovery handshake. Neither observation depends on polling a transient state.
        auto observe=[&](const char* phase){
            const auto state=app.snapshot();
            std::cerr<<"pair-overflow "<<phase<<" sent="<<state.sent<<" busy="<<state.busy
                     <<" streaming="<<state.streaming<<" connected="<<state.connected
                     <<" ack_timeouts="<<state.ack_timeouts<<" reconnects="<<state.reconnects
                     <<" transport_errors="<<state.transport_errors<<" opens="<<shared->opens.load()
                     <<" windows="<<shared->windows.load()<<" writer_active="<<gate.active.load()
                     <<" flushes="<<gate.flushes.load()<<'\n';
            return state;
        };
        try{
            wait_until([&]{return shared->failed_window_ready.load()||shared->opens>1;},10s);
        }catch(...){observe("window wait failed");throw;}
        const auto before=observe("before timeout");
        check(shared->failed_window_ready&&shared->windows==failed_window&&shared->opens==1
              &&before.busy&&before.streaming&&before.connected&&before.sent==failed_window-1
              &&before.ack_timeouts==0&&before.reconnects==0&&before.transport_errors==0,
              "Pair stream interrupted before injected timeout");
        check(gate.active==1&&std::any_of(before.logs.begin(),before.logs.end(),[](const auto& line){
                  return line.find(diagnostic_overflow_warning)!=std::string::npos;
              }),"missing diagnostic overflow before injected timeout");
        const auto flushes_before_recovery=gate.flushes.load();
        shared->hold_failed_window=false;
        wait_idle(app);check_latched(app,*shared,1);
        app.connect(s);
        try{
            wait_until([&]{return shared->opens>=2;},5s);
        }catch(...){observe("reopen wait failed");throw;}
        const auto timed_out=observe("before recovery handshake");
        check(timed_out.ack_timeouts==1&&timed_out.reconnects==0&&timed_out.sent==before.sent
              &&shared->opens==2&&shared->windows==failed_window,
              "expected one failed Pair window before recovery handshake");
        first_sent=timed_out.sent;first_bytes=timed_out.bytes;
        shared->hold_reopen=false;
        wait_idle(app);check(app.snapshot().reconnects==1&&!app.snapshot().guard_stopped,"manual recovery failed during diagnostic overflow");
        app.start_stream(s);
        wait_until([&]{return app.snapshot().streaming&&app.snapshot().sent>=2;},10s);
        auto recovered_state=app.snapshot();
        check(recovered_state.connected&&recovered_state.streaming&&recovered_state.ack_timeouts==1
              &&recovered_state.handshake_failures==0&&recovered_state.transport_errors==0,
              "Pair timeout/reconnect counters were misclassified during diagnostic overflow");
        {std::lock_guard<std::mutex> lock(shared->mutex);
            check(std::any_of(shared->payload_frames.begin(),shared->payload_frames.end(),[](const auto& frame){return frame.first==2&&!frame.second.empty();}),
                  "reconnected transport must write a nonempty Pair payload");}
        check(shared->opens==2&&shared->leases==1&&shared->destroyed_transports==1&&shared->overlapping_leases==0,
              "Pair recovery did not release the failed transport before reopening the same fake device");
        check(gate.flushes==flushes_before_recovery&&gate.active==1,
              "diagnostic gate unexpectedly drained while streaming recovered");
        app.stop();wait_until([&]{return !app.snapshot().busy;});
        check(app.snapshot().connected&&app.snapshot().sent>=2&&shared->leases==1,
              "Stop during recovered streaming lost successful frame counts or connection ownership");
        gate.release();wait_until([&]{return gate.flushes>flushes_before_recovery;},5s);
        app.disconnect();wait_until([&]{return !app.snapshot().connected&&!app.snapshot().busy;});
        check(shared->leases==0&&shared->destroyed_transports==2,"disconnect after recovery left transport resources active");
        final_sent=app.snapshot().sent;final_bytes=app.snapshot().bytes;
    }
    check(gate.active==0&&!gate.timed_out&&shared->leases==0&&shared->destroyed_transports==2,
          "combined recovery/overflow teardown leaked resources");
    const auto csv=gate.str();
    check(csv.find(",log,lost,")!=std::string::npos&&csv.find(",log,end,")!=std::string::npos,
          "combined scenario did not drain overflow accounting and log end");
    auto split_csv=[](const std::string& input){std::vector<std::string> fields;std::string field;bool quoted=false;
        for(std::size_t i=0;i<input.size();++i){const char c=input[i];if(c=='"'){if(quoted&&i+1<input.size()&&input[i+1]=='"'){field+='"';++i;}else quoted=!quoted;}else if(c==','&&!quoted){fields.push_back(field);field.clear();}else field+=c;}
        check(!quoted,"unterminated diagnostics CSV quote");fields.push_back(field);return fields;};
    std::istringstream diagnostic_rows(csv);std::string diagnostic_line;check(bool(std::getline(diagnostic_rows,diagnostic_line)),"diagnostic output header missing");
    std::uint64_t diagnostic_written=0,diagnostic_lost=0;bool diagnostic_end=false;
    while(std::getline(diagnostic_rows,diagnostic_line)){const auto fields=split_csv(diagnostic_line);check(fields.size()==15&&!diagnostic_end,"invalid diagnostics row after drain");
        if(fields[1]!="log")++diagnostic_written;
        if(fields[1]=="log"&&fields[2]=="lost"){const auto batch=std::stoull(fields[6]);diagnostic_lost+=batch;check(batch>0&&std::stoull(fields[7])==diagnostic_lost,"diagnostic lost-event counts are inconsistent");}
        if(fields[1]=="log"&&fields[2]=="end"){diagnostic_end=true;check(std::stoull(fields[6])==diagnostic_written&&std::stoull(fields[7])==diagnostic_lost&&fields[8]=="0","diagnostic drain totals mismatch written/lost/write-failure rows");}
    }
    check(diagnostic_end&&diagnostic_lost>0,"diagnostic gate output must drain a nonzero loss count and finish cleanly");
    const auto events=read_file(std::filesystem::path(log_dir)/"events.log");
    std::size_t warnings=0,pos=0;while((pos=events.find(diagnostic_overflow_warning,pos))!=std::string::npos){++warnings;++pos;}
    check(warnings==1,"combined scenario must warn exactly once for diagnostic overflow");
    // The failed stream and the manually started one have separate CSV files.
    std::uint64_t successful=0,failed=0,successful_wire_bytes=0;
    for(const char* name:{"stream_1.csv","stream_2.csv"}){
        std::ifstream rows(std::filesystem::path(log_dir)/name);check(bool(rows),"combined scenario stream CSV missing");
        std::string line;check(bool(std::getline(rows,line)),"combined scenario stream CSV header missing");
        while(std::getline(rows,line)){const auto columns=std::count(line.begin(),line.end(),',');check(columns==21,"stream CSV row column count changed");
            std::array<std::string,22> fields{};std::stringstream row(line);for(auto& field:fields)check(bool(std::getline(row,field,',')),"incomplete stream CSV row");
            if(fields[10]=="failed"){++failed;check(fields[5]=="0","failed ACK window must not count payload bytes as delivered");}
            else if(fields[10]=="sent"){++successful;successful_wire_bytes+=std::stoull(fields[5]);}
        }
    }
    check(first_sent==failed_window-1&&failed==1&&successful==first_sent+final_sent&&successful_wire_bytes==first_bytes+final_bytes,
          "stream/Snapshot sent and byte counts must include completed updates only");
    if(had_previous)setenv("MSU2_DIAGNOSTICS",previous_value.c_str(),1);else unsetenv("MSU2_DIAGNOSTICS");
}
void test_pair_partial_payload_recovery_bound(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=1;shared->fail_recovery_payload_after_chunk=true;
    auto s=settings();s.auto_reconnect=true;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_idle(app);check_latched(app,*shared,1);
    for(unsigned attempt=2;attempt<=4;++attempt){
        connect_manually(app,s);app.start_stream(s);wait_idle(app);check_latched(app,*shared,attempt);
        check(app.snapshot().sent==0&&app.snapshot().bytes==0,"failed recovery payload must never be committed as sent bytes");
    }
    const auto state=app.snapshot();
    check(shared->opens==4&&state.reconnects==3,"each partial payload failure must wait for another manual connect");
    check(shared->destroyed_transports==4&&shared->leases==0&&shared->overlapping_leases==0,"partial-write recovery must close every transport and release every lease");
    check(state.sent==0&&state.bytes==0&&state.ack_timeouts==1&&state.transport_errors==3,"failed recovery payloads must never be committed as sent bytes");
    auto image=msu2::make_pattern("moving",0);std::vector<std::uint8_t> rgb;msu2::to_rgb565(image,rgb);msu2::EncodedFrame expected;msu2::encode_frame(rgb,{},msu2::Encoding::pair,expected);
    const auto plan=msu2::plan_payload_writes(expected.payload.size());
    check(plan.size()>1,"fixture must require multiple Pair payload writes");
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        std::array<unsigned,5> windows{};
        for(const auto& p:shared->window_packets){check(p.second[2]==0&&p.second[3]==0&&p.second[4]==0&&p.second[5]==0&&p.second[8]==0&&p.second[9]==160&&p.second[10]==0&&p.second[11]==80,"every recovery attempt must start with a full Pair window");++windows[p.first];}
        check(windows[1]==1&&windows[2]==1&&windows[3]==1&&windows[4]==1,"initial failed ACK and each recovery must emit exactly one full window");
        for(unsigned instance=2;instance<=4;++instance){
            const auto frame=std::find_if(shared->payload_frames.begin(),shared->payload_frames.end(),[&](const auto& p){return p.first==instance;});
            check(frame!=shared->payload_frames.end()&&!frame->second.empty()&&frame->second.size()<expected.payload.size(),"each recovery must accept a nonzero partial payload before failing");
            check(frame->second.size()==plan.front(),"each injected failure must occur after exactly one accepted payload write");
        }
    }
    unsigned failed=0;
    for(int stream=1;stream<=4;++stream){
    std::ifstream csv(std::filesystem::path(state.log_directory)/("stream_"+std::to_string(stream)+".csv"));check(bool(csv),"partial-write CSV evidence missing");
    std::string line;check(bool(std::getline(csv,line)),"partial-write CSV header missing");
    while(std::getline(csv,line)){++failed;const auto first=line.find(',');const auto second=line.find(',',first+1);const auto third=line.find(',',second+1);const auto fourth=line.find(',',third+1);const auto fifth=line.find(',',fourth+1);const auto sixth=line.find(',',fifth+1);check(sixth!=std::string::npos&&line.substr(fifth+1,sixth-fifth-1)=="0","failed frame CSV must not claim committed wire bytes");}
    check(failed==unsigned(stream),"each stream CSV must contain exactly one failed frame");
    }
    check(failed==4,"CSV must contain the initial ACK failure and three uncommitted partial-write failures");
}
void test_stop_during_recovery_backoff(const std::string& root){
    // There is no automatic backoff any more. Cancel a manual recovery while
    // it is opening the port, and while its handshake is in flight.
    for(const bool disconnect:{false,true})for(const bool handshake:{false,true}){
        auto shared=std::make_shared<Shared>();shared->fail_windows=1;auto s=settings();s.auto_reconnect=true;
        msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_idle(app);
        check_latched(app,*shared,1);
        auto& held=handshake?shared->hold_handshake:shared->hold_reopen;held=true;
        app.connect(s);wait_until([&]{return handshake?shared->recovery_handshake_seen.load():shared->opens==2;});
        if(disconnect)app.disconnect();else app.stop();
        held=false;wait_idle(app);
        wait_until([&]{return shared->leases==0;});
        const auto state=app.snapshot();
        check(state.guard_stopped&&!state.connected&&state.ack_timeouts==1&&state.reconnects==0,"cancelled recovery must stay latched and preserve the ACK timeout");
        check(state.guard_reason.find("手動重連未成功：已取消")!=std::string::npos,"cancelled recovery must be visible");
        check(shared->opens==2&&shared->windows==1&&shared->handshake_writes==(handshake?2u:1u),"cancelled recovery must not transmit further");
        wait_until([&]{app.connect(s);return app.snapshot().busy||app.snapshot().connected;});wait_idle(app);
        check(app.snapshot().connected&&!app.snapshot().guard_stopped&&shared->opens==3,"a later manual connect still works");
    }
}
void test_pair_failed_handshake_and_refresh(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=2;shared->fail_handshakes=1;
    auto s=settings();s.auto_reconnect=true;s.priority="center3";
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);wait_idle(app);check_latched(app,*shared,1);
    app.connect(s);wait_idle(app);check_latched(app,*shared,2);
    connect_manually(app,s);app.start_stream(s);wait_idle(app);check_latched(app,*shared,3);
    connect_manually(app,s);app.start_stream(s);
    wait_until([&]{return app.snapshot().reconnects>=2&&app.snapshot().sent>=2;},12s);
    app.stop();wait_until([&]{return !app.snapshot().busy;});
    const auto state=app.snapshot();
    check(shared->opens==4&&state.handshake_failures==1&&state.ack_timeouts==2,"handshake failure and failed refresh each retain their own category");
    check(shared->full_windows>=3,"a failed full refresh cannot become the Pair differential reference");
    check(shared->captures_after_recovery_echo>0,"recovery must acquire a fresh source frame after handshake echo");
    std::lock_guard<std::mutex> lock(shared->mutex);
    const auto recovered=std::find_if(shared->window_packets.begin(),shared->window_packets.end(),[](const auto& packet){return packet.first==4;});
    check(recovered!=shared->window_packets.end()&&recovered->second[2]==0&&recovered->second[3]==0&&recovered->second[4]==0&&recovered->second[5]==0&&recovered->second[8]==0&&recovered->second[9]==160&&recovered->second[10]==0&&recovered->second[11]==80,"only a delivered fresh full update may restore Pair diff state");
    const auto delta=std::find_if(std::next(recovered),shared->window_packets.end(),[](const auto& packet){return packet.first==4&&!(packet.second[2]==0&&packet.second[3]==0&&packet.second[4]==0&&packet.second[5]==0&&packet.second[8]==0&&packet.second[9]==160&&packet.second[10]==0&&packet.second[11]==80);});
    check(delta!=shared->window_packets.end(),"a later changed source frame should use a differential Pair window after the successful full refresh");
    const auto payload=std::find_if(shared->payload_frames.begin(),shared->payload_frames.end(),[](const auto& frame){return frame.first==4;});
    check(payload!=shared->payload_frames.end(),"successful recovered full window must transmit payload");
    bool payload_matches_fresh_source=false;
    for(const auto& image:shared->captures_started_after_recovery_echo){std::vector<std::uint8_t> rgb;msu2::to_rgb565(image,rgb);msu2::EncodedFrame encoded;msu2::encode_frame(rgb,{},msu2::Encoding::pair,encoded);if(encoded.payload==payload->second){payload_matches_fresh_source=true;break;}}
    check(payload_matches_fresh_source,"first successful recovery full payload must come from a source acquisition begun after MSNCN");
}
void test_paused_reconnect(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->fail_windows=1;shared->hold_window=true;
    auto s=settings();s.auto_reconnect=true;msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return shared->window_started.load();});app.pause(true);shared->hold_window=false;
    wait_idle(app);check_latched(app,*shared,1);
    check(!app.snapshot().paused&&app.snapshot().sent==0,"a failure during pause ends the stream instead of staying paused");
    app.pause(false);std::this_thread::sleep_for(50ms);
    check_latched(app,*shared,1);check(shared->windows==1,"resume cannot restart a latched stream");
    connect_manually(app,s);app.start_stream(s);wait_until([&]{return app.snapshot().sent>=1;});
    app.stop();wait_idle(app);
}
void test_source_error(const std::string& root){
    auto shared=std::make_shared<Shared>();shared->source_fail_at=2;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(settings());wait_until([&]{return !app.snapshot().busy;});
    check(app.snapshot().message.find("simulated source capture failure")!=std::string::npos,"producer source exception must reach the UI");
    check(app.snapshot().connected&&shared->leases==1,"a source error keeps the clean connection exclusively owned");
    check(app.snapshot().ack_timeouts==0&&app.snapshot().transport_errors==0,"source errors cannot be mislabeled as serial errors");
    shared->source_fail_at=1000000;app.send_image(settings());wait_until([&]{return !app.snapshot().busy;});
    check(shared->opens==1&&app.snapshot().connected,"the worker must remain usable after a producer exception");
}
void test_idle_renewal(const std::string& root){
    {
        auto shared=std::make_shared<Shared>();msu2app::Controller app(root,dependencies(shared));auto s=settings();
        app.connect(s);wait_until([&]{return !app.snapshot().busy;});
        std::this_thread::sleep_for(4700ms);const auto writes=shared->write_calls.load();app.send_image(s);
        wait_until([&]{return shared->idle_read_started.load();});std::this_thread::sleep_for(50ms);
        check(shared->write_calls==writes,"idle renewal must wait for a banner before transmitting protocol bytes");
        shared->allow_idle_banner=true;wait_until([&]{return !app.snapshot().busy;});
        check(app.snapshot().sent==1&&app.snapshot().connected&&app.snapshot().reconnects==1,"idle send must renew the same session and send successfully");
        check(shared->opens==1&&shared->leases==1&&shared->idle_banners==1&&shared->protocol_before_idle_banner==0,"idle renewal cannot reopen or transmit before the observed banner");
    }
    {
        auto shared=std::make_shared<Shared>();shared->allow_idle_banner=true;
        msu2app::Controller app(root,dependencies(shared));auto s=settings();s.priority="center3";
        app.start_stream(s);wait_until([&]{return app.snapshot().sent>=4;});app.pause(true);
        std::this_thread::sleep_for(100ms);const auto sent=app.snapshot().sent;const auto windows=shared->windows.load();
        std::this_thread::sleep_for(4700ms);app.pause(false);wait_until([&]{return app.snapshot().sent>sent;});
        app.stop();wait_until([&]{return !app.snapshot().busy;});
        check(shared->opens==1&&shared->idle_banners==1&&app.snapshot().reconnects==1,"long pause resumes with an observed banner on the retained descriptor");
        check(shared->protocol_before_idle_banner==0,"long pause must never send a stale display command before handshake");
        std::lock_guard<std::mutex> lock(shared->mutex);
        check(shared->window_packets.size()>windows,"long pause must eventually send a replacement frame");
        const auto& packet=shared->window_packets.at(windows).second;
        check(packet[2]==0&&packet[3]==0&&packet[4]==0&&packet[5]==0&&packet[9]==160&&packet[11]==80,"first frame after a long idle pause must establish a complete reference");
    }
    {
        auto shared=std::make_shared<Shared>();msu2app::Controller app(root,dependencies(shared));auto s=settings();
        app.connect(s);wait_until([&]{return !app.snapshot().busy;});
        std::this_thread::sleep_for(4700ms);const auto writes=shared->write_calls.load();app.send_image(s);
        wait_until([&]{return !app.snapshot().busy;},7s);
        const auto state=app.snapshot();
        check(!state.connected&&shared->leases==0&&state.sent==0,"missing idle banner must stop without display transmission");
        check_latched(app,*shared,1);
        check(state.handshake_failures==1&&state.ack_timeouts==0&&state.transport_errors==0,"idle banner failure must retain its handshake error category");
        check(shared->write_calls==writes&&shared->protocol_before_idle_banner==0,"idle banner failure must not issue any probe or display command");
    }
}
// Stop or disconnect while waiting for the device broadcast, before anything is sent.
void test_handshake_wait(const std::string& root){
    const auto events=[](const msu2app::Controller& app){return read_file(std::filesystem::path(app.snapshot().log_directory)/"events.log");};
    const auto unlatched=[](const msu2app::Controller& app,const Shared& shared){
        const auto state=app.snapshot();
        check(!state.guard_stopped&&!state.connected&&state.handshake_failures==0&&state.state=="disconnected"&&shared.leases==0,"stopping the wait is not a failure and releases the port");
    };
    for(const bool disconnect:{false,true}){
        auto shared=std::make_shared<Shared>();shared->silent_open=true;auto s=settings();
        msu2app::Controller app(root,dependencies(shared));app.connect(s);
        wait_until([&]{return app.snapshot().message.find("等待裝置的新廣播")!=std::string::npos;});
        check(app.snapshot().state=="connecting","the wait is shown as connecting");
        std::this_thread::sleep_for(50ms);const auto begin=std::chrono::steady_clock::now();
        if(disconnect)app.disconnect();else app.stop();
        wait_until([&]{return !app.snapshot().busy&&shared->leases==0;},2s);
        check(std::chrono::steady_clock::now()-begin<1s,"stopping the wait takes effect promptly");
        wait_until([&]{return app.snapshot().state=="disconnected";});unlatched(app,*shared);
        check(shared->write_calls==0&&events(app).find("未送出握手")!=std::string::npos,"nothing was sent");
        shared->silent_open=false;wait_until([&]{app.connect(s);return app.snapshot().busy||app.snapshot().connected;});wait_idle(app);
        check(app.snapshot().connected&&shared->opens==2&&shared->handshake_writes==1,"a later connect works without a guard");
        check(events(app).find("等不到新廣播")!=std::string::npos,"a queued broadcast alone is logged as such");
    }
    {
        // Every job opens the connection the same way.
        const auto folder=std::filesystem::path(root)/("wait-"+std::to_string(::getpid()));std::filesystem::create_directories(folder);
        for(int kind=0;kind<3;++kind){
            auto shared=std::make_shared<Shared>();shared->silent_open=true;auto s=settings();
            msu2app::Controller app(root,dependencies(shared));
            if(kind==0)app.send_image(s);else if(kind==1)app.start_stream(s);else app.download_image(s,0,folder.string());
            wait_until([&]{return app.snapshot().message.find("等待裝置的新廣播")!=std::string::npos;});
            app.stop();wait_idle(app,2s);unlatched(app,*shared);check(shared->write_calls==0,"a stopped job sends nothing");
        }
    }
    {
        // A cancelled manual recovery stays latched with its first reason.
        auto shared=std::make_shared<Shared>();shared->fail_windows=1;auto s=settings();
        msu2app::Controller app(root,dependencies(shared));app.send_image(s);wait_idle(app);check_latched(app,*shared,1);
        shared->silent_open=true;const auto writes=shared->write_calls.load();app.connect(s);
        wait_until([&]{return app.snapshot().message.find("等待裝置的新廣播")!=std::string::npos;});
        app.stop();wait_idle(app,2s);check_latched(app,*shared,2);
        check(shared->write_calls==writes&&app.snapshot().handshake_failures==0&&app.snapshot().guard_reason.find("ACK 逾時")==0,"the first reason is kept");
        shared->silent_open=false;connect_manually(app,s);
    }
    {
        // Idle renewal inside a stream.
        auto shared=std::make_shared<Shared>();auto s=settings();msu2app::Controller app(root,dependencies(shared));
        app.start_stream(s);wait_until([&]{return app.snapshot().sent>=2;});app.pause(true);std::this_thread::sleep_for(4700ms);
        const auto writes=shared->write_calls.load();app.pause(false);wait_until([&]{return shared->idle_read_started.load();});
        app.stop();wait_idle(app,2s);unlatched(app,*shared);check(shared->write_calls==writes,"a stopped renewal sends nothing");
        const auto csv=read_file(std::filesystem::path(app.snapshot().log_directory)/"stream_1.csv");
        check(csv.find("idle_renewal_failure")==std::string::npos,"a stopped renewal is not a failure row");
    }
    {
        // Broadcast instead of the echo: one attempt, latched, and visible in the log.
        auto shared=std::make_shared<Shared>();shared->collide_handshake=true;auto s=settings();s.auto_reconnect=true;
        msu2app::Controller app(root,dependencies(shared));app.connect(s);wait_idle(app);check_latched(app,*shared,1);
        check(shared->handshake_writes==1&&app.snapshot().handshake_failures==1,"a lost echo is not retried");
        check(events(app).find("撞上廣播 1 筆")!=std::string::npos,"the collision is logged without diagnostics");
    }
}
void test_lifecycle_stress(const std::string& root){
    for(int i=0;i<100;++i){auto shared=std::make_shared<Shared>();msu2app::Controller app(root,dependencies(shared));}
    for(int i=0;i<100;++i){
        auto shared=std::make_shared<Shared>();msu2app::Controller app(root,dependencies(shared));
        app.connect(settings());wait_until([&]{return !app.snapshot().busy;});
        app.disconnect();wait_until([&]{return !app.snapshot().connected&&shared->leases==0;});
    }
}
void test_idle_recovery(const std::string& root, bool automatic){
    auto shared=std::make_shared<Shared>();auto s=settings();s.auto_reconnect=automatic;s.priority="center3";
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return app.snapshot().sent>=3;});app.pause(true);
    wait_until([&]{return app.snapshot().paused;});std::this_thread::sleep_for(4900ms);
    app.pause(false);wait_idle(app,15s);check_latched(app,*shared,1);
    auto state=app.snapshot();
    check(state.transport_errors==0&&state.handshake_failures==1&&state.ack_timeouts==0&&state.reconnects==0,"idle failure keeps its handshake classification with either legacy preference");
    const auto csv=read_file(std::filesystem::path(state.log_directory)/"stream_1.csv");
    std::istringstream lines(csv);std::string line;unsigned failures=0;
    while(std::getline(lines,line))if(line.find("idle_renewal_failure")!=std::string::npos){
        ++failures;check(line.find(",failed,")!=std::string::npos&&std::count(line.begin(),line.end(),',')==21,"idle failure must occupy a complete failed CSV row");
    }
    check(failures==1,"CSV must contain one independent idle renewal failure row");
    connect_manually(app,s);app.start_stream(s);wait_until([&]{return app.snapshot().streaming&&shared->full_windows>=2&&app.snapshot().sent>=1;});app.stop();wait_idle(app);
    check(app.snapshot().reconnects==1&&shared->opens==2&&shared->leases==1,"idle failure recovers once by hand");
    std::lock_guard<std::mutex> lock(shared->mutex);
    const auto first=std::find_if(shared->window_packets.begin(),shared->window_packets.end(),[](const auto& p){return p.first==2;});
    check(first!=shared->window_packets.end()&&full_window(first->second),"idle recovery first window must be full");
}
void test_separated_recoveries(const std::string& root){
    auto shared=std::make_shared<Shared>();auto s=settings();s.auto_reconnect=true;
    msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
    wait_until([&]{return app.snapshot().sent>=2;});
    for(unsigned i=1;i<=4;++i){
        shared->fail_windows=1;wait_idle(app);check_latched(app,*shared,i);
        connect_manually(app,s);app.start_stream(s);
        wait_until([&]{return app.snapshot().streaming&&app.snapshot().sent>=2;},10s);
    }
    app.stop();wait_idle(app);
    check(app.snapshot().reconnects==4&&app.snapshot().ack_timeouts==4&&shared->opens==5,"four separated failures need four manual recoveries");
}
// One rule for every display path: Pair and Raw, single image and stream.
void test_guard_paths(const std::string& root){
    for(const bool pair:{false,true})for(const bool stream:{false,true}){
        auto shared=std::make_shared<Shared>();shared->malformed_window_number=1;
        auto s=settings();s.pair=pair;
        msu2app::Controller app(root,dependencies(shared));
        auto start=[&]{if(stream)app.start_stream(s);else app.send_image(s);};
        start();wait_idle(app);check_latched(app,*shared,1);
        const auto events=read_file(std::filesystem::path(app.snapshot().log_directory)/"events.log");
        check(events.find("stage=window_ack frame=0 patch=0 rx=08010000001b rx_len=6")!=std::string::npos,"events.log must keep bounded evidence without the diagnostic switch");
        check(app.snapshot().reply_errors==1&&shared->windows==1&&shared->payload_bytes==0&&app.snapshot().sent==0,"malformed reply must stop every display path before payload");
        connect_manually(app,s);start();wait_until([&]{return app.snapshot().sent>=1;});app.stop();wait_idle(app);
        std::lock_guard<std::mutex> lock(shared->mutex);
        check(full_window(shared->window_packets.at(1).second),"recovered path must begin with a full frame");
    }
}
void test_flash_backup(const std::string& root){
    auto s=settings();s.source="image";s.image_path="frozen-offline-image";
    s.prepared_image=std::make_shared<const msu2::Image>(msu2::make_pattern("bars"));
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;shared->fail_backup=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,3826);wait_until([&]{return !app.snapshot().busy;});
        check(shared->reads==10&&shared->erases==0&&shared->commits==0,"backup read failure must prevent every destructive command");
        check(!app.snapshot().connected&&shared->leases==0,"backup failure must release transport and lease");
        const auto manifest=read_file(std::filesystem::path(app.snapshot().log_directory)/"flash_1_page3826.txt");
        check(manifest.find("simulated backup read failure")!=std::string::npos,"backup failure must retain concrete evidence");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;shared->hold_read=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,3826);
        wait_until([&]{return shared->read_started.load();});app.disconnect();shared->hold_read=false;
        wait_until([&]{return !app.snapshot().busy&&shared->leases==0;});
        check(shared->erases==0&&shared->commits==0,"disconnect during backup must prevent erase and commit");
        check(!app.snapshot().connected,"disconnect during backup cannot leave ready state");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;
        msu2app::Controller app(root,dependencies(shared));
        // Make the concrete backup path unwritable without relying on OS permissions.
        std::filesystem::create_directory(std::filesystem::path(app.snapshot().log_directory)/"flash_1_page3826_backup.bin");
        app.flash_image(s,3826);wait_until([&]{return !app.snapshot().busy;});
        check(shared->reads==28672&&shared->erases==0&&shared->commits==0,"backup file save failure must prevent erase even after successful reads");
        check(!app.snapshot().connected&&shared->leases==0,"backup file failure must release the device");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,3997);wait_until([&]{return !app.snapshot().busy;});
        check(shared->opens==0&&shared->leases==0&&shared->reads==0,"invalid page range must fail before claiming a device");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,3826);wait_until([&]{return !app.snapshot().busy;});
        check(app.snapshot().connected&&app.snapshot().flash_progress==1,"valid flash must finish with readback evidence");
        app.send_image(s);wait_idle(app);
        check(app.snapshot().sent==1&&!app.snapshot().guard_stopped&&shared->opens==1,"a display send directly after Flash must not be stopped");
        check(shared->erases==1&&shared->commits==100,"one confirmed image uses one erase and 100 committed pages");
        const auto folder=std::filesystem::path(app.snapshot().log_directory);
        const auto backup=read_file(folder/"flash_1_page3826_backup.bin");
        const auto intended=read_file(folder/"flash_1_page3826_intended.rgb565");
        const auto manifest=read_file(folder/"flash_1_page3826.txt");
        check(backup.size()==28672&&std::all_of(backup.begin(),backup.end(),[](char c){return static_cast<unsigned char>(c)==0xAA;}),"backup must include all seven touched physical sectors");
        check(intended.size()==25600&&manifest.find("neighbors_verified=1")!=std::string::npos,"image and neighbor readback must be recorded");
        std::vector<std::uint8_t> pixels;msu2::to_rgb565(*s.prepared_image,pixels);
        check(std::equal(pixels.begin(),pixels.end(),shared->memory.begin()+3826*256),"confirmed frozen pixels must equal flashed bytes");
        check(shared->memory[3826*256-1]==0xAA&&shared->memory[3926*256]==0xAA,"fake page erase retains neighbors; this does not prove physical preservation");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;shared->hold_commit=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,3826);
        wait_until([&]{return shared->commit_started.load();});app.disconnect();shared->hold_commit=false;
        wait_until([&]{return !app.snapshot().busy&&shared->leases==0;});
        check(shared->erases==1&&shared->commits==1,"disconnect must finish the in-flight page then stop further writes");
        const auto manifest=read_file(std::filesystem::path(app.snapshot().log_directory)/"flash_1_page3826.txt");
        check(manifest.find("pages_written=1")!=std::string::npos&&manifest.find("cancelled=1")!=std::string::npos,"partial flash cancellation must retain page accounting");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,0);wait_until([&]{return !app.snapshot().busy;});
        check(app.snapshot().connected&&app.snapshot().flash_progress==1,"sector-aligned page zero must skip the empty preceding neighbor read");
        check(shared->erases==1&&shared->commits==100,"page zero still writes exactly 100 pages");
        const auto manifest=read_file(std::filesystem::path(app.snapshot().log_directory)/"flash_1_page0.txt");
        check(manifest.find("neighbors_verified=1")!=std::string::npos,"aligned first page must complete neighbor verification");
    }
    {
        auto shared=std::make_shared<Shared>();shared->flash=true;shared->sector_erase=true;
        msu2app::Controller app(root,dependencies(shared));app.flash_image(s,3826);wait_until([&]{return !app.snapshot().busy;});
        check(shared->erases==1&&shared->commits==100,"sector simulation writes the complete requested image");
        check(!app.snapshot().connected&&shared->leases==0,"neighbor mismatch must stop and release the device");
        const auto folder=std::filesystem::path(app.snapshot().log_directory);
        const auto manifest=read_file(folder/"flash_1_page3826.txt");
        check(manifest.find("neighbors_verified=0")!=std::string::npos,"physical-sector simulation must detect neighboring data loss");
        check(read_file(folder/"flash_1_page3826_backup.bin").size()==28672,"neighbor failure retains the original sector backup");
    }
}
void test_guard_key(){
    // Exact SHA-256 prefix from Python's existing shared guard convention.
    check(msu2app::serial_lock_key("/dev/cu.offline-edge-msu2")=="ba2eef120cfe02572b8e","C++ lock key must match Python guard's SHA-256 prefix");
    check(msu2app::serial_lock_key("/dev/tty.offline-edge-msu2")==msu2app::serial_lock_key("/dev/cu.offline-edge-msu2"),"cu and tty aliases must share the same lease key");
}
void test_ui_telemetry(const std::string& root){
    {
        auto shared=std::make_shared<Shared>();shared->source_delay_ms=100;
        msu2app::Controller app(root,dependencies(shared));app.start_stream(settings());
        wait_until([&]{return app.snapshot().sent>=3;});
        app.stop();wait_until([&]{return !app.snapshot().busy;});
        const auto state=app.snapshot();
        check(state.capture_dropped>0,"slow source must report elapsed capture slots");
        check(state.queue_dropped==0,"a slow source with fast transport cannot be labeled as waiting-frame replacement");
        check(state.ack_timeouts==0&&state.handshake_failures==0&&state.transport_errors==0,"source cadence misses are not serial errors");
        const auto events=read_file(std::filesystem::path(state.log_directory)/"events.log");
        check(events.find("capture_slots_missed="+std::to_string(state.capture_dropped))!=std::string::npos,"final source count must be retained in evidence");
        std::cout<<"Telemetry slow source: capture_slots_missed="<<state.capture_dropped<<" waiting_frames_replaced="<<state.queue_dropped<<'\n';
    }
    {
        auto shared=std::make_shared<Shared>();shared->hold_window=true;
        auto s=settings();s.fps=10;s.timeout_ms=1000;
        msu2app::Controller app(root,dependencies(shared));app.start_stream(s);
        wait_until([&]{return shared->window_started.load();});
        // Calls increment before making the next image. Seven calls guarantee
        // five subsequent frames have already reached the waiting slot.
        wait_until([&]{return shared->source_calls>=7;});
        shared->hold_window=false;
        wait_until([&]{return app.snapshot().queue_dropped>=4&&app.snapshot().sent>=2;});
        app.stop();wait_until([&]{return !app.snapshot().busy;});
        const auto state=app.snapshot();
        check(state.capture_dropped==0,"fast source during a gated send must not count waiting-frame replacement as capture misses");
        check(state.queue_dropped>=4&&state.dropped>=4,"only waiting frames are replaced while the in-flight frame completes");
        check(state.ack_timeouts==0&&state.handshake_failures==0&&state.transport_errors==0,"waiting-frame replacements are not serial errors");
        const auto events=read_file(std::filesystem::path(state.log_directory)/"events.log");
        check(events.find("waiting_frames_replaced="+std::to_string(state.queue_dropped))!=std::string::npos,"final waiting-frame count must be retained in evidence");
        std::cout<<"Telemetry gated send: capture_slots_missed="<<state.capture_dropped<<" waiting_frames_replaced="<<state.queue_dropped<<" observed_gaps="<<state.dropped<<'\n';
    }
}
} // namespace
int main(int argc,char** argv){
    const std::string root=argc>1?argv[1]:"/tmp/msu2-controller-edge-tests";
    const std::string selected=argc>2?argv[2]:"all";
    try{
        if(selected=="all"||selected=="pause")test_pause_waiting(root);
        if(selected=="all"||selected=="csv")test_failure_csv(root);
        if(selected=="all"||selected=="reconnect")test_reconnect_reference(root);
        if(selected=="all"||selected=="bound")test_reconnect_bound(root);
        if(selected=="all"||selected=="guard-second-window")test_guard_second_window(root);
        if(selected=="all"||selected=="guard-partial-payload")test_guard_partial_payload(root);
        if(selected=="all"||selected=="write-split")test_write_split(root);
        if(selected=="all"||selected=="guard-residual")test_guard_residual_before_window(root);
        if(selected=="all"||selected=="guard-stop-race")test_guard_stop_competes_with_stop_request(root);
        if(selected=="all"||selected=="pair-late-ack")test_pair_late_ack_recovery(root);
        if(selected=="all"||selected=="pair-after-discard"){
            const char* old=std::getenv("MSU2_DIAGNOSTICS");
            const std::string saved=old?old:"";
            const bool had=old!=nullptr;
            check(setenv("MSU2_DIAGNOSTICS","1",1)==0,"enable recovery diagnostics");
            test_pair_ack_after_discard(root,false);
            test_pair_ack_after_discard(root,true);
            if(had)setenv("MSU2_DIAGNOSTICS",saved.c_str(),1);else unsetenv("MSU2_DIAGNOSTICS");
        }
        if(selected=="all"||selected=="pair-failed-no-payload")test_pair_failed_ack_has_no_payload(root);
        if(selected=="all"||selected=="pair-diff-timeout")test_pair_diff_timeout_recovery(root);
        if(selected=="all"||selected=="pair-overflow"){alarm(35);test_pair_recovery_during_diagnostic_overflow(root);alarm(0);}
        if(selected=="all"||selected=="pair-partial-bound")test_pair_partial_payload_recovery_bound(root);
        if(selected=="all"||selected=="pair-identity")test_pair_identity_recovery(root);
        if(selected=="all"||selected=="stop-backoff")test_stop_during_recovery_backoff(root);
        if(selected=="all"||selected=="pair-refresh")test_pair_failed_handshake_and_refresh(root);
        if(selected=="all"||selected=="paused-reconnect")test_paused_reconnect(root);
        if(selected=="all"||selected=="source")test_source_error(root);
        if(selected=="all"||selected=="idle")test_idle_renewal(root);
        if(selected=="all"||selected=="handshake-wait")test_handshake_wait(root);
        if(selected=="all"||selected=="lifecycle-stress")test_lifecycle_stress(root);
        if(selected=="all"||selected=="idle-recovery")test_idle_recovery(root,true);
        if(selected=="all"||selected=="idle-no-recovery")test_idle_recovery(root,false);
        if(selected=="all"||selected=="separated-recoveries")test_separated_recoveries(root);
        if(selected=="all"||selected=="guard-paths")test_guard_paths(root);
        if(selected=="all"||selected=="flash")test_flash_backup(root);
        if(selected=="all"||selected=="guard")test_guard_key();
        if(selected=="all"||selected=="telemetry")test_ui_telemetry(root);
        std::cout<<"Controller edge tests passed: "<<selected<<" (fake transport/source; no serial device opened)\n";return 0;
    }catch(const std::exception& error){std::cerr<<"Controller edge test failed ["<<selected<<"]: "<<error.what()<<'\n';return 1;}
}
