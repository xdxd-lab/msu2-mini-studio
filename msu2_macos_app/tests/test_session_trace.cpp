// Offline Session trace contract tests. No serial device, display, or pixels read.
#include "msu2/session.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <deque>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using Bytes=std::vector<std::uint8_t>;
void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Collector final:msu2::TraceSink {
    std::array<msu2::TraceEvent,256> events{};
    std::size_t count=0; bool overflow=false;
    void record(const msu2::TraceEvent& e) noexcept override {
        if(count==events.size()){overflow=true;return;}events[count++]=e;
    }
};
enum class Scenario { success, timeout, payload_failure, banner_timeout, echo_timeout };
enum class Reply { none, hold, previous, current, noise };
struct Fake final:msu2::Transport {
    Scenario scenario;
    std::deque<std::uint8_t> incoming{0,'M','S','N','0','7'};
    std::vector<Bytes> writes;
    unsigned discards=0;
    std::size_t read_limit=512;
    std::vector<std::size_t> read_sizes;
    // Only used for a window with automatic replies disabled. Empty steps
    // simulate a poll returning no data without consuming the whole deadline.
    std::deque<Bytes> window_reads, custom_reads;
    Reply reply=Reply::none;
    bool split=false;
    Bytes echo_reply{0,'M','S','N','C','N'},orientation_reply;
    bool custom_window=false; // window_reads was preset; do not generate a reply
    msu2::Milliseconds window_read_delay{0};
    Bytes held;
    std::vector<Bytes> delivered;
    std::chrono::steady_clock::time_point window_at;
    std::vector<std::int64_t> read_us;
    unsigned generated=0;
    void script_window(const std::uint8_t* window){
        check(discards==0&&incoming.empty(),"window must follow an empty precheck, never a purge");
        if(reply==Reply::none)return;
        if(reply==Reply::noise){window_reads={{2},{0x7e}};return;}
        if(reply==Reply::hold||reply==Reply::current){
            held.assign(window+12,window+18);
            ++generated;
        }
        if(reply==Reply::hold)return;
        check(held.size()==6,"missing synthetic response");
        if(split)window_reads={{held.front()},{},Bytes(held.begin()+1,held.end())};
        else window_reads={{},held};
    }
    explicit Fake(Scenario s):scenario(s){if(s==Scenario::banner_timeout)incoming.clear();}
    std::size_t read(std::uint8_t* dst,std::size_t cap,msu2::Milliseconds timeout) override {
        if(!window_reads.empty()){
            check(writes.size()==2&&incoming.empty(),"script must run after window and before payload");
            const auto& step=window_reads.front();
            std::this_thread::sleep_for(window_read_delay);
            check(step.size()<=cap,"scripted read too large");
            const auto n=step.size();
            std::copy(step.begin(),step.end(),dst);
            delivered.push_back(step);
            read_us.push_back(msu2::trace_us(std::chrono::steady_clock::now()-window_at));
            window_reads.pop_front();
            return n;
        }
        if(incoming.empty()){std::this_thread::sleep_for(timeout);return 0;}
        auto n=std::min({cap,incoming.size(),read_limit});read_sizes.push_back(n);for(std::size_t i=0;i<n;++i){dst[i]=incoming.front();incoming.pop_front();}return n;
    }
    void discard_input() override {++discards;incoming.clear();}
    void write_all(const std::uint8_t* p,std::size_t n,msu2::Milliseconds) override {
        writes.emplace_back(p,p+n);
        if(n==6&&std::equal(p,p+n,msu2::handshake_command.begin())) {
            if(scenario!=Scenario::echo_timeout)incoming.insert(incoming.end(),echo_reply.begin(),echo_reply.end());
        } else if(n==6&&p[0]==2&&p[1]==3&&p[2]==10) {
            incoming.insert(incoming.end(),orientation_reply.begin(),orientation_reply.end());
        } else if(n==18) {
            if(custom_window){window_reads.swap(custom_reads);return;}
            if(scenario==Scenario::timeout)script_window(p);
            window_at=std::chrono::steady_clock::now();
            if(scenario!=Scenario::timeout)incoming.insert(incoming.end(),{2,3,7,0,0,0});
        } else if(scenario==Scenario::payload_failure)throw std::runtime_error("synthetic write failure");
    }
};
constexpr std::array<std::uint8_t,6> full_ack{2,3,7,0,0,0};
struct Result { Fake fake; Collector trace; bool failed=false; int version=-1; bool connected=false; explicit Result(Scenario s):fake(s){} };
void run(Result& r,bool enabled,bool chunks,const Bytes& before_window={},int frame=42){
    msu2::SessionOptions o;o.handshake_timeout=msu2::Milliseconds(30);o.io_timeout=msu2::Milliseconds(20);o.write_chunk=6;
    o.trace=enabled?&r.trace:nullptr;o.trace_chunks=chunks;
    msu2::Session session(r.fake,o);
    try{r.version=session.handshake();}catch(const std::runtime_error&){r.failed=true;r.connected=session.connected();return;}
    r.fake.incoming.insert(r.fake.incoming.end(),before_window.begin(),before_window.end());
    session.set_trace_context(frame,3);
    msu2::EncodedFrame f;f.window={2,0,0,0,0,0,2,1,0,160,0,80,2,3,7,0,0,0};
    // Distinct artificial bytes, never real pixels. They must not be traced.
    f.payload={0xa1,0xb2,0xc3,0xd4,0xe5,0xf6,0x12,0x34,0x56,0x78,0x9a,0xbc};
    try{session.send(f);}catch(const std::runtime_error&){r.failed=true;}
    r.connected=session.connected();
}
const msu2::TraceEvent& find(const Collector& c,const char* kind,const char* stage,const char* result){
    for(std::size_t i=0;i<c.count;++i){const auto& e=c.events[i];if(std::strcmp(e.kind,kind)==0&&std::strcmp(e.stage,stage)==0&&std::strcmp(e.result,result)==0)return e;}
    throw std::runtime_error(std::string("missing event ")+kind+"/"+stage+"/"+result);
}
void common(const Collector& c){
    check(!c.overflow,"collector overflow");std::int64_t previous=0;
    for(std::size_t i=0;i<c.count;++i){const auto& e=c.events[i];
        check(e.t_ns>0&&e.t_ns>=previous,"timestamps must be positive and ordered");previous=e.t_ns;
        check(e.rx_len<=6,"response length must be bounded");
        if(std::strcmp(e.kind,"rxclass")!=0&&std::strcmp(e.kind,"rxread")!=0)
            for(std::size_t k=e.rx_len;k<e.rx.size();++k)check(e.rx[k]==0,"unidentified RX bytes must not be retained");
        check(std::strstr(e.detail.data(),"a1b2c3d4e5f6")==nullptr,"payload leaked in detail");
    }
    const auto& banner=find(c,"rx","handshake_banner","ok");
    const std::array<std::uint8_t,6> expected{0,'M','S','N','0','7'};
    check(banner.rx_len==6&&banner.rx==expected&&banner.v[1]==6&&banner.v[4]==7&&banner.v[5]==0,"banner recognition and offset");
    const auto& echo=find(c,"rx","handshake_echo","ok");
    check(echo.rx_len==6&&echo.rx==msu2::handshake_command&&echo.v[1]==6&&echo.v[4]==0&&echo.v[5]==0,"echo recognition and offset");
    const auto& io=find(c,"io","window_precheck","ok");check(io.frame==42&&io.patch==3&&io.v[0]>=0,"precheck context/timing");
    const auto& tx=find(c,"tx","window_write","ok");check(&io<&tx&&tx.frame==42&&tx.patch==3&&tx.v[0]==18&&tx.v[1]>=0&&tx.rx_len==0,"window context/timing");
}
void scenario(Scenario s,bool chunks){
    Result plain(s),traced(s);run(plain,false,false);run(traced,true,chunks);
    if(s==Scenario::banner_timeout||s==Scenario::echo_timeout){
        check(plain.failed&&traced.failed&&!plain.connected&&!traced.connected,"handshake failure outcome");
        check(plain.fake.writes==traced.fake.writes&&plain.fake.discards==traced.fake.discards,"handshake trace must preserve IO");
        const char* stage=s==Scenario::banner_timeout?"handshake_banner":"handshake_echo";
        const auto& event=find(traced.trace,"rx",stage,"timeout");
        check(event.rx_len==0&&event.t_ns>0&&event.v[0]>=0,"handshake timeout event");
        find(traced.trace,"fail",stage,"exception");return;
    }
    check(plain.version==7&&traced.version==7,"handshake version");
    check(plain.fake.writes==traced.fake.writes&&plain.fake.discards==traced.fake.discards,"trace must preserve TX and discard calls");
    check(plain.failed==traced.failed&&plain.connected==traced.connected,"trace must preserve outcome");
    check(plain.fake.discards==0,"display traffic never purges input silently");common(traced.trace);
    if(s==Scenario::timeout){
        const auto& ack=find(traced.trace,"rx","window_ack","timeout");
        check(ack.frame==42&&ack.patch==3&&ack.rx_len==0&&ack.v[4]==-1&&ack.v[0]>=0,"timeout must expose no raw response");
        find(traced.trace,"fail","window_ack","exception");check(traced.failed&&!traced.connected,"timeout disconnects session");
    } else {
        const auto& ack=find(traced.trace,"rx","window_ack","ok");
        check(ack.frame==42&&ack.patch==3&&ack.rx_len==6&&ack.rx==full_ack&&ack.v[1]==6&&ack.v[4]==0&&ack.v[5]==0,"complete ACK from byte zero");
        if(s==Scenario::payload_failure){const auto& e=find(traced.trace,"fail","payload_write","exception");check(e.frame==42&&e.patch==3&&e.v[0]==0&&e.v[1]>=0&&std::string(e.detail.data())=="synthetic write failure","payload failure stage/context");check(traced.failed&&!traced.connected,"write failure disconnects session");}
        else {const auto& e=find(traced.trace,"payload","write","ok");check(e.frame==42&&e.patch==3&&e.v[0]==12&&e.v[1]>=0&&e.v[2]==2&&e.rx_len==0,"payload aggregate fields");if(chunks){const auto& chunk=find(traced.trace,"tx","payload_chunk","ok");check(chunk.v[0]==6&&chunk.v[2]==0&&chunk.v[3]==0&&chunk.rx_len==0,"chunk metadata only");}check(!traced.failed&&traced.connected,"successful send remains connected");}
    }
}
// Characterize the exact six-byte matcher. An old ACK that arrives after the
// new window is indistinguishable from the current one (documented limit). Only the fixture knows which
// window produced a reply. A successful write is not proof of device receipt.
void late_ack_controls(){
    auto trial=[](const char* name,Reply source,bool split,bool before_window,bool match){
        auto exercise=[&](Result& b,bool trace){
            Result a(Scenario::timeout);
            const bool from_a=source==Reply::previous;
            if(from_a)a.fake.reply=Reply::hold;
            run(a,trace,false,{},41);
            check(a.failed&&!a.connected&&a.fake.writes.size()==2,"previous window must fail before payload");
            check(a.fake.generated==unsigned(from_a)&&!a.trace.overflow,"wrong A reply count");
            if(trace)check(find(a.trace,"rx","window_ack","timeout").frame==41,"previous window identity");
            b.fake.reply=before_window?Reply::none:source;
            b.fake.split=split;
            if(from_a&&!before_window)b.fake.held=a.fake.held;
            run(b,trace,true,before_window?a.fake.held:Bytes{});
            check(b.fake.generated==unsigned(source==Reply::current),"unexpected new ACK generated");
            check(b.fake.discards==0,"old input must never be purged silently");
            check(b.fake.window_reads.empty(),"payload or timeout before final scripted read");
            check(before_window?b.fake.writes.size()==1:b.fake.writes.size()>=2&&b.fake.writes[1]==a.fake.writes[1],"wrong B window");
            if(!b.fake.read_us.empty())check(b.fake.read_us.back()<20000,"script delivery exceeded fixture budget");
            std::cout<<name<<" trace="<<trace<<" window=B:1 generated="<<b.fake.generated<<" steps(bytes@us)=";
            for(std::size_t i=0;i<b.fake.delivered.size();++i){
                const char* from=b.fake.delivered[i].empty()?"poll":source==Reply::previous?"A":source==Reply::current?"B":"noise";
                std::cout<<from<<':'<<b.fake.delivered[i].size()<<'@'<<b.fake.read_us[i]<<' ';
            }
            std::cout<<'\n';
        };
        Result plain(Scenario::timeout),b(Scenario::timeout);
        exercise(plain,false);
        exercise(b,true);
        check(plain.trace.count==0&&plain.fake.writes==b.fake.writes&&plain.fake.delivered==b.fake.delivered&&
              plain.failed==b.failed&&plain.connected==b.connected,"tracing changed B IO or outcome");
        const std::int64_t total=match?6:(source==Reply::noise?2:0); // stops at the first wrong byte
        const std::int64_t nonempty=match?(split?2:1):total;
        if(match){
            const Bytes ack{2,3,7,0,0,0};
            const std::vector<Bytes> expected=split?std::vector<Bytes>{{2},{},{3,7,0,0,0}}:std::vector<Bytes>{{},ack};
            check(b.fake.delivered==expected,"wrong reply or empty read ordering");
        }
        if(before_window){
            // Zero window bytes: only the handshake was written on this connection.
            check(b.failed&&!b.connected&&b.fake.writes.size()==1,"queued old ACK must stop before the window");
            const auto& g=find(b.trace,"guard","window_precheck","unexpected");
            check(g.frame==42&&g.patch==3&&g.v[0]==6&&g.v[1]==0&&g.rx_len==6&&g.rx==full_ack,"queued old ACK evidence");
            find(b.trace,"fail","window_precheck","exception");
            return;
        }
        common(b.trace);
        const auto& tx=find(b.trace,"tx","window_write","ok");
        const auto& rx=find(b.trace,"rx","window_ack",match?"ok":source==Reply::noise?"unexpected":"timeout");
        const auto& end=match?find(b.trace,"payload","write","ok"):find(b.trace,"fail","window_ack","exception");
        check(&tx < &rx && &rx < &end && rx.frame==42&&rx.patch==3&&end.frame==42&&end.patch==3,"B trace order/context");
        check(rx.v[1]==total&&rx.v[2]==nonempty&&rx.v[4]==(match?0:-1)&&rx.rx_len==(match?6:0),"B ACK accounting");
        check(b.failed!=match&&b.connected==match,"B session state");
        const auto& writes=b.fake.writes;
        check(writes.size()==(match?4u:2u),"unexpected B window or payload count");
        if(match){
            check(writes[2]==Bytes{0xa1,0xb2,0xc3,0xd4,0xe5,0xf6}&&
                  writes[3]==Bytes{0x12,0x34,0x56,0x78,0x9a,0xbc},"wrong B payload");
        }
        std::cout<<"B reply="<<name<<" generated="<<b.fake.generated<<" RX="<<rx.v[1]<<" reads="<<rx.v[2]<<" result="<<rx.result
                 <<" payload_chunks="<<writes.size()-2<<'\n';
    };
    // source, split across reads, queued before the window, expected match
    trial("old-only",Reply::previous,false,false,true);
    trial("none",Reply::none,false,false,false);
    trial("current-only",Reply::current,false,false,true);
    trial("old-split",Reply::previous,true,false,true);
    trial("current-split",Reply::current,true,false,true);
    trial("noncontiguous",Reply::noise,false,false,false);
    trial("old-before-window",Reply::previous,false,true,false);
}
void split_responses(){
    Result plain(Scenario::success),traced(Scenario::success);
    plain.fake.read_limit=2;traced.fake.read_limit=2;
    run(plain,false,false);run(traced,true,false);
    check(!plain.failed&&!traced.failed&&plain.connected&&traced.connected&&plain.version==7&&traced.version==7,"split responses accepted");
    check(plain.fake.writes==traced.fake.writes&&plain.fake.discards==traced.fake.discards&&plain.fake.read_sizes==traced.fake.read_sizes,"trace must preserve split response IO");
    check(plain.trace.count==0,"disabled trace records no events");
    const auto& banner=find(traced.trace,"rx","handshake_banner","ok");
    const std::array<std::uint8_t,6> expected{0,'M','S','N','0','7'};
    check(banner.rx==expected&&banner.rx_len==6&&banner.v[1]==6&&banner.v[2]==3&&banner.v[4]==7&&banner.v[5]==0,"split banner accounting");
    const auto& echo=find(traced.trace,"rx","handshake_echo","ok");
    check(echo.rx==msu2::handshake_command&&echo.rx_len==6&&echo.v[1]==6&&echo.v[2]==3&&echo.v[4]==0&&echo.v[5]==0,"split echo accounting");
    const auto& ack=find(traced.trace,"rx","window_ack","ok");
    check(ack.rx_len==6&&ack.rx==full_ack&&ack.v[1]==6&&ack.v[2]==3&&ack.v[4]==0&&ack.v[5]==0,"split ACK accounting");
    check(find(traced.trace,"rxclass","handshake_banner","ok").v==std::array<std::int64_t,6>{6,1,0,0,3,0},"split banner classification");
    check(find(traced.trace,"rxclass","handshake_echo","ok").v==std::array<std::int64_t,6>{6,0,1,0,3,0},"split echo classification");
    check(find(traced.trace,"rxclass","window_ack","ok").v==std::array<std::int64_t,6>{6,0,0,1,3,0},"split ACK classification");
    for(std::size_t i=0;i<traced.trace.count;++i){const auto& e=traced.trace.events[i];
        check(e.rx_len<=e.rx.size(),"bounded identified response");
        if(std::strcmp(e.kind,"rxclass")!=0&&std::strcmp(e.kind,"rxread")!=0)
            for(std::size_t j=e.rx_len;j<e.rx.size();++j)check(e.rx[j]==0,"noise must not be retained");
        check(std::strstr(e.detail.data(),"a1b2c3d4e5f6")==nullptr,"payload leaked in detail");
    }
}
void classification_limits(){
    Result plain(Scenario::success),traced(Scenario::success);
    // Orientation still searches for 02 03, so it alone may skip noise. The
    // invalid banner, valid echo and banner are noise; each byte is one read.
    Bytes input={0,'M','S','N','x','7',0,'M','S','N','C','N'};
    input.insert(input.end(),44,0xa5);
    input.insert(input.end(),{0,'M','S','N','0','7',2,3,10,1,0,0});
    for(auto* r:{&plain,&traced}){
        r->fake.orientation_reply=input;r->fake.read_limit=1;
        msu2::SessionOptions o;o.handshake_timeout=msu2::Milliseconds(500);o.io_timeout=msu2::Milliseconds(500);
        o.trace=r==&traced?&r->trace:nullptr;
        msu2::Session session(r->fake,o);
        check(session.handshake()==7,"orientation handshake");
        session.set_orientation(1);check(session.connected()&&r->fake.incoming.empty(),"the whole orientation reply is consumed");
    }
    check(plain.fake.writes==traced.fake.writes&&plain.fake.discards==traced.fake.discards&&plain.fake.read_sizes==traced.fake.read_sizes,"classification preserves IO");
    check(plain.trace.count==0&&!traced.trace.overflow,"disabled trace and collector capacity");
    const auto& cls=find(traced.trace,"rxclass","orientation_ack","ok");
    check(cls.v==std::array<std::int64_t,6>{64,1,1,1,32,32},"classification and read cap counts");
    std::size_t reads=0;std::int64_t previous=-1;
    for(std::size_t i=0;i<traced.trace.count;++i){const auto& e=traced.trace.events[i];
        if(std::strcmp(e.kind,"rxclass")==0||std::strcmp(e.kind,"rxread")==0){
            check(e.rx_len==0,"classification rows have no raw RX");
            const std::array<std::uint8_t,6> empty{},banner{0,'M','S','N','0','7'},ack{2,3,0,0,0,0};
            check(e.rx==empty||e.rx==banner||e.rx==msu2::handshake_command||e.rx==ack,"classification rows do not retain noise");
            check(e.detail[0]=='\0',"classification rows have no raw detail");
        }
        if(std::strcmp(e.kind,"rxread")==0&&std::strcmp(e.stage,"orientation_ack")==0){
            check(e.v[0]==static_cast<std::int64_t>(reads)&&e.v[1]>=previous&&e.v[2]==1,"read index, elapsed time and length");
            previous=e.v[1];++reads;
        }
    }
    check(reads==32,"per-read rows capped at 32");
}
void single_read_classification(){
    Result r(Scenario::success);run(r,true,false);
    check(!r.failed,"single-read success");
    for(const char* stage:{"handshake_banner","handshake_echo","window_ack"}){
        find(r.trace,"rxclass",stage,"ok");
        for(std::size_t i=0;i<r.trace.count;++i)
            check(std::strcmp(r.trace.events[i].kind,"rxread")!=0||std::strcmp(r.trace.events[i].stage,stage)!=0,"single-read success omits rxread");
    }
}
constexpr std::array<std::uint8_t,6> unknown{8,1,0,0,0,0x1b}; // third batch A1, window 208
Bytes join(std::initializer_list<Bytes> parts){Bytes out;for(const auto& p:parts)out.insert(out.end(),p.begin(),p.end());return out;}
void window_rejections(){
    const Bytes ack(full_ack.begin(),full_ack.end()),bad(unknown.begin(),unknown.end()),banner{0,'M','S','N','0','1'};
    struct Case {const char* name;std::deque<Bytes> reads;const char* stage;const char* result;Bytes sample;std::int64_t length;std::size_t unread;int delay=0;};
    const std::vector<Case> cases={
        {"A1 window 208",{bad,bad,ack},"window_ack","unexpected",bad,6,2},
        {"A1 in one read",{join({bad,bad,ack})},"window_ack","unexpected",bad,18,0},
        {"banner first",{banner,ack},"window_ack","unexpected",banner,6,1},
        {"wrong tail",{{2,3,0x91,0x92,0x93,0x94}},"window_ack","unexpected",{0x91,0x92,0x93,0x94},4,0},
        {"wrong tail after split",{{2,3},{9,0,0,0}},"window_ack","unexpected",{9,0,0,0},4,0},
        {"extra in same read",{join({ack,{0x99}})},"window_ack","unexpected",{0x99},1,0},
        {"extra in next read",{ack,{0x99}},"window_tail","unexpected",{0x99},1,0},
        {"second ACK in next read",{ack,ack},"window_tail","unexpected",ack,6,0},
        {"late complete ACK",{ack},"window_ack","late",ack,6,0,40},
        {"two bytes only",{{2,3}},"window_ack","timeout",{},0,0},
        {"five bytes only",{{2,3,7,0,0}},"window_ack","timeout",{},0,0},
    };
    for(const auto& c:cases)for(bool trace:{false,true}){
        Result r(Scenario::timeout);r.fake.custom_window=true;r.fake.custom_reads=c.reads;r.fake.window_read_delay=msu2::Milliseconds(c.delay);
        run(r,trace,true);const std::string name=c.name;
        check(r.failed&&!r.connected,(name+": must invalidate the session").c_str());
        check(r.fake.writes.size()==2&&r.fake.writes[1].size()==18,(name+": zero payload bytes after the window").c_str());
        check(r.fake.discards==0&&r.fake.window_reads.size()==c.unread,(name+": must stop at the first anomaly without reading on").c_str());
        if(!trace){check(r.trace.count==0,"disabled trace records nothing");continue;}
        find(r.trace,"fail",c.stage,"exception");
        if(!std::strcmp(c.result,"timeout")){
            check(find(r.trace,"rx",c.stage,"timeout").v[1]==std::int64_t(c.reads[0].size()),"incomplete reply length");continue;
        }
        const auto& g=find(r.trace,"guard",c.stage,c.result);
        check(g.frame==42&&g.patch==3&&g.v[0]==c.length&&g.v[1]==(c.length>6),(name+": evidence length").c_str());
        check(g.rx_len==c.sample.size()&&std::equal(c.sample.begin(),c.sample.end(),g.rx.begin()),(name+": evidence sample").c_str());
    }
}
void handshake_contract(){
    const Bytes banner{0,'M','S','N','0','7'},echo{0,'M','S','N','C','N'},ack(full_ack.begin(),full_ack.end());
    struct Case {const char* name;Bytes before;Bytes reply;std::size_t limit;const char* stage;const char* result;std::size_t writes;};
    Bytes many;for(int i=0;i<100;++i)many.insert(many.end(),banner.begin(),banner.end()); // 600 B, more than one 512 B read
    const std::vector<Case> cases={
        {"queued banners over one read",many,echo,512,nullptr,nullptr,1},
        {"banner while waiting for echo",banner,join({banner,echo}),512,nullptr,nullptr,1},
        {"banner and echo split",banner,join({banner,echo}),4,nullptr,nullptr,1},
        {"junk before banner",join({{0x55},banner}),echo,512,"handshake_banner","unexpected",0},
        {"old ACK before banner",join({ack,banner}),echo,512,"handshake_banner","unexpected",0},
        {"non-digit version",{0,'M','S','N','x','7'},echo,512,"handshake_banner","unexpected",0},
        {"junk after banner",join({banner,{0x42}}),echo,512,"handshake_banner","unexpected",0},
        {"echo queued before MSNCN is sent",join({banner,echo}),{},512,"handshake_banner","unexpected",0},
        {"partial banner",{0,'M','S','N'},echo,512,"handshake_banner","timeout",0},
        {"old ACK instead of echo",banner,ack,512,"handshake_echo","unexpected",1},
        {"wrong echo",banner,{0,'M','S','N','C','X'},512,"handshake_echo","unexpected",1},
        {"only banners, no echo",banner,banner,512,"handshake_echo","timeout",1},
        {"extra after echo in same read",banner,join({echo,{0x42}}),512,"handshake_echo","unexpected",1},
        {"extra after echo in next read",banner,join({echo,ack}),6,"handshake_tail","unexpected",1},
    };
    for(const auto& c:cases){
        Result r(Scenario::success);r.fake.incoming.assign(c.before.begin(),c.before.end());r.fake.echo_reply=c.reply;r.fake.read_limit=c.limit;
        msu2::SessionOptions o;o.handshake_timeout=msu2::Milliseconds(30);o.io_timeout=msu2::Milliseconds(30);o.trace=&r.trace;
        if(!c.stage)o.handshake_timeout=o.io_timeout=msu2::Milliseconds(1000);
        msu2::Session s(r.fake,o);bool failed=false;
        try{check(s.handshake()==7,"version");}catch(const std::runtime_error&){failed=true;}
        const std::string name=c.name;
        check(failed==(c.stage!=nullptr)&&s.connected()!=failed,(name+": handshake outcome").c_str());
        check(r.fake.writes.size()==c.writes&&r.fake.discards==0,(name+": MSNCN is sent at most once and input is never purged").c_str());
        if(c.stage){find(r.trace,std::strcmp(c.result,"timeout")?"guard":"rx",c.stage,c.result);find(r.trace,"fail",c.stage,"exception");}
    }
}
// A prefix-accepted orientation reply may still be arriving. Its own tail is
// not an anomaly for the next window; anything beyond it still is.
void orientation_then_window(){
    for(std::size_t limit:{1u,2u,5u,512u})for(bool extra:{false,true}){
        Result r(Scenario::success);r.fake.read_limit=limit;
        r.fake.orientation_reply={2,3,10,1,0,0};if(extra)r.fake.orientation_reply.push_back(0x77);
        msu2::SessionOptions o;o.handshake_timeout=msu2::Milliseconds(500);o.io_timeout=msu2::Milliseconds(500);
        msu2::Session s(r.fake,o);s.handshake();s.set_orientation(1);
        check(s.connected(),"orientation acceptance is unchanged");
        msu2::EncodedFrame f;f.window={2,0,0,0,0,0,2,1,0,160,0,80,2,3,7,0,0,0};f.payload=Bytes(6,4);
        bool failed=false;try{s.send(f);}catch(const msu2::UnexpectedReply&){failed=true;}
        // An extra byte read together with the reply was consumed by the wait itself.
        check(failed==(extra&&limit!=512),"only bytes beyond the orientation reply stop the next window");
    }
    Result r(Scenario::success);r.fake.orientation_reply={2,3};
    msu2::SessionOptions o;o.handshake_timeout=msu2::Milliseconds(500);o.io_timeout=msu2::Milliseconds(500);o.trace=&r.trace;
    msu2::Session s(r.fake,o);s.handshake();s.set_orientation(1);
    check(s.connected(),"a two-byte orientation reply is still accepted");
    const auto& e=find(r.trace,"io","orientation_tail","short");check(e.v[1]==0&&e.v[2]==4,"short orientation tail is recorded");
}
}
int main(){try{scenario(Scenario::banner_timeout,false);scenario(Scenario::echo_timeout,false);scenario(Scenario::success,false);scenario(Scenario::success,true);scenario(Scenario::timeout,true);scenario(Scenario::payload_failure,true);late_ack_controls();split_responses();classification_limits();single_read_classification();window_rejections();handshake_contract();orientation_then_window();std::cout<<"Session trace offline tests passed\n";return 0;}catch(const std::exception& e){std::cerr<<"Session trace test failed: "<<e.what()<<'\n';return 1;}}
