#include "msu2/session.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <limits>
#include <stdexcept>

namespace msu2 {
namespace {
using Clock=std::chrono::steady_clock;
constexpr std::array<std::uint8_t,2> orientation_prefix{2,3};
Milliseconds remaining(Clock::time_point deadline) {
    const auto delta=deadline-Clock::now();
    if(delta<=Clock::duration::zero()) return Milliseconds(0);
    return std::max(Milliseconds(1),std::chrono::duration_cast<Milliseconds>(delta));
}
double millis(Clock::duration d) {return std::chrono::duration<double,std::milli>(d).count();}
// Received-byte counts for one wait; only filled while tracing. Raw bytes are
// kept only for the pattern the caller's acceptance rule matched.
// The classifier counts occurrences of three known patterns in the bytes the
// wait already read, across read boundaries, using only the last 6 bytes. It
// is not an acceptance rule and never changes what the wait accepts.
struct RxTrace {
    static constexpr std::size_t max_reads=32;
    Clock::time_point begin=Clock::now();
    std::size_t total=0, reads=0, trimmed=0;
    std::int64_t first_byte_us=-1;
    std::uint64_t last6=0; // last 6 received bytes, oldest in bits 47..40
    std::int64_t banners=0, echoes=0, prefixes=0;
    std::array<std::int64_t,max_reads> read_us; // filled up to min(reads,max_reads)
    std::array<std::size_t,max_reads> read_len;
    void add(const std::uint8_t* data,std::size_t n) {
        const auto t=trace_us(Clock::now()-begin);
        if(first_byte_us<0) first_byte_us=t;
        if(reads<max_reads) {read_us[reads]=t; read_len[reads]=n;}
        for(std::size_t i=0;i<n;++i) {
            last6=((last6<<8)|data[i])&0xffffffffffffULL;
            const auto seen=total+i+1;
            if(seen>=2 && (last6&0xffff)==0x0203) ++prefixes;
            if(seen<6) continue;
            const auto d1=std::uint8_t(last6>>8), d0=std::uint8_t(last6);
            if((last6>>16)==0x004d534eULL && d1>='0' && d1<='9' && d0>='0' && d0<='9') ++banners;
            else if(last6==0x004d534e434eULL) ++echoes;
        }
        ++reads; total+=n;
    }
};
// Follows the stage's rx row. Per-read rows are omitted for a wait that
// matched in its only read, since rx first_byte_us and rx_total equal them.
void record_rx_class(TraceSink& sink,TraceEvent e,const RxTrace& rx,bool matched) {
    const auto recorded=std::min(rx.reads,RxTrace::max_reads);
    e.kind="rxclass";
    e.v={std::int64_t(rx.total),rx.banners,rx.echoes,rx.prefixes,std::int64_t(recorded),std::int64_t(rx.reads-recorded)};
    sink.record(e);
    if(matched && rx.reads<=1) return;
    e.kind="rxread"; e.result="read";
    for(std::size_t i=0;i<recorded;++i) {
        e.v={std::int64_t(i),rx.read_us[i],std::int64_t(rx.read_len[i]),0,0,0};
        sink.record(e);
    }
}
// Write lengths below are counted in 6-byte commands, so a run of writes is a
// multiple of 64 B exactly when its sum is a multiple of 32.
using Writes=std::vector<std::uint8_t>;
constexpr std::size_t packet_units=32, window_units=3;
constexpr std::size_t main_units=9, filler_units=8, max_units=10;
constexpr std::size_t run_target=16;  // shortest run of 60 B full frames that completed on hardware
constexpr std::size_t page_units=4096/6; // Apple's published older driver merges at most one page
std::size_t shortest_run(const Writes& writes) {
    std::array<std::size_t,packet_units> seen{}; // position + 1 of each prefix sum
    std::size_t sum=0,best=std::numeric_limits<std::size_t>::max();
    seen[0]=1;
    for(std::size_t i=0;i<=writes.size();++i) {
        sum=(sum+(i<writes.size()?writes[i]:window_units))%packet_units;
        if(seen[sum]) best=std::min(best,i+2-seen[sum]);
        seen[sum]=i+2;
    }
    return best;
}
// True if, in a payload of up to one page, everything after the first one or
// two writes is a multiple of 64 B, with or without the next window. Short
// payloads appeared to leave the host that way.
bool rest_hits_packet(const Writes& writes) {
    std::size_t rest=0;
    for(auto n:writes) rest+=n;
    if(rest>page_units) return false;
    for(std::size_t i=0;i<2 && i+1<writes.size();++i) {
        rest-=writes[i];
        if(rest%packet_units==0 || (rest+window_units)%packet_units==0) return true;
    }
    return false;
}
bool acceptable(const Writes& writes) {
    return shortest_run(writes)>=run_target && !rest_hits_packet(writes);
}
// count writes of size, with fillers of other placed every gap writes, the last
// one followed by tail writes. False if they do not fit.
bool arrange(Writes& out,std::size_t count,std::size_t size,std::size_t fillers,std::size_t other,std::size_t gap,std::size_t tail) {
    if(fillers && tail+(fillers-1)*gap>=count) return false;
    out.assign(count,static_cast<std::uint8_t>(size));
    for(std::size_t i=0;i<fillers;++i) out[count-1-tail-i*gap]=static_cast<std::uint8_t>(other);
    return true;
}
Writes plan_units(std::size_t total) {
    Writes writes;
    // 54 B writes with 0..8 fillers of 48 B. 18 apart and 14 before the end
    // give runs of 22 or more. Fits every payload above 7512 B.
    const auto fillers=(main_units-total%main_units)%main_units;
    if(arrange(writes,(total+fillers)/main_units,main_units,fillers,filler_units,18,14) && acceptable(writes)) return writes;
    Writes plain(total/max_units,std::uint8_t(max_units));
    if(total%max_units) plain.push_back(static_cast<std::uint8_t>(total%max_units));
    if(acceptable(plain)) return plain;
    // Too short for that spacing: take the fewest writes of one main size plus
    // up to eight equally spaced fillers that are acceptable.
    Writes best;
    for(std::size_t size=main_units;size>=2 && best.empty();--size)
        for(std::size_t other=max_units;other>=1;--other)
            for(std::size_t n=0;n<=8 && n*other<=total;++n) {
                if(other==size || (total-n*other)%size) continue;
                const auto count=(total-n*other)/size+n;
                if(!best.empty() && count>=best.size()) continue;
                bool found=false;
                for(std::size_t gap=1;gap<=(n>1?24:1) && !found;++gap)
                    for(std::size_t tail=0;tail<=(n?24:0) && !found;++tail) {
                        if(!arrange(writes,count,size,n,other,gap,tail)) break;
                        found=acceptable(writes);
                    }
                if(found) best=writes;
            }
    return best.empty()?plain:best;
}
}
std::vector<std::uint8_t> plan_payload_writes(std::size_t payload_bytes) {
    if(payload_bytes==0 || payload_bytes%6) throw std::invalid_argument("payload must be a positive multiple of 6");
    auto writes=plan_units(payload_bytes/6);
    for(auto& n:writes) n=static_cast<std::uint8_t>(n*6);
    return writes;
}
Session::Session(Transport& t,SessionOptions o):transport_(t),options_(o),owner_(std::this_thread::get_id()) {
    if(o.handshake_timeout.count()<=0 || o.io_timeout.count()<=0 || o.write_chunk<6 || o.write_chunk%6 || o.write_chunk>65532)
        throw std::invalid_argument("timeouts must be positive; write chunk must be 6..65532 and divisible by 6");
}
void Session::require_owner() const {
    if(owner_!=std::this_thread::get_id()) throw std::logic_error("Session must be used by its owning thread");
}
TraceEvent Session::trace_event(const char* kind,const char* stage,const char* result) const {
    TraceEvent e; e.t_ns=trace_now_ns(); e.kind=kind; e.stage=stage; e.result=result;
    e.frame=trace_frame_; e.patch=trace_patch_; return e;
}
void Session::trace_tx(const char* stage,std::size_t length,std::int64_t write_us,std::size_t offset,std::size_t index) const {
    auto e=trace_event("tx",stage,"ok");
    e.v={std::int64_t(length),write_us,std::int64_t(offset),std::int64_t(index),0,0};
    options_.trace->record(e);
}
// Called from a catch block: records which I/O step raised and its message.
void Session::trace_failure(const char* stage,std::size_t done,std::int64_t elapsed_us) const {
    if(!options_.trace) return;
    auto e=trace_event("fail",stage,"exception");
    e.v[0]=std::int64_t(done); e.v[1]=elapsed_us;
    try {throw;} catch(const std::exception& error) {trace_detail(e,error.what());} catch(...) {trace_detail(e,"unknown exception");}
    options_.trace->record(e);
}
void Session::wait_pattern(const std::vector<std::uint8_t>& pattern,Milliseconds timeout,const char* stage) {
    const auto deadline=Clock::now()+timeout;
    std::vector<std::uint8_t> pending;
    std::array<std::uint8_t,512> buf{};
    RxTrace rx;
    last_response_.clear();
    const auto report=[&](const char* result,std::int64_t match_offset) {
        if(!options_.trace) return;
        auto e=trace_event("rx",stage,result);
        const auto trailing=match_offset<0?0:std::int64_t(rx.total)-match_offset-std::int64_t(pattern.size());
        e.v={trace_us(Clock::now()-rx.begin),std::int64_t(rx.total),std::int64_t(rx.reads),rx.first_byte_us,match_offset,trailing};
        if(match_offset>=0) {
            e.rx_len=std::uint8_t(std::min(pattern.size(),e.rx.size()));
            std::copy_n(pattern.begin(),e.rx_len,e.rx.begin());
        }
        options_.trace->record(e);
        e.rx_len=0;
        record_rx_class(*options_.trace,e,rx,match_offset>=0);
    };
    while(Clock::now()<deadline) {
        auto n=transport_.read(buf.data(),buf.size(),std::min(remaining(deadline),Milliseconds(50)));
        if(n>buf.size()) throw std::runtime_error("transport returned an invalid byte count");
        if(!n) continue;
        if(options_.trace) rx.add(buf.data(),n);
        pending.insert(pending.end(),buf.begin(),buf.begin()+static_cast<std::ptrdiff_t>(n));
        auto p=std::search(pending.begin(),pending.end(),pattern.begin(),pattern.end());
        if(p!=pending.end()) {last_response_=pending;report("ok",std::int64_t(rx.trimmed)+(p-pending.begin()));return;}
        if(pending.size()>pattern.size()-1) {
            rx.trimmed+=pending.size()-(pattern.size()-1);
            pending.erase(pending.begin(),pending.end()-static_cast<std::ptrdiff_t>(pattern.size()-1));
        }
    }
    report("timeout",-1);
    throw std::runtime_error("response timeout (check exclusive port access, firmware and ACK mode)");
}
// Only the optional local diagnostic sink receives a bounded sample of
// rejected input. Never copy transmit buffers into trace events.
void Session::trace_guard(const char* stage,const char* result,const std::uint8_t* data,std::size_t n) const {
    if(!options_.trace) return;
    auto e=trace_event("guard",stage,result);
    e.rx_len=std::uint8_t(std::min(n,e.rx.size()));
    std::copy_n(data,e.rx_len,e.rx.begin());
    e.v={std::int64_t(n),n>e.rx_len,0,0,0,0};
    options_.trace->record(e);
}

// Bounded evidence for error messages, so the first anomaly is kept even when
// the optional diagnostic sink is off. Received bytes only, never TX data.
std::string Session::rx_evidence(const char* stage,const std::uint8_t* data,std::size_t n) const {
    static constexpr char hex[]="0123456789abcdef";
    std::string text=std::string(" [stage=")+stage+" frame="+std::to_string(trace_frame_)+" patch="+std::to_string(trace_patch_)+" rx=";
    for(std::size_t i=0;i<std::min(n,std::size_t(6));++i) {text+=hex[data[i]>>4];text+=hex[data[i]&15];}
    return text+(n>6?"...":"")+" rx_len="+std::to_string(n)+"]";
}

void Session::check_input(const char* stage) {
    std::array<std::uint8_t,512> buf;
    const auto start=Clock::now();
    const auto n=transport_.read(buf.data(),buf.size(),Milliseconds(0));
    if(n>buf.size()) throw std::runtime_error("transport returned an invalid byte count");
    if(n) {
        trace_guard(stage,"unexpected",buf.data(),n);
        throw UnexpectedReply("unexpected response: queued input"+rx_evidence(stage,buf.data(),n));
    }
    if(options_.trace) {
        auto e=trace_event("io",stage,"ok");
        e.v[0]=trace_us(Clock::now()-start);
        options_.trace->record(e);
    }
}

// Parse from byte zero. Only complete version broadcasts may precede the
// echo. The banner wait ends after a new broadcast, or handshake_fresh_wait
// after the first complete one, and only once no input is queued, so a queued
// echo cannot win.
int Session::wait_control(Reply expected,Clock::time_point deadline,const char* stage) {
    RxTrace rx;
    constexpr Command ack{2,3,7,0,0,0};
    Command packet{};
    std::size_t used=0;
    int version=-1;
    auto last_byte=Clock::now(),send_by=deadline;
    bool quiet=false,packet_fresh=false,fresh=false;
    last_response_.clear();
    auto report=[&](const char* result,bool ok) {
        if(!options_.trace) return;
        auto e=trace_event("rx",stage,result);
        e.v={trace_us(Clock::now()-rx.begin),std::int64_t(rx.total),std::int64_t(rx.reads),rx.first_byte_us,
             ok?std::int64_t(rx.total)-6:-1,0};
        if(expected==Reply::banner) {e.v[5]=e.v[4];e.v[4]=ok?version:-1;}
        if(ok) {e.rx=packet;e.rx_len=6;}
        options_.trace->record(e);
        e.rx_len=0;e.rx={};
        record_rx_class(*options_.trace,e,rx,ok);
    };
    std::array<std::uint8_t,512> buf;
    const auto have_banner=[&]{return expected==Reply::banner && version>=0 && !used;};
    while(Clock::now()<deadline || have_banner()) {
        if(expected==Reply::banner && options_.handshake_cancelled && options_.handshake_cancelled()) {
            report("cancelled",false);
            throw HandshakeCancelled("handshake cancelled before sending");
        }
        const bool seen=have_banner();
        const bool polled=seen && (fresh || Clock::now()>=send_by);
        auto slice=std::min(remaining(seen?send_by:deadline),Milliseconds(50));
        if(expected==Reply::banner && !quiet) slice=std::min(slice,handshake_quiet);
        const auto n=transport_.read(buf.data(),buf.size(),polled?Milliseconds(0):slice);
        const bool late=Clock::now()>=deadline;
        if(n>buf.size()) throw std::runtime_error("transport returned an invalid byte count");
        if(n && options_.trace) rx.add(buf.data(),n);
        if(polled && !n) {handshake_timing_.fresh=fresh;report("ok",true);return version;}
        // After a complete broadcast in time, one read may return late. What it
        // brought is still parsed, and the next read only polls.
        if(late && (polled || !seen)) {
            if(n) trace_guard(stage,"late",buf.data(),n);
            report(n?"late":"timeout",false);
            throw ReplyTimeout("response timeout: control reply deadline"+(n?rx_evidence(stage,buf.data(),n):used?rx_evidence(stage,packet.data(),used):std::string{}));
        }
        const bool after_quiet=quiet;
        if(n) {last_byte=Clock::now();quiet=false;}
        else quiet=last_byte+handshake_quiet<=Clock::now();
        for(std::size_t i=0;i<n;++i) {
            const auto byte=buf[i];
            const bool digit=byte>='0' && byte<='9';
            const bool banner=expected!=Reply::window &&
                (used<4 ? byte==handshake_command[used] : digit && (used==4 || packet[4]!='C'));
            const bool echo=expected==Reply::echo && byte==handshake_command[used] && (used!=5 || packet[4]=='C');
            if(!(banner || echo || (expected==Reply::window && byte==ack[used]))) {
                trace_guard(stage,"unexpected",buf.data()+i,n-i);
                report("unexpected",false);
                throw UnexpectedReply("unexpected response: invalid control byte"+rx_evidence(stage,buf.data()+i,n-i));
            }
            if(!used) packet_fresh=after_quiet && !i;
            packet[used++]=byte;
            if(used!=packet.size()) continue;
            used=0;
            if(banner) {
                if(expected==Reply::echo) {++handshake_timing_.banners_during_echo;continue;}
                if(version<0) send_by=std::min(Clock::now()+handshake_fresh_wait,deadline);
                version=(packet[4]-'0')*10+packet[5]-'0';fresh=packet_fresh;
                ++handshake_timing_.banners_before;continue;
            }
            if(i+1<n) {
                trace_guard(stage,"unexpected",buf.data()+i+1,n-i-1);
                report("unexpected",false);
                throw UnexpectedReply("unexpected response: trailing data"+rx_evidence(stage,buf.data()+i+1,n-i-1));
            }
            last_response_.assign(packet.begin(),packet.end());
            report("ok",true);
            return version;
        }
    }
    report("timeout",false);
    throw ReplyTimeout("response timeout: incomplete control reply"+(used?rx_evidence(stage,packet.data(),used):std::string{}));
}

int Session::handshake() {
    require_owner();connected_=false;handshake_timing_={};
    const char* stage="handshake_banner";
    auto stage_start=Clock::now();
    const auto begin=stage_start;
    std::int64_t HandshakeTiming::*elapsed=&HandshakeTiming::wait_us;
    try {
        const int version=wait_control(Reply::banner,stage_start+options_.handshake_timeout,stage);
        handshake_timing_.wait_us=trace_us(Clock::now()-begin);
        if(options_.trace) {
            auto e=trace_event("io","handshake_ready",handshake_timing_.fresh?"fresh":"fallback");
            e.v={handshake_timing_.wait_us,handshake_timing_.banners_before,0,0,0,0};
            options_.trace->record(e);
        }
        stage="handshake";stage_start=Clock::now();handshake_timing_.sent=true;
        transport_.write_all(handshake_command.data(),handshake_command.size(),options_.io_timeout);
        const auto written=Clock::now();
        if(options_.trace) trace_tx(stage,handshake_command.size(),trace_us(written-stage_start));
        stage="handshake_echo"; stage_start=written;elapsed=&HandshakeTiming::echo_us;
        wait_control(Reply::echo,written+options_.io_timeout,stage);
        handshake_timing_.echo_us=trace_us(Clock::now()-written);
        stage="handshake_tail";stage_start=Clock::now();
        check_input(stage);
        connected_=true;return version;
    } catch(...) {
        if(handshake_timing_.*elapsed<=0) handshake_timing_.*elapsed=trace_us(Clock::now()-stage_start);
        trace_failure(stage,0,trace_us(Clock::now()-stage_start));throw;}
}
void Session::await_lcd(const Command& cmd,const char* stage) {
    if(options_.ack_mode==AckMode::echo) wait_pattern({cmd.begin(),cmd.end()},options_.io_timeout,stage);
    else wait_pattern({orientation_prefix.begin(),orientation_prefix.end()},options_.io_timeout,stage); // established legacy prefix only, not a frame-complete receipt
}
// The prefix rule may accept 02 03 while the last four bytes of the same
// reply are still in transit. Consume only those bytes, so the next window
// precheck does not mistake them for an anomaly. Acceptance is unchanged: a
// device that answers with two bytes merely waits out this short bound.
void Session::drain_orientation_tail(const char* stage) {
    const auto start=Clock::now();
    const auto deadline=start+std::min(options_.io_timeout,Milliseconds(50));
    const auto match=std::search(last_response_.begin(),last_response_.end(),orientation_prefix.begin(),orientation_prefix.end());
    const auto seen=static_cast<std::size_t>(last_response_.end()-match);
    std::array<std::uint8_t,6> buf{};
    const auto missing=seen<buf.size()?buf.size()-seen:0;
    std::size_t used=0;
    while(used<missing && Clock::now()<deadline) {
        const auto n=transport_.read(buf.data()+used,missing-used,remaining(deadline));
        if(n>missing-used) throw std::runtime_error("transport returned an invalid byte count");
        used+=n;
    }
    if(!options_.trace) return;
    auto e=trace_event("io",stage,used==missing?"ok":"short");
    e.v={trace_us(Clock::now()-start),std::int64_t(used),std::int64_t(missing),0,0,0};
    options_.trace->record(e);
}
void Session::set_orientation(unsigned value) {
    require_owner();if(!connected_)throw std::logic_error("handshake required before orientation");
    auto cmd=orientation_command(value);
    const char* stage="orientation";
    auto stage_start=Clock::now();
    try {
        transport_.discard_input();
        transport_.write_all(cmd.data(),cmd.size(),options_.io_timeout);
        if(options_.trace) trace_tx(stage,cmd.size(),trace_us(Clock::now()-stage_start));
        stage="orientation_ack"; stage_start=Clock::now();
        await_lcd(cmd,stage);
        stage="orientation_tail"; stage_start=Clock::now();
        drain_orientation_tail(stage);
    } catch(...) {connected_=false;trace_failure(stage,0,trace_us(Clock::now()-stage_start));throw;}
}
TransferStats Session::send(const EncodedFrame& frame) {
    require_owner();if(!connected_)throw std::logic_error("handshake required before sending");
    if(frame.payload.empty() || frame.payload.size()%6)throw std::invalid_argument("invalid encoded payload");
    TransferStats stats;
    // Planned before any I/O, so neither the window nor the payload deadline pays for it.
    const auto plan=options_.write_split==WriteSplit::spread?plan_payload_writes(frame.payload.size()):std::vector<std::uint8_t>{};
    const char* stage="window_precheck";
    auto stage_start=Clock::now();
    std::size_t pos=0;
    last_response_.clear();
    try {
        check_input(stage);
        const auto start=Clock::now();
        stage="window_write"; stage_start=start;
        transport_.write_all(frame.window.data(),frame.window.size(),options_.io_timeout);
        const auto written=Clock::now();
        if(options_.trace) trace_tx(stage,frame.window.size(),trace_us(written-start));
        stats.write_calls=1;
        stage="window_ack"; stage_start=written;
        wait_control(Reply::window,written+options_.io_timeout,stage);
        stage="window_tail";stage_start=Clock::now();
        check_input(stage);
        const auto after_ack=Clock::now();
        const auto deadline=after_ack+options_.io_timeout;
        stage="payload_write"; stage_start=after_ack;
        std::int64_t max_chunk_us=0; std::size_t max_chunk_index=0;
        for(;pos<frame.payload.size();) {
            auto budget=remaining(deadline);
            if(budget.count()==0)throw std::runtime_error("frame payload write deadline exceeded");
            const auto n=plan.empty()?std::min(options_.write_chunk,frame.payload.size()-pos):std::size_t(plan[stats.write_calls-1]);
            const auto chunk_start=options_.trace?Clock::now():Clock::time_point{};
            transport_.write_all(frame.payload.data()+pos,n,budget);
            if(options_.trace) {
                const auto chunk_us=trace_us(Clock::now()-chunk_start);
                const auto index=stats.write_calls-1;
                if(chunk_us>max_chunk_us) {max_chunk_us=chunk_us;max_chunk_index=index;}
                if(options_.trace_chunks) trace_tx("payload_chunk",n,chunk_us,pos,index);
            }
            pos+=n;++stats.write_calls;
        }
        stats.window_ack_ms=millis(after_ack-start);
        stats.payload_write_ms=millis(Clock::now()-after_ack);
        stats.bytes=frame.wire_bytes();
        if(options_.trace) {
            auto e=trace_event("payload","write","ok");
            e.v={std::int64_t(frame.payload.size()),trace_us(Clock::now()-after_ack),std::int64_t(stats.write_calls-1),
                 max_chunk_us,std::int64_t(max_chunk_index),0};
            options_.trace->record(e);
        }
    } catch(...) {
        connected_=false;
        trace_failure(stage,std::string_view(stage)=="payload_write"?pos:0,trace_us(Clock::now()-stage_start));
        throw;
    }
    return stats;
}
}
