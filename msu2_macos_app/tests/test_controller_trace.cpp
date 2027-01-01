// Offline controller diagnostics integration test; no device or screen access.
#include "msu2app/controller.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>
using namespace std::chrono_literals;
namespace {
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct ActiveCount {
    explicit ActiveCount(std::atomic<unsigned>& count):count(count){++count;}
    ~ActiveCount(){--count;}
    ActiveCount(const ActiveCount&)=delete;
    ActiveCount& operator=(const ActiveCount&)=delete;
    std::atomic<unsigned>& count;
};
struct FakeResources {
    std::atomic<unsigned> leases{0}, transports{0}, callbacks{0}, captures{0}, writes{0};
};
struct Fake final:msu2::Transport {
    explicit Fake(FakeResources& resources):resources(resources),active(resources.transports){}
    FakeResources& resources;
    ActiveCount active;
    std::deque<std::uint8_t> rx{0,'M','S','N','0','1'};
    std::size_t read(std::uint8_t* dst,std::size_t cap,msu2::Milliseconds timeout) override {
        if(rx.empty()){std::this_thread::sleep_for(std::min(timeout,msu2::Milliseconds(1)));return 0;}
        auto n=std::min(cap,rx.size());for(std::size_t i=0;i<n;++i){dst[i]=rx.front();rx.pop_front();}return n;
    }
    void discard_input() override {rx.clear();}
    void write_all(const std::uint8_t* p,std::size_t n,msu2::Milliseconds) override {
        ++resources.writes;
        if(n==6&&p[0]==0)rx.insert(rx.end(),p,p+n);
        else if(n==18&&p[0]==2&&p[1]==0)rx.insert(rx.end(),{2,3,7,0,0,0});
    }
};
msu2app::Dependencies dependencies(FakeResources& resources){
    msu2app::Dependencies d;
    d.lease=[&resources](const std::string&){return std::make_shared<ActiveCount>(resources.leases);};
    d.transport=[&resources](const std::string&){return std::make_unique<Fake>(resources);};
    d.source=[&resources](const msu2app::Settings& settings,unsigned id){
        ActiveCount active(resources.callbacks);
        ++resources.captures;
        return msu2::make_pattern(settings.source,id);
    };
    return d;
}
template<class F>void wait_until(F pred,const char* message="controller wait timed out"){
    const auto deadline=std::chrono::steady_clock::now()+5s;
    while(!pred()){
        check(std::chrono::steady_clock::now()<deadline,message);
        std::this_thread::sleep_for(5ms);
    }
}
std::vector<std::string> parse(const std::string& line){std::vector<std::string> fields;std::string field;bool quoted=false;
    for(std::size_t i=0;i<line.size();++i){char c=line[i];if(c=='"'){if(quoted&&i+1<line.size()&&line[i+1]=='"'){field+='"';++i;}else quoted=!quoted;}else if(c==','&&!quoted){fields.push_back(field);field.clear();}else field+=c;}
    check(!quoted,"unterminated CSV quote");fields.push_back(field);return fields;
}
std::string exercise(const std::string& root,bool enabled){
    if(enabled)setenv("MSU2_DIAGNOSTICS","1",1);else unsetenv("MSU2_DIAGNOSTICS");
    FakeResources resources;
    std::string dir;{
        msu2app::Controller app(root,dependencies(resources));dir=app.snapshot().log_directory;
        msu2app::Settings s;s.port="/dev/offline-trace";s.source="moving";s.fps=30;s.timeout_ms=30;s.chunk=60;
        app.connect(s);wait_until([&]{return !app.snapshot().busy;});check(app.snapshot().connected,"connect failed");
        app.start_stream(s);wait_until([&]{return app.snapshot().sent>=2;});app.stop();wait_until([&]{return !app.snapshot().busy;});
        app.disconnect();wait_until([&]{return !app.snapshot().connected&&!app.snapshot().busy;});
        app.connect(s);wait_until([&]{return !app.snapshot().busy;});check(app.snapshot().connected,"second connect failed");
        app.disconnect();wait_until([&]{return !app.snapshot().connected&&!app.snapshot().busy;});
    }return dir;
}
void verify(const std::string& dir){
    std::ifstream in(dir+"/diagnostics.csv");check(bool(in),"missing diagnostics CSV");std::string line;check(bool(std::getline(in,line)),"missing CSV header");
    check(line=="t_us,kind,stage,result,frame,patch,v0,v1,v2,v3,v4,v5,rx_len,rx_hex,detail","unexpected CSV header");
    bool meta=false,write_split=false,connect=false,capture=false,identity=false,pts=false,callback=false,frame=false,patch=false,ack=false,stream_end=false,log_end=false;unsigned rows=0, event_rows=0, handshakes=0;
    std::int64_t lost_total=0, end_written=-1, end_lost=-1, end_failed=-1;
    while(std::getline(in,line)){auto f=parse(line);check(f.size()==15,"CSV field count");++rows;
        check(!log_end,"row after log end");
        if(f[1]!="log")++event_rows;
        if(f[2]=="handshake_banner"||f[2]=="handshake"||f[2]=="handshake_echo"){
            check(f[4]=="-1"&&f[5]=="-1","handshake inherited frame or patch context");
            if(f[1]=="rx"&&f[2]=="handshake_banner"&&f[3]=="ok")++handshakes;
        }
        auto time=std::stoll(f[0]);check(time>=0,"negative event time");for(int i=4;i<=12;++i)(void)std::stoll(f[i]);
        auto rx=std::stoul(f[12]);check(rx<=6&&f[13].size()==2*rx,"invalid bounded response");
        if(rx){
            check(f[1]=="rx"&&f[3]=="ok","raw bytes only on identified successful RX");
            const bool banner=f[2]=="handshake_banner"&&f[13]=="004d534e3031";
            const bool echo=f[2]=="handshake_echo"&&f[13]=="004d534e434e";
            const bool ack=f[2]=="window_ack"&&f[13]=="020307000000";
            const bool orientation_ack=f[2]=="orientation_ack"&&f[13]=="0203";
            check(banner||echo||ack||orientation_ack,"unexpected raw RX bytes in CSV");
        }
        if(f[1]=="rxclass"||f[1]=="rxread")check(rx==0&&f[13].empty(),"RX classification must not expose bytes");
        if(f[1]=="session"&&f[2]=="meta"&&f[3]=="stream_begin"){meta=true;check(f[6]=="1"&&f[7]=="30"&&f[8]=="1"&&f[9]=="1"&&f[10]=="60"&&f[11]=="30","stream metadata values");check(f[14].find("source=moving")!=std::string::npos&&f[14].find("csv=stream_1.csv")!=std::string::npos,"stream metadata detail");}
        if(f[1]=="session"&&f[2]=="meta"&&f[3]=="write_split"){write_split=true;check(f[14]=="spread","the log must name the write split");}
        if(f[1]=="connect"&&f[2]=="open"&&f[3]=="begin"){connect=true;check(f[14]=="/dev/offline-trace","CSV quoted detail");}
        if(f[1]=="capture"&&f[2]=="source")capture=true;
        if(f[1]=="capture"&&f[2]=="identity"){identity=true;check(f[3]=="unavailable"&&f[13].empty(),"fake source identity should be unavailable without RX bytes");}
        if(f[1]=="capture"&&f[2]=="pts_opaque"){pts=true;check(f[3]=="unavailable"&&f[13].empty(),"fake source opaque PTS should be unavailable without RX bytes");}
        if(f[1]=="frame"&&f[2]=="callback_to_host"){callback=true;check(f[3]=="unavailable"&&f[6]=="-1"&&f[13].empty(),"fake source callback age should be unavailable (-1) without RX bytes");}
        if(f[1]=="frame"&&f[2]=="done")frame=true;
        if(f[1]=="patch"&&f[2]=="rect"){patch=true;check(std::stoll(f[4])>=0&&std::stoll(f[5])>=0,"patch context");}
        if(f[1]=="rx"&&f[2]=="window_ack"&&f[3]=="ok")ack=true;
        if(f[1]=="stream"&&f[2]=="end")stream_end=true;
        if(f[1]=="log"&&f[2]=="lost"){lost_total+=std::stoll(f[6]);check(std::stoll(f[6])>0&&std::stoll(f[7])==lost_total,"loss accounting");}
        if(f[1]=="log"&&f[2]=="end"){log_end=true;end_written=std::stoll(f[6]);end_lost=std::stoll(f[7]);end_failed=std::stoll(f[8]);}
    }
    check(rows>0&&meta&&write_split&&connect&&capture&&identity&&pts&&callback&&frame&&patch&&ack&&stream_end&&log_end,"missing expected trace events");
    check(handshakes==2,"expected two successful handshakes");
    check(end_written==event_rows&&end_lost==lost_total&&end_failed==0,"log end counts do not match rows");
}

class GatedOutput final:public std::stringbuf {
public:
    void arm(){
        std::lock_guard<std::mutex> lock(mutex);
        armed=true;
    }
    bool wait_blocked(){
        std::unique_lock<std::mutex> lock(mutex);
        return wake.wait_for(lock,5s,[&]{return entered;});
    }
    void release(){
        std::lock_guard<std::mutex> lock(mutex);
        released=true;
        wake.notify_all();
    }
    std::atomic<unsigned> calls{0}, flushes{0}, active_flushes{0};
    std::atomic<bool> timed_out{false};
protected:
    std::streamsize xsputn(const char* data,std::streamsize count) override {
        ++calls;
        return std::stringbuf::xsputn(data,count);
    }
    int_type overflow(int_type ch) override {
        ++calls;
        return std::stringbuf::overflow(ch);
    }
    int sync() override {
        ++calls;
        ActiveCount active(active_flushes);
        std::unique_lock<std::mutex> lock(mutex);
        if(armed&&!entered){
            entered=true;
            wake.notify_all();
            if(!wake.wait_for(lock,15s,[&]{return released;})){
                timed_out=true;
                return -1;
            }
        }
        ++flushes;
        return 0;
    }
private:
    std::mutex mutex;
    std::condition_variable wake;
    bool armed=false,entered=false,released=false;
};

constexpr auto overflow_warning="診斷緩衝已滿，部分診斷事件遺失";
void verify_overflow(const std::string& csv,const std::filesystem::path& dir){
    std::istringstream input(csv);
    std::string line;
    check(bool(std::getline(input,line)),"overflow CSV missing header");
    std::int64_t written=0,lost=0;
    bool chunks=false,closed=false,ended=false;
    while(std::getline(input,line)){
        const auto fields=parse(line);
        check(fields.size()==15&&!ended,"invalid overflow CSV row");
        if(fields[1]!="log"){
            ++written;
            chunks|=fields[1]=="tx"&&fields[2]=="payload_chunk";
            closed|=fields[1]=="connect"&&fields[2]=="close";
        }else if(fields[2]=="lost"){
            const auto batch=std::stoll(fields[6]);
            lost+=batch;
            check(batch>0&&std::stoll(fields[7])==lost,"overflow count does not match loss rows");
        }else if(fields[2]=="end"){
            ended=true;
            check(std::stoll(fields[6])==written&&std::stoll(fields[7])==lost&&fields[8]=="0",
                  "overflow log,end counts do not match written, lost, and write-failure rows");
        }
    }
    check(ended&&lost>0&&chunks&&closed,"missing overflow, post-drain disconnect, or log,end trace");

    std::ifstream events(dir/"events.log");
    check(bool(events),"overflow case missing events.log");
    unsigned warnings=0;
    bool summary=false;
    const auto totals="written="+std::to_string(written)+" lost_full="+std::to_string(lost)
        +" lost_after_failure=0 write_failed=0；diagnostics.csv 不完整";
    while(std::getline(events,line)){
        if(line.find(overflow_warning)!=std::string::npos)++warnings;
        check(line.find("診斷紀錄寫入失敗")==std::string::npos,"overflow reported as a write failure");
        if(line.find("診斷紀錄結束")!=std::string::npos)summary=line.find(totals)!=std::string::npos;
    }
    check(warnings==1&&summary,"missing or repeated overflow warning, or incorrect final summary");
}

void exercise_overflow(const std::string& root){
    check(setenv("MSU2_DIAGNOSTICS","2",1)==0,"could not enable trace chunks");
    GatedOutput buffer;
    FakeResources resources;
    auto deps=dependencies(resources);
    deps.diagnostic_output=[&]{return std::make_unique<std::ostream>(&buffer);};
    std::string dir;
    {
        msu2app::Controller app(root,std::move(deps));
        // Release the writer during unwinding, before Controller tries to join it.
        struct ReleaseGate {
            GatedOutput& out;
            ~ReleaseGate(){out.release();}
        } release_gate{buffer};

        dir=app.snapshot().log_directory;
        check(buffer.flushes>=1,"diagnostics startup did not flush");
        buffer.arm();
        check(buffer.wait_blocked(),"diagnostics writer did not reach flush gate");
        const auto before_drain=buffer.flushes.load();

        msu2app::Settings settings;
        settings.port="/dev/offline-trace-overflow";
        settings.source="moving";
        settings.fps=30;
        settings.pair=true;
        settings.differential=false;
        settings.chunk=60;
        settings.timeout_ms=200;
        app.start_stream(settings);
        wait_until([&]{
            const auto state=app.snapshot();
            check(state.busy,"stream stopped before diagnostics overflow");
            return std::any_of(state.logs.begin(),state.logs.end(),[](const auto& entry){
                return entry.find(overflow_warning)!=std::string::npos;
            });
        },"no overflow warning while diagnostics flush was blocked");
        const auto sent_on_warning=app.snapshot().sent;
        const auto writes_on_warning=resources.writes.load();
        wait_until([&]{
            const auto state=app.snapshot();
            check(state.connected&&state.streaming,"overflow interrupted streaming");
            return state.sent>=sent_on_warning+2&&resources.writes>writes_on_warning;
        },"no further fake frames after the overflow warning");

        app.stop();
        wait_until([&]{return !app.snapshot().busy;},"stream did not stop under diagnostics backpressure");
        check(app.snapshot().connected&&resources.transports==1&&resources.leases==1&&resources.callbacks==0,
              "Stop did not retain the connection or join the fake source");
        check(buffer.flushes==before_drain&&buffer.active_flushes==1&&!buffer.timed_out,
              "writer did not stay blocked through stream Stop");
        buffer.release();
        wait_until([&]{return buffer.flushes>=before_drain+2;},"writer did not drain after releasing the gate");

        app.disconnect();
        wait_until([&]{return !app.snapshot().connected;},"disconnect timed out after writer drain");
        check(resources.transports==0&&resources.leases==0,"disconnect left fake resources active");
    }
    check(!buffer.timed_out&&buffer.active_flushes==0&&resources.transports==0
          &&resources.leases==0&&resources.callbacks==0,"teardown left offline resources active");
    const auto captures=resources.captures.load(),writes=resources.writes.load(),calls=buffer.calls.load();
    std::this_thread::sleep_for(50ms);
    check(resources.captures==captures&&resources.writes==writes&&buffer.calls==calls,
          "offline callback or output activity continued after teardown");
    verify_overflow(buffer.str(),dir);
    std::cout<<"Controller diagnostics overflow passed (fake source, transport and streambuf)\n";
}
}
int main(int argc,char** argv){try{
    std::string root=argc>1?argv[1]:"/tmp/msu2-controller-trace-"+std::to_string(getpid());
    const char* old=std::getenv("MSU2_DIAGNOSTICS");const bool had=old;const std::string saved=old?old:"";
    auto disabled=exercise(root,false);check(!std::filesystem::exists(disabled+"/diagnostics.csv"),"diagnostics should default off");
    auto enabled=exercise(root,true);verify(enabled);
    // Bound the attempt even if a regression prevents Stop or a destructor from returning.
    alarm(35);
    exercise_overflow(root);
    alarm(0);
    if(had)setenv("MSU2_DIAGNOSTICS",saved.c_str(),1);else unsetenv("MSU2_DIAGNOSTICS");
    std::cout<<"Controller diagnostics offline tests passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"Controller diagnostics test failed: "<<e.what()<<'\n';return 1;}}
