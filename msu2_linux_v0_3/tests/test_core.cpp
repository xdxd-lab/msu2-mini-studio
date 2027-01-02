// Independent checks of documented MSU2 wire semantics; no legacy executable oracle.
#include "msu2/image.hpp"
#include "msu2/latest.hpp"
#include "msu2/protocol.hpp"
#include "msu2/session.hpp"
#include "msu2/transport.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <climits>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifndef _WIN32
#include <cstdlib>
#include <fcntl.h>
#include <poll.h>
#include <sys/uio.h>
#include <termios.h>
#include <unistd.h>
// Replaces write() in this test program only. A pseudo terminal takes a small
// write whole or not at all, so short counts must be forced to test the loop in
// SerialTransport::write_all.
namespace { std::atomic<unsigned> short_writes_from{0}, short_writes_done{0}; }
extern "C" ssize_t write(int fd,const void* data,size_t size) {
    if (short_writes_from && size>1 && ::isatty(fd)) { // 1, 8, 15 ... bytes, never the whole request
        size=1+(short_writes_from++*7)%(size-1); ++short_writes_done;
    }
    iovec part{const_cast<void*>(data),size}; return ::writev(fd,&part,1);
}
#endif

namespace {
using Bytes = std::vector<std::uint8_t>;
using Clock = std::chrono::steady_clock;
int checks = 0;
void check(bool yes, const std::string& message) {
    ++checks;
    if (!yes) throw std::runtime_error(message);
}
template<class F> void rejects(F&& f, const std::string& message) {
    bool threw=false;
    try { f(); } catch (const std::exception&) { threw=true; }
    check(threw,message);
}
template<class Exception, class F> void rejects_as(F&& f, const std::string& message) {
    bool right=false;
    try { f(); } catch (const Exception&) { right=true; }
    check(right,message);
}
std::uint16_t be16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((unsigned(p[0]) << 8) | p[1]);
}
struct Decoded {
    Bytes pixels;
    std::vector<std::size_t> page_sizes;
    std::size_t preset_count=0;
    std::size_t stage_count=0;
};
// A device-like decoder, written from the command spec rather than encoder logic.
// 02/04 fills all 64 four-byte registers; 04/index replaces one register;
// 02/03/08 emits the indicated prefix, in wire (big-endian RGB565) byte order.
Decoded decode(const msu2::EncodedFrame& frame, msu2::Rect expected) {
    const auto& w=frame.window;
    check(w[0]==2 && w[1]==0,"XY command opcode");
    check(be16(w.data()+2)==expected.x && be16(w.data()+4)==expected.y,"XY byte order");
    check(w[6]==2 && w[7]==1,"size command opcode");
    check(be16(w.data()+8)==expected.width && be16(w.data()+10)==expected.height,"size byte order");
    check(std::equal(w.begin()+12,w.end(),msu2::Command{2,3,7,0,0,0}.begin()),"start command golden");
    check(frame.payload.size()%6==0,"payload command alignment");
    Decoded out;
    std::array<std::uint8_t,256> ram{};
    std::array<bool,64> set{};
    std::size_t page_commands=0;
    for (std::size_t pos=0;pos<frame.payload.size();pos+=6) {
        const auto* c=frame.payload.data()+pos;
        ++page_commands;
        if (c[0]==4) {
            check(c[1]<64,"stage register bounds");
            std::copy(c+2,c+6,ram.begin()+c[1]*4);
            set[c[1]]=true; ++out.stage_count;
        } else if (c[0]==2 && c[1]==4) {
            for (std::size_t i=0;i<64;++i) std::copy(c+2,c+6,ram.begin()+i*4);
            set.fill(true); ++out.preset_count;
        } else if (c[0]==2 && c[1]==3 && c[2]==8) {
            const auto length=be16(c+3);
            check(length>0 && length<=256 && length%2==0 && c[5]==0,"commit length and reserved byte");
            check(std::all_of(set.begin(),set.end(),[](bool b){return b;}),"page RAM explicitly initialized");
            if (length<256) {
                check(page_commands==65,"tail is exactly 64 stage commands plus commit");
                check(std::all_of(ram.begin()+length,ram.end(),[](std::uint8_t b){return b==255;}),"tail padding is FF");
            }
            out.pixels.insert(out.pixels.end(),ram.begin(),ram.begin()+length);
            out.page_sizes.push_back(page_commands*6);
            set.fill(false); page_commands=0;
        } else {
            throw std::runtime_error("unexpected command (including forbidden 09 tail command)");
        }
    }
    check(page_commands==0,"payload ends at a page commit");
    check(out.pixels.size()==std::size_t(expected.width)*std::size_t(expected.height)*2,"decoded rectangle size");
    return out;
}
Bytes random_bytes(std::size_t count, unsigned seed=0x4D535532u) {
    std::mt19937 rng(seed); Bytes out(count);
    for (auto& b:out) b=static_cast<std::uint8_t>(rng());
    return out;
}
void protocol_tests() {
    msu2::EncodedFrame f;
    const Bytes random=random_bytes(25600);
    msu2::encode_frame(random,{},msu2::Encoding::raw,f);
    check(f.raw_bytes==25600 && f.pages==100 && f.wire_bytes()==39018,"raw full-screen golden 39018B");
    auto d=decode(f,{});
    check(d.pixels==random,"raw random pixels reconstruct exactly");
    check(d.preset_count==0 && d.stage_count==6400,"raw stages every register");
    check(std::all_of(d.page_sizes.begin(),d.page_sizes.end(),[](std::size_t n){return n==390;}),"raw page golden 390B");
    Bytes solid(25600);
    for (std::size_t i=0;i<solid.size();i+=2) { solid[i]=0xF8; solid[i+1]=0; }
    msu2::encode_frame(solid,{},msu2::Encoding::pair,f);
    check(f.wire_bytes()==1218 && f.payload.size()==1200,"solid pair golden 1218B");
    d=decode(f,{});
    check(d.pixels==solid && d.preset_count==100 && d.stage_count==0,"solid pair exact decode");
    check(std::all_of(d.page_sizes.begin(),d.page_sizes.end(),[](std::size_t n){return n==12;}),"solid page 12B");
    msu2::encode_frame(random,{},msu2::Encoding::pair,f);
    d=decode(f,{});
    check(d.pixels==random,"pair random reconstruct exactly, no tie-choice oracle");
    check(std::all_of(d.page_sizes.begin(),d.page_sizes.end(),[](std::size_t n){return n>=12 && n<=390;}),"pair page size bounds");
    Bytes unique(256);
    for (unsigned i=0;i<64;++i) {
        unique[i*4]=0xA5; unique[i*4+1]=std::uint8_t(i); unique[i*4+2]=0x5A; unique[i*4+3]=std::uint8_t(63-i);
    }
    msu2::Rect one_page{7,9,128,1};
    msu2::encode_frame(unique,one_page,msu2::Encoding::pair,f);
    check(f.payload.size()==390 && f.pages==1,"64 unique group worst case 390B/page");
    check(decode(f,one_page).pixels==unique,"all-unique tie reconstruction");
    // Two equally frequent 32-bit groups: either preset is legal.
    Bytes tied(256);
    for (unsigned i=0;i<64;++i) std::fill(tied.begin()+i*4,tied.begin()+i*4+4,(i%2)?0xC7:0x19);
    msu2::encode_frame(tied,one_page,msu2::Encoding::pair,f);
    check(f.payload.size()==204,"32/32 tie wire size");
    check(decode(f,one_page).pixels==tied,"32/32 tie reconstructs");
    for (auto encoding:{msu2::Encoding::raw,msu2::Encoding::pair}) {
        for (int pixels:{1,3,127,128,129,255}) {
            const msu2::Rect rect=(pixels<=160)?msu2::Rect{0,0,pixels,1}:msu2::Rect{0,0,85,3};
            // Exercise any even byte tail, including 2 mod 4 and full-page plus 2B.
            const std::size_t bytes=std::size_t(pixels)*2;
            const auto source=random_bytes(bytes,unsigned(pixels));
            msu2::encode_frame(source,rect,encoding,f);
            check(decode(f,rect).pixels==source,"tail/full boundary exact reconstruction "+std::to_string(pixels));
            check(f.pages==(bytes+255)/256 && f.raw_bytes==bytes,"tail metadata");
        }
    }
    msu2::encode_frame(Bytes{0x12,0x34},{159,79,1,1},msu2::Encoding::pair,f);
    check(f.wire_bytes()==408 && decode(f,{159,79,1,1}).pixels==Bytes({0x12,0x34}),"bottom-right 1pixel tail and endian");
    for (auto rect:{msu2::Rect{-1,0,1,1},msu2::Rect{0,-1,1,1},msu2::Rect{0,0,0,1},
        msu2::Rect{0,0,1,0},msu2::Rect{0,0,-1,1},msu2::Rect{160,0,1,1},
        msu2::Rect{0,80,1,1},msu2::Rect{159,0,2,1},msu2::Rect{0,79,1,2},
        msu2::Rect{INT_MAX,0,INT_MAX,1},msu2::Rect{0,0,INT_MAX,INT_MAX}}) {
        rejects([&]{msu2::validate_rect(rect);},"invalid rectangle rejected");
        rejects([&]{msu2::encode_frame({},rect,msu2::Encoding::raw,f);},"encoder invalid rectangle rejected");
    }
    for (const auto& wrong:{Bytes{},Bytes{0},Bytes{1,2,3},Bytes{1,2,3,4}})
        rejects([&]{msu2::encode_frame(wrong,{0,0,1,1},msu2::Encoding::pair,f);},"wrong pixel-buffer size rejected");
    check(msu2::orientation_command(0)==msu2::Command({2,3,10,0,0,0}),"orientation 0 golden");
    check(msu2::orientation_command(1)==msu2::Command({2,3,10,1,0,0}),"orientation 1 golden");
    rejects([]{msu2::orientation_command(2);},"invalid orientation rejected");
    rejects([]{msu2::orientation_command(std::numeric_limits<unsigned>::max());},"large orientation rejected");
    // Reuse must clear a previous, larger payload rather than append to it.
    msu2::encode_frame(solid,{},msu2::Encoding::raw,f);
    msu2::encode_frame(Bytes{0,0},{0,0,1,1},msu2::Encoding::raw,f);
    check(f.wire_bytes()==408 && f.pages==1,"output object reusable");
}

class FakeTransport final: public msu2::Transport {
public:
    std::deque<Bytes> input;
    Bytes output, parser;
    std::vector<std::size_t> write_lengths;
    std::vector<msu2::Milliseconds> write_budgets;
    bool echo_handshake=true, ack=true, corrupt_echo=false;
    // Window replies are exact by default. Orientation replies keep the noisy,
    // wrong-tail form, because that wait still uses the older prefix rule.
    Bytes noise_before_echo, noise_before_ack, window_reply{2,3,7,0,0,0};
    bool exact_orientation=false;
    int discard_count=0, reads=0, fail_write_call=-1;
    bool read_failure=false, fail_payload=false, discard_failure=false, invalid_read_count=false;
    msu2::Milliseconds payload_delay{0};
    void push(const Bytes& bytes, std::size_t fragment=1) {
        for (std::size_t p=0;p<bytes.size();p+=fragment)
            input.emplace_back(bytes.begin()+p,bytes.begin()+std::min(p+fragment,bytes.size()));
    }
    void greeting(const Bytes& bytes=Bytes{0,'M','S','N','1','6'}) {
        push(bytes);
    }
    std::size_t read(std::uint8_t* dst,std::size_t capacity,msu2::Milliseconds timeout) override {
        ++reads;
        if (read_failure) throw std::runtime_error("fake disconnect");
        if (invalid_read_count) return capacity+1;
        if (input.empty()) { std::this_thread::sleep_for(std::min(timeout,msu2::Milliseconds{1})); return 0; }
        auto& first=input.front(); const auto n=std::min(capacity,first.size());
        std::copy_n(first.begin(),n,dst); first.erase(first.begin(),first.begin()+n);
        if (first.empty()) input.pop_front();
        return n;
    }
    void write_all(const std::uint8_t* src,std::size_t length,msu2::Milliseconds timeout) override {
        if (static_cast<int>(write_lengths.size())==fail_write_call || (fail_payload && length && src[0]==4))
            throw std::runtime_error("fake write failure");
        if (length && src[0]==4 && payload_delay.count()) {
            write_budgets.push_back(timeout);
            if (payload_delay>timeout) throw std::runtime_error("fake payload write timeout");
            std::this_thread::sleep_for(payload_delay);
        }
        write_lengths.push_back(length); output.insert(output.end(),src,src+length);
        parser.insert(parser.end(),src,src+length);
        while (parser.size()>=6) {
            Bytes c(parser.begin(),parser.begin()+6); parser.erase(parser.begin(),parser.begin()+6);
            if (c==Bytes(msu2::handshake_command.begin(),msu2::handshake_command.end())) {
                if (echo_handshake) { push(noise_before_echo); if (corrupt_echo) c[5]='X'; push(c); }
            } else if (c==Bytes{2,3,7,0,0,0}) {
                if (ack) { push(noise_before_ack); push(window_reply); }
            } else if (c[0]==2 && c[1]==3 && c[2]==10) {
                if (ack) { push(Bytes{0x13,2,1,0x99}); push(exact_orientation?c:Bytes{2,3,0xE1,0xA2,0xB3,0xC4}); }
            }
        }
    }
    void discard_input() override {
        ++discard_count;
        if (discard_failure) throw std::runtime_error("fake input purge failure");
        input.clear();
    }
};
msu2::SessionOptions fast_options(msu2::AckMode mode=msu2::AckMode::prefix) {
    msu2::SessionOptions o; o.handshake_timeout=msu2::Milliseconds{20}; o.io_timeout=msu2::Milliseconds{20};
    o.write_chunk=60; o.ack_mode=mode; return o;
}
msu2::EncodedFrame small_frame() {
    msu2::EncodedFrame f; msu2::encode_frame(Bytes{0xF8,0},{0,0,1,1},msu2::Encoding::raw,f); return f;
}
// Appears in failure messages so a CI log shows what the fake actually saw.
std::string budget_text(const std::vector<msu2::Milliseconds>& budgets) {
    std::string text="count="+std::to_string(budgets.size())+" ms=";
    for (const auto budget:budgets) text+=std::to_string(budget.count())+' ';
    return text;
}
void session_tests() {
    const auto f=small_frame();
    // Raw payload has no 02 04 page header, so every chunk starts with 04 and is delayed.
    const std::size_t delayed_chunks=(f.payload.size()+59)/60;
    {
        FakeTransport t; t.greeting(); msu2::Session s(t,fast_options());
        check(s.handshake()==16 && s.connected(),"fragmented greeting and exact echo");
        check(t.output==Bytes({0,'M','S','N','C','N'}),"host handshake command exact");
        const auto start=t.output.size(); const auto discards=t.discard_count;
        const auto prior_calls=t.write_lengths.size();
        const auto stats=s.send(f);
        check(t.discard_count==discards && t.input.empty(),"a frame never purges input silently");
        Bytes expected(f.window.begin(),f.window.end()); expected.insert(expected.end(),f.payload.begin(),f.payload.end());
        check(Bytes(t.output.begin()+start,t.output.end())==expected,"send exactly window+payload; no 09 tail or default orientation");
        check(stats.bytes==f.wire_bytes(),"transfer byte statistics");
        const auto calls=t.write_lengths.size();
        check(stats.write_calls==calls-prior_calls,"transfer write statistics exact");
        for (std::size_t i=1;i<calls;++i) check(t.write_lengths[i]<=60 && t.write_lengths[i]%6==0,"chunk alignment and upper bound");
        check(s.connected(),"successful frame stays connected");
        s.send(f); check(t.output.size()==6+2*f.wire_bytes(),"second frame serialized once");
        s.set_orientation(1);
        check(std::equal(t.output.end()-6,t.output.end(),msu2::Command{2,3,10,1,0,0}.begin()),"orientation writes exact command");
        check(t.input.empty(),"the fragmented orientation reply is fully consumed");
        s.send(f); check(s.connected(),"a window directly after orientation is not stopped by that reply's tail");
        std::atomic<bool> wrong=false;
        std::thread worker([&]{try{s.send(f);}catch(const std::logic_error&){wrong=true;}}); worker.join();
        check(wrong && s.connected(),"session rejects wrong thread without corrupting connection");
    }
    {
        FakeTransport t; msu2::Session s(t,fast_options());
        rejects([&]{s.send(f);},"send before handshake rejected");
        check(t.output.empty(),"unconnected send never writes");
    }
    for (const auto& malformed:{Bytes{0,'M','S','N',16,0},Bytes{0,'M','S','N','1','x'},Bytes{'M','S','N','1','6'}}) {
        FakeTransport t; t.greeting(malformed); msu2::Session s(t,fast_options());
        const auto start=Clock::now(); rejects([&]{s.handshake();},"malformed greeting fails");
        check(!s.connected() && t.output.empty(),"malformed greeting cannot trigger host wake command");
        check(Clock::now()-start<std::chrono::milliseconds(300),"handshake timeout bounded");
    }
    {
        // Junk that older rules skipped. Each byte is its own read.
        FakeTransport t; t.push(Bytes{0xAA,'M',0,'M','S',0,'N','x','y'}); t.greeting(); msu2::Session s(t,fast_options());
        rejects([&]{s.handshake();},"noise before the greeting is rejected");
        check(!s.connected() && t.output.empty(),"noisy greeting cannot trigger host wake command");
    }
    {
        FakeTransport t; t.greeting(); t.noise_before_echo={0x19,0,'M','S','N','X','N'}; msu2::Session s(t,fast_options());
        rejects([&]{s.handshake();},"noise before the MSNCN echo is rejected");
        check(!s.connected() && t.output.size()==6,"handshake command is not repeated after noise");
    }
    {
        FakeTransport t; t.greeting(); t.corrupt_echo=true; msu2::Session s(t,fast_options());
        rejects([&]{s.handshake();},"handshake prefix does not substitute for exact MSNCN echo");
        check(!s.connected(),"bad echo stays disconnected");
    }
    {
        // The ACK mode selects the orientation rule only; windows are exact in both.
        for (const auto mode:{msu2::AckMode::prefix,msu2::AckMode::echo}) {
            FakeTransport t; t.greeting(); t.exact_orientation=mode==msu2::AckMode::echo; msu2::Session s(t,fast_options(mode));
            s.handshake(); s.send(f); s.set_orientation(1); s.send(f); check(s.connected(),"exact six-byte window ACK succeeds in both modes");
            t.window_reply={2,3,0xE1,0xA2,0xB3,0xC4};
            const auto start=t.output.size();
            rejects([&]{s.send(f);},"both modes reject a window reply with only the prefix");
            check(!s.connected() && t.output.size()==start+18,"a wrong tail sends no payload");
        }
        FakeTransport t; t.greeting(); msu2::Session s(t,fast_options(msu2::AckMode::echo)); s.handshake();
        rejects([&]{s.set_orientation(1);},"echo mode still rejects a prefix-only orientation reply");
        check(!s.connected(),"orientation ack failure invalidates connection");
    }
    {
        FakeTransport t; t.greeting(); t.noise_before_ack={0x13,2,1,0x99}; msu2::Session s(t,fast_options()); s.handshake();
        rejects([&]{s.send(f);},"noise before the window ACK is rejected");
        check(!s.connected() && t.output.size()==6+18,"noise before the window ACK sends no payload");
    }
    {
        FakeTransport t; t.greeting(); t.window_reply={2,3,7}; msu2::Session s(t,fast_options()); s.handshake(); s.set_trace_context(5,1);
        std::string message; try { s.send(f); } catch (const msu2::ReplyTimeout& e) { message=e.what(); }
        check(message.find("[stage=window_ack frame=5 patch=1 rx=020307 rx_len=3]")!=std::string::npos,"an incomplete reply keeps its bytes in the error: "+message);
        check(t.output.size()==6+18,"an incomplete reply sends no payload");
    }
    for (int failure=0;failure<4;++failure) {
        FakeTransport t; t.greeting(); msu2::Session s(t,fast_options()); s.handshake();
        if (failure==0) t.ack=false;
        if (failure==1) t.fail_write_call=static_cast<int>(t.write_lengths.size());
        if (failure==2) t.fail_payload=true;
        if (failure==3) t.read_failure=true;
        const auto start=Clock::now(); rejects([&]{s.send(f);},"send IO/ack failure rejected");
        check(!s.connected(),"all send transport and ack failures invalidate connection");
        check(Clock::now()-start<std::chrono::milliseconds(300),"send failure bounded");
        const auto size=t.output.size(); rejects([&]{s.send(f);},"failed session cannot silently retry");
        check(t.output.size()==size,"invalidated session writes no further data");
    }
    {
        FakeTransport t; t.greeting(); msu2::Session s(t,fast_options()); s.handshake();
        t.push(Bytes{2,3,7,0,0,0}); rejects([&]{s.send(f);},"stale matching ack stops the session before a new window");
        check(!s.connected() && t.output.size()==6 && t.discard_count==0,"stale input sends zero window bytes and is not purged");
    }
    {
        FakeTransport t; t.greeting(); msu2::Session s(t,fast_options()); s.handshake(); t.discard_failure=true;
        rejects([&]{s.set_orientation(1);},"orientation still purges input and reports a purge failure");
        check(!s.connected() && t.output.size()==6,"failed purge invalidates the session before any command");
    }
    {
        FakeTransport t; t.greeting(); msu2::Session s(t,fast_options()); s.handshake(); t.payload_delay=msu2::Milliseconds{6};
        // Seven delayed chunks need at least 42 ms of a 20 ms budget, so this fails on any
        // scheduler. A stalled runner may stop after fewer chunks, so no minimum count holds.
        const auto start=Clock::now(); rejects([&]{s.send(f);},"payload uses one bounded deadline, not a fresh deadline per chunk");
        check(!s.connected() && Clock::now()-start<std::chrono::milliseconds(100),"global payload deadline invalidates promptly");
        check(t.write_budgets.size()<delayed_chunks,"global payload deadline stops before the last chunk: "+budget_text(t.write_budgets));
    }
    {
        // Compares budget values, not elapsed time: each chunk sleeps at least 2 ms, so a
        // single deadline must lower every later budget however late the thread wakes.
        // A deadline renewed per chunk repeats the same value. 5 s only has to outlast a stall.
        auto o=fast_options(); o.handshake_timeout=msu2::Milliseconds{5000}; o.io_timeout=msu2::Milliseconds{5000};
        FakeTransport t; t.greeting(); msu2::Session s(t,o); s.handshake(); t.payload_delay=msu2::Milliseconds{2};
        s.send(f);
        const auto& b=t.write_budgets;
        check(b.size()==delayed_chunks && std::adjacent_find(b.begin(),b.end(),[](auto x,auto y){return x<=y;})==b.end(),
              "payload timeout budgets decrease: "+budget_text(b));
    }
    {
        FakeTransport t; t.invalid_read_count=true; msu2::Session s(t,fast_options());
        rejects([&]{s.handshake();},"transport capacity violation rejected during handshake");
        check(!s.connected(),"invalid read count cannot establish a session");
    }
    for (std::size_t chunk:{std::size_t(0),std::size_t(5),std::size_t(7),std::size_t(65538)}) {
        FakeTransport t; auto o=fast_options(); o.write_chunk=chunk;
        rejects([&]{msu2::Session s(t,o);},"invalid Session write chunk rejected");
    }
    for (int timeout:{0,-1}) {
        FakeTransport t; auto o=fast_options(); o.io_timeout=msu2::Milliseconds(timeout);
        rejects([&]{msu2::Session s(t,o);},"nonpositive Session timeout rejected");
    }
}

// A device on a real clock: bytes become readable at their time after the
// first read. lag makes every read that finds nothing return that much later.
struct TimedDevice final: msu2::Transport {
    using Ms=std::chrono::duration<double,std::milli>;
    std::deque<std::pair<double,Bytes>> script;              // ms after the first read
    std::function<void(TimedDevice&,double)> on_handshake;   // ms at the write
    double unplug_at=-1, lag=0;
    std::vector<double> sent; Bytes output; bool started=false; Clock::time_point start;
    double now() {if(!started){started=true;start=Clock::now();}return Ms(Clock::now()-start).count();}
    void at(double ms,Bytes b) {script.emplace_back(ms,std::move(b));}
    std::size_t read(std::uint8_t* dst,std::size_t capacity,msu2::Milliseconds timeout) override {
        for(const double end=now()+double(timeout.count());;) {
            const auto t=now();
            if(unplug_at>=0 && t>=unplug_at) throw std::runtime_error("device unplugged");
            if(!script.empty() && script.front().first<=t) {
                auto b=script.front().second; script.pop_front();
                check(b.size()<=capacity,"scripted read fits"); std::copy(b.begin(),b.end(),dst); return b.size();
            }
            if(t>=end+(timeout.count()?lag:0)) return 0;
            std::this_thread::sleep_for(std::chrono::microseconds(300));
        }
    }
    void write_all(const std::uint8_t* src,std::size_t n,msu2::Milliseconds) override {
        output.insert(output.end(),src,src+n); const auto t=now(); sent.push_back(t);
        if(on_handshake) on_handshake(*this,t);
    }
    void discard_input() override {check(false,"the handshake never discards input");}
};
struct HandshakeRun {bool ok=false,timeout=false,unexpected=false,cancelled=false,connected=false; double took=0; std::string error; msu2::HandshakeTiming timing;};
HandshakeRun run_handshake(TimedDevice& d,int timeout_ms=5000,std::function<bool()> cancelled={},int io_ms=150) {
    msu2::SessionOptions o; o.handshake_timeout=msu2::Milliseconds(timeout_ms); o.io_timeout=msu2::Milliseconds(io_ms); o.handshake_cancelled=std::move(cancelled);
    msu2::Session s(d,o); HandshakeRun r; const auto begin=Clock::now();
    try {r.ok=s.handshake()==1;}
    catch(const msu2::ReplyTimeout& e) {r.timeout=true;r.error=e.what();}
    catch(const msu2::UnexpectedReply& e) {r.unexpected=true;r.error=e.what();}
    catch(const msu2::HandshakeCancelled& e) {r.cancelled=true;r.error=e.what();}
    catch(const std::exception& e) {r.error=e.what();}
    r.took=TimedDevice::Ms(Clock::now()-begin).count(); r.timing=s.handshake_timing(); r.connected=s.connected();
    check(r.connected==r.ok,"only a complete handshake connects");
    check(d.sent.size()<=1 && (d.output.empty() || d.output==Bytes({0,'M','S','N','C','N'})),"the handshake is sent at most once");
    check(r.timing.sent==(d.sent.size()==1),"the record says whether the handshake was sent");
    return r;
}
void handshake_timing_tests() {
    const Bytes hello{0,'M','S','N','0','1'}, echo{0,'M','S','N','C','N'};
    const auto replies=[echo](TimedDevice& d,double t) {d.script.clear();d.at(t,echo);};
    const auto join=[](Bytes a,const Bytes& b) {a.insert(a.end(),b.begin(),b.end());return a;};
    const auto between=[](const TimedDevice& d,double low,double high,const std::string& what) {
        check(d.sent.size()==1,what+": sent once");
        check(d.sent[0]>=low && d.sent[0]<high,what+": sent at "+std::to_string(d.sent[0])+" ms");
    };
    {
        TimedDevice d; d.on_handshake=replies; d.at(0,hello); d.at(60,hello); d.at(160,hello);
        const auto r=run_handshake(d); check(r.ok,"queued then new broadcast connects "+r.error); between(d,60,110,"after the new broadcast");
        check(r.timing.fresh && r.timing.banners_before==2 && r.timing.banners_during_echo==0 && r.timing.wait_us>=60000 && r.timing.echo_us>=0,"timing of a new broadcast");
    }
    {
        TimedDevice d; d.on_handshake=replies; d.at(0,join(hello,hello)); d.at(0,hello); d.at(1,join(hello,hello)); d.at(70,hello);
        const auto r=run_handshake(d); check(r.ok && r.timing.fresh && r.timing.banners_before==6,"every queued broadcast is skipped "+r.error); between(d,70,160,"after several queued broadcasts");
    }
    {
        // An idle session may wait seconds for its first broadcast, which is new.
        TimedDevice d; d.on_handshake=replies; d.at(60,hello); d.at(200,hello);
        const auto r=run_handshake(d); check(r.ok && r.timing.fresh && r.timing.banners_before==1,"a first broadcast after silence is new "+r.error); between(d,60,150,"no second wait");
    }
    {
        TimedDevice d; d.on_handshake=replies; d.at(60,{0,'M','S'}); d.at(66,{'N','0'}); d.at(90,{'1'}); d.at(220,hello);
        const auto r=run_handshake(d); check(r.ok && r.timing.fresh,"a new broadcast may arrive in parts "+r.error); between(d,90,180,"after the last part");
    }
    {
        // The first half was queued, so the broadcast started before the wait.
        TimedDevice d; d.on_handshake=replies; d.at(0,{0,'M','S'}); d.at(40,{'N','0','1'}); d.at(140,hello);
        const auto r=run_handshake(d); check(r.ok && r.timing.fresh && r.timing.banners_before==2,"a half-queued broadcast is not new "+r.error); between(d,140,230,"after the next whole broadcast");
    }
    {
        // Too close to the queued one to be told apart: costs one more period.
        TimedDevice d; d.on_handshake=replies; d.at(0,hello); d.at(8,hello); d.at(108,hello);
        const auto r=run_handshake(d); check(r.ok && r.timing.fresh && r.timing.banners_before==3,"an early second broadcast is not taken as new "+r.error); between(d,108,200,"after the third broadcast");
    }
    {
        TimedDevice d; d.on_handshake=replies; d.at(0,hello);
        const auto r=run_handshake(d); check(r.ok && !r.timing.fresh && r.timing.banners_before==1,"a queued broadcast alone still connects "+r.error);
        between(d,290,400,"after the longest wait");
    }
    {
        TimedDevice d; d.on_handshake=replies; for(int i=0;i<200;++i) d.at(i*8,hello);
        const auto r=run_handshake(d); check(r.ok && !r.timing.fresh,"fast broadcasts cannot extend the wait "+r.error); between(d,290,400,"bounded with constant broadcasts");
    }
    {
        // handshake_timeout also ends the wait for a new broadcast, by sending.
        TimedDevice d; d.on_handshake=replies; d.at(0,hello);
        const auto r=run_handshake(d,150); check(r.ok && !r.timing.fresh,"a short timeout still sends after a broadcast "+r.error); between(d,145,300,"at the deadline");
        for(const int timeout:{21,30,150}) {
            TimedDevice l; l.on_handshake=replies; l.at(0,hello); l.lag=60;
            const auto p=run_handshake(l,timeout); check(p.ok && !p.timing.fresh,"reads returning past the deadline do not lose the broadcast "+p.error); between(l,0,500,"one late read");
        }
        TimedDevice m; m.on_handshake=replies; m.at(0,hello); m.at(170,hello); m.lag=60;
        const auto p=run_handshake(m,150); check(p.ok && p.timing.banners_before==2,"a late read may bring the next broadcast "+p.error);
        TimedDevice n; n.at(0,hello); n.at(170,{0,'M'}); n.lag=60;
        const auto h=run_handshake(n,150); check(h.timeout && n.sent.empty() && h.took<600,"a late half broadcast still ends the wait "+h.error);
        TimedDevice g; g.at(170,hello); g.lag=60;
        const auto x=run_handshake(g,150); check(x.timeout && g.sent.empty(),"a first broadcast after the deadline is too late "+x.error);
        TimedDevice f; f.at(0,hello); f.at(170,{2,3,7,0,0,0}); f.lag=60;
        const auto w=run_handshake(f,150); check(w.unexpected && f.sent.empty(),"a late wrong reply is still rejected "+w.error);
        TimedDevice e; e.on_handshake=replies; e.at(250,hello);
        const auto q=run_handshake(e,300); check(q.ok && q.timing.fresh,"a broadcast near the deadline connects "+q.error); between(e,250,300,"before the later deadline");
    }
    {
        // Broadcast sent between the handshake and its echo.
        TimedDevice d; d.at(0,hello); d.at(60,hello); d.on_handshake=[&](TimedDevice& x,double t) {x.script.clear();x.at(t+5,join(hello,echo));};
        const auto r=run_handshake(d); check(r.ok && r.timing.banners_during_echo==1 && r.timing.echo_us>=5000,"a collision whose echo arrives connects "+r.error);
        TimedDevice e; e.at(0,hello); e.at(60,hello); e.on_handshake=[&](TimedDevice& x,double t) {x.script.clear();x.at(t+5,hello);};
        const auto q=run_handshake(e); check(q.timeout && q.timing.banners_during_echo==1 && q.timing.echo_us>=150000 && q.took<1000,"a lost echo fails once and is recorded "+q.error);
        check(e.sent.size()==1,"a lost echo is not retried");
    }
    {
        TimedDevice d; const auto r=run_handshake(d,120);
        check(r.timeout && d.sent.empty() && r.timing.banners_before==0 && r.timing.wait_us>=120000 && r.took<600,"no broadcast: bounded, nothing sent "+r.error);
        TimedDevice e; e.at(0,hello); e.at(60,{0,'M','S'}); const auto q=run_handshake(e,200);
        check(q.timeout && e.sent.empty(),"nothing is sent inside an incomplete broadcast "+q.error);
    }
    {
        for(const auto& wrong:{Bytes{2,3,7,0,0,0},Bytes{8,1,0,0,0,0x1b},Bytes{0,'M','S','N','C','X'},Bytes{0,'M','S','N','C','N',0},Bytes{0,'M','S','N','C','N','x'}}) {
            TimedDevice d; d.at(0,hello); d.at(60,hello); d.on_handshake=[&](TimedDevice& x,double t) {x.script.clear();x.at(t,wrong);};
            const auto r=run_handshake(d); check(r.unexpected && d.sent.size()==1,"a wrong or longer reply is rejected "+r.error);
        }
        TimedDevice d; d.at(0,hello); d.at(60,hello); d.on_handshake=[&](TimedDevice& x,double t) {x.script.clear();x.at(t,echo);x.at(t,hello);};
        const auto r=run_handshake(d); check(r.unexpected && d.sent.size()==1,"data right after the echo is rejected "+r.error);
        // The longer wait gives unexpected input more time to appear; it still stops.
        TimedDevice e; e.at(0,hello); e.at(50,{2,3,7,0,0,0});
        const auto q=run_handshake(e); check(q.unexpected && e.sent.empty(),"a late reply before sending stops the handshake "+q.error);
    }
    {
        TimedDevice d; d.at(0,hello); const auto stop=Clock::now()+std::chrono::milliseconds(60);
        const auto r=run_handshake(d,5000,[stop]{return Clock::now()>=stop;});
        check(r.cancelled && d.sent.empty() && r.took<200,"stopping between broadcasts sends nothing "+r.error);
        TimedDevice e; const auto stop2=Clock::now()+std::chrono::milliseconds(60);
        const auto q=run_handshake(e,5000,[stop2]{return Clock::now()>=stop2;});
        check(q.cancelled && e.sent.empty() && q.took<250,"stopping without any broadcast sends nothing "+q.error);
        // Once sent, the bounded echo wait ends by itself.
        TimedDevice f; f.at(60,hello); f.on_handshake=[&](TimedDevice& x,double t) {x.script.clear();x.at(t+40,echo);};
        const auto p=run_handshake(f,5000,[&f]{return !f.sent.empty();}); check(p.ok,"stopping after sending does not break the echo wait "+p.error);
    }
    {
        TimedDevice d; d.at(0,hello); d.unplug_at=50; const auto r=run_handshake(d);
        check(!r.ok && !r.timeout && !r.cancelled && d.sent.empty() && r.error=="device unplugged" && r.took<300,"unplugging during the wait fails at once "+r.error);
    }
}

// Independent of the planner: tries every run of consecutive writes, in bytes.
std::size_t brute_run(std::vector<std::size_t> writes,bool window) {
    if (window) writes.push_back(18);
    std::size_t best=SIZE_MAX;
    for (std::size_t i=0;i<writes.size();++i) {
        std::size_t sum=0;
        for (std::size_t j=i;j<writes.size() && j-i+1<best;++j) { sum+=writes[j]; if (sum%64==0) { best=j-i+1; break; } }
    }
    return best;
}
std::vector<std::size_t> plain_writes(std::size_t bytes,std::size_t chunk=60) {
    std::vector<std::size_t> out(bytes/chunk,chunk); if (bytes%chunk) out.push_back(bytes%chunk); return out;
}
std::vector<std::size_t> planned(std::size_t bytes) {
    const auto plan=msu2::plan_payload_writes(bytes); return {plan.begin(),plan.end()};
}
void split_plan_tests() {
    // Every multiple of 6 up to a raw full frame. Pair frames can have nearly all of them.
    std::size_t worst=SIZE_MAX,long_worst=SIZE_MAX;
    for (std::size_t bytes=6;bytes<=39000;bytes+=6) {
        const auto writes=planned(bytes),plain=plain_writes(bytes); const auto text=" for "+std::to_string(bytes)+" B";
        std::size_t sum=0; bool legal=true;
        for (const auto n:writes) { sum+=n; legal&=n>=6 && n<=60 && n%6==0; }
        check(sum==bytes && legal,"planned writes cover the payload with 6..60 B commands"+text);
        const auto run=brute_run(writes,true);
        check(run>=brute_run(plain,true) && run>=16,"planned writes need at least as many merged writes as 60 B"+text);
        check(writes.size()<=plain.size()+plain.size()/8+15 || bytes==3510,"bounded number of extra writes"+text);
        worst=std::min(worst,run); if (bytes>7512) long_worst=std::min(long_worst,run);
        // The first one or two writes alone and everything else merged, with or without the next window.
        if (bytes>4096) continue;
        const auto hits=[&](const std::vector<std::size_t>& w) {
            unsigned mask=0; std::size_t rest=bytes;
            for (std::size_t i=0;i<2 && i+1<w.size();++i) { rest-=w[i]; mask|=(unsigned(rest%64==0)|unsigned((rest+18)%64==0)<<1)<<(2*i); }
            return mask;
        };
        check((hits(writes)&~hits(plain))==0,"a short payload gains no multiple of 64 after its first writes"+text);
    }
    check(worst==16 && long_worst==22,"documented shortest runs: 16 overall, 22 above 7512 B");
    check(brute_run(planned(32952),true)==25 && brute_run(planned(39000),true)==25,"documented runs for frame A and raw full frames");
    check(planned(32952).size()==611 && planned(174).size()==15 && planned(1200).size()==20,"documented write counts");
    check(brute_run(plain_writes(32952),true)==4,"60 B writes reach 192 B with the last four writes of frame A");
    for (std::size_t bytes:{std::size_t(0),std::size_t(5),std::size_t(64)})
        rejects([&]{msu2::plan_payload_writes(bytes);},"invalid planned payload length rejected");
}
std::vector<msu2::EncodedFrame> split_frames() {
    std::vector<msu2::EncodedFrame> frames; std::mt19937 random(7);
    const auto add=[&](const Bytes& pixels,msu2::Rect r) { for (auto mode:{msu2::Encoding::raw,msu2::Encoding::pair}) { frames.emplace_back(); msu2::encode_frame(pixels,r,mode,frames.back()); } };
    for (const char* name:{"moving","bars","solid","noise"}) { Bytes p; msu2::to_rgb565(msu2::make_pattern(name,0),p); add(p,{}); }
    for (const auto& r:{msu2::Rect{0,0,1,1},msu2::Rect{3,5,16,8},msu2::Rect{40,20,32,16},msu2::Rect{0,60,160,20},msu2::Rect{120,0,40,80},msu2::Rect{7,9,61,33}}) {
        Bytes p(std::size_t(r.width)*std::size_t(r.height)*2,0x21);
        add(p,r); for (std::size_t i=0;i<p.size();i+=1+random()%40) p[i]=static_cast<std::uint8_t>(random()); add(p,r);
    }
    return frames;
}
void split_session_tests() {
    const auto frames=split_frames(); auto fixed=fast_options(),spread=fast_options(); spread.write_split=msu2::WriteSplit::spread;
    fixed.io_timeout=spread.io_timeout=msu2::Milliseconds{2000};
    check(msu2::SessionOptions{}.write_split==msu2::WriteSplit::fixed,"fixed writes stay the core default");
    Bytes reference;
    for (int pass=0;pass<3;++pass) { // all frames back to back on one connection, as several rectangles are sent
        FakeTransport a,b; a.greeting(); b.greeting(); auto o=spread; msu2::TraceSink* none=nullptr;
        struct Ignore final:msu2::TraceSink { void record(const msu2::TraceEvent&) noexcept override {} } sink;
        o.trace=pass==1?&sink:none; o.trace_chunks=pass==1; o.write_chunk=pass==2?3840:60;
        msu2::Session x(a,fixed),y(b,o); x.handshake(); y.handshake();
        for (const auto& f:frames) {
            const auto before_x=a.write_lengths.size(),before_y=b.write_lengths.size();
            const auto sx=x.send(f),sy=y.send(f);
            auto expect=plain_writes(f.payload.size()); expect.insert(expect.begin(),18);
            check(std::vector<std::size_t>(a.write_lengths.begin()+before_x,a.write_lengths.end())==expect,"fixed mode keeps its write lengths");
            expect=planned(f.payload.size()); expect.insert(expect.begin(),18);
            check(std::vector<std::size_t>(b.write_lengths.begin()+before_y,b.write_lengths.end())==expect,"spread mode writes the plan, traced or not");
            check(sx.bytes==sy.bytes && sy.write_calls==expect.size(),"statistics count bytes and the real number of writes");
        }
        check(a.output==b.output && a.discard_count==b.discard_count,"both modes send the same bytes in the same order");
        if (!pass) reference=b.output; else check(b.output==reference,"trace and write_chunk do not affect spread writes");
    }
    // Fail the first, a middle and the last payload write of a long and of two short payloads.
    std::vector<msu2::EncodedFrame> picked{frames[1],frames[8]}; picked.emplace_back(); picked.back().window=frames[1].window;
    for (int i=0;i<29;++i) picked.back().payload.insert(picked.back().payload.end(),{4,std::uint8_t(i),1,2,3,4}); // 174 B
    for (const auto& f:picked) {
        const auto plan=planned(f.payload.size());
        for (std::size_t at:{std::size_t(0),plan.size()/2,plan.size()-1}) {
            FakeTransport t; t.greeting(); msu2::Session s(t,spread); s.handshake();
            t.fail_write_call=static_cast<int>(t.write_lengths.size()+1+at); const auto start=t.output.size();
            rejects([&]{s.send(f);},"a failed planned write is reported");
            std::size_t sent=0; for (std::size_t i=0;i<at;++i) sent+=plan[i];
            check(t.output.size()==start+18+sent && std::equal(f.payload.begin(),f.payload.begin()+sent,t.output.begin()+start+18),"exactly the planned prefix was sent before the failure");
            t.fail_write_call=-1; const auto size=t.output.size();
            rejects([&]{s.send(f);},"no retry after a failed planned write");
            check(!s.connected() && t.output.size()==size,"nothing follows a failed planned write");
        }
        FakeTransport t; t.greeting(); msu2::Session s(t,spread); s.handshake(); t.window_reply={8,1,0,0,0,0x1b};
        rejects([&]{s.send(f);},"spread mode keeps the exact window rule");
        check(!s.connected() && t.output.size()==6+18,"an abnormal reply sends none of the planned writes");
    }
    {
        FakeTransport t; t.greeting(); auto o=spread; o.io_timeout=msu2::Milliseconds{20}; msu2::Session s(t,o); s.handshake(); t.payload_delay=msu2::Milliseconds{6};
        rejects([&]{s.send(frames[0]);},"planned writes share one payload deadline");
        check(!s.connected() && t.write_budgets.size()<8,"the shared deadline stops planned writes: "+budget_text(t.write_budgets));
    }
}
#ifndef _WIN32
// The real SerialTransport against a pseudo terminal whose reader is slow or
// stops, with short write counts in two of the four cases. No serial device is opened.
void split_pty_tests() {
    struct Fd { int fd; ~Fd() { if (fd>=0) ::close(fd); } } master{::posix_openpt(O_RDWR|O_NOCTTY)};
    check(master.fd>=0 && ::grantpt(master.fd)==0 && ::unlockpt(master.fd)==0,"pseudo terminal available");
    const std::string name=::ptsname(master.fd); const auto frames=split_frames();
    const auto read_some=[&](Bytes& to,std::size_t most,int wait) {
        pollfd p{master.fd,POLLIN,0}; if (::poll(&p,1,wait)<=0 || !(p.revents&POLLIN)) return false;
        Bytes b(most); const auto n=::read(master.fd,b.data(),b.size()); if (n<=0) return false; to.insert(to.end(),b.begin(),b.begin()+n); return true;
    };
    for (const int mode:{0,1,2,3}) {
        const bool stalls=mode&1,partial=mode&2;
        Bytes expect,got; std::atomic<bool> bad=false,finished=false; const std::size_t count=stalls?1:4;
        auto o=fast_options(); o.write_split=msu2::WriteSplit::spread; o.handshake_timeout=msu2::Milliseconds{5000}; o.io_timeout=msu2::Milliseconds{stalls?300:5000};
        msu2::SerialTransport serial(name); msu2::Session s(serial,o);
        std::thread device([&] {
            const auto reply=[&](Bytes b) { iovec part{b.data(),b.size()}; if (::writev(master.fd,&part,1)!=static_cast<ssize_t>(b.size())) bad=true; };
            const auto upto=[&](std::size_t size,std::size_t step,int pause_ms) { while (got.size()<size) { if (!read_some(got,std::min(step,size-got.size()),4000)) { bad=true; return; } if (pause_ms) std::this_thread::sleep_for(msu2::Milliseconds(pause_ms)); } };
            reply({0,'M','S','N','1','6'}); upto(6,6,0); reply({0,'M','S','N','C','N'}); std::size_t at=6;
            for (std::size_t i=0;i<count && !bad;++i) {
                upto(at+18,18,0); at+=18; reply({2,3,7,0,0,0});
                std::this_thread::sleep_for(msu2::Milliseconds(30)); // let the kernel queue fill
                if (stalls) { while (!finished) std::this_thread::sleep_for(msu2::Milliseconds(1)); while (read_some(got,4096,50)) {} return; }
                const auto end=at+frames[i].payload.size(); upto(std::min(end,at+2000),7,0); upto(end,997,1); at=end;
            }
        });
        std::string failure; std::size_t done=0; short_writes_done=0;
        try { s.handshake(); short_writes_from=partial?1:0; for (;done<count;++done) s.send(frames[done]); } catch (const std::exception& e) { failure=e.what(); }
        short_writes_from=0; finished=true; device.join();
        check((short_writes_done>0)==partial,"short writes happen only when forced");
        expect.assign(msu2::handshake_command.begin(),msu2::handshake_command.end());
        for (std::size_t i=0;i<count;++i) { expect.insert(expect.end(),frames[i].window.begin(),frames[i].window.end()); expect.insert(expect.end(),frames[i].payload.begin(),frames[i].payload.end()); }
        if (!stalls) check(failure.empty() && !bad && got==expect,"slow reader receives every planned byte once and in order: "+failure);
        else {
            check(!failure.empty() && !s.connected() && !bad,"a stalled reader fails the session");
            check(got.size()>24 && got.size()<expect.size() && std::equal(got.begin(),got.end(),expect.begin()),"a partly accepted write leaves an exact prefix");
            const auto size=got.size(); rejects([&]{s.send(frames[0]);},"no write after a partial one"); read_some(got,64,20);
            check(got.size()==size,"nothing follows a partial write");
            std::cout << "stalled PTY" << (partial?", short writes":"") << ": received " << size-24 << " payload bytes; " << failure << '\n';
        }
    }
}
#endif

struct TempFiles {
    std::filesystem::path dir;
    TempFiles() {
        dir=std::filesystem::temp_directory_path()/ ("msu2-core-"+std::to_string(Clock::now().time_since_epoch().count()));
        std::filesystem::create_directory(dir);
    }
    ~TempFiles() { std::error_code ec; std::filesystem::remove_all(dir,ec); }
    std::string put(const std::string& name,const std::string& data) {
        auto p=dir/name; std::ofstream stream(p,std::ios::binary); stream.write(data.data(),static_cast<std::streamsize>(data.size()));
        if (!stream) throw std::runtime_error("test fixture write failed");
        return p.string();
    }
};
void image_tests() {
    TempFiles files;
    const auto p3=files.put("valid-p3.ppm","P3\n# dimensions\n2 1\n15\n15 0 0 # between samples\n0 15 15\n");
    auto img=msu2::read_ppm(p3);
    check(img.width==2 && img.height==1 && img.rgb==Bytes({255,0,0,0,255,255}),"P3 comments and maxval scale");
    std::string p6="P6\n2 1\n255\n"; p6.append("\x20\x23\x0A\x00\x0D\xFF",6);
    img=msu2::read_ppm(files.put("valid-p6.ppm",p6));
    check(img.rgb==Bytes({32,35,10,0,13,255}),"P6 binary-leading whitespace/hash and NUL preserved");
    std::string p6scale="P6\n1 1\n15\n"; p6scale.append("\x0F\x00\x0F",3);
    check(msu2::read_ppm(files.put("p6-scale.ppm",p6scale)).rgb==Bytes({255,0,255}),"P6 maxval scale");
    const auto out=(files.dir/"roundtrip.ppm").string(); msu2::write_ppm(out,img);
    check(msu2::read_ppm(out).rgb==img.rgb,"PPM binary round trip");
    const std::vector<std::string> bad={"","P5\n1 1\n255\nxxx","P3\n0 1\n255\n0 0 0",
        "P3\n-1 1\n255\n0 0 0","P3\n1 1\n0\n0 0 0","P3\n1 1\n256\n0 0 0",
        "P3\n1 1\n255\n0 0","P3\n1 1\n255\n0 0 256","P3\n1 1\n255\n0 0 -1",
        "P3\n1 1\n255\n0 0 garbage","P6\n1 1\n255\nxx","P6\n1 1\n255",
        "P3\n2147483647 2147483647\n255\n", "P3\n16777217 1\n255\n","P3\n999999999999999999999 1\n255\n"};
    for (std::size_t i=0;i<bad.size();++i) {
        const auto p=files.put("bad-"+std::to_string(i)+".ppm",bad[i]);
        rejects([&]{msu2::read_ppm(p);},"malformed PPM rejected "+std::to_string(i));
    }
    rejects([&]{msu2::read_ppm((files.dir/"missing.ppm").string());},"missing PPM rejected");
    msu2::Image colors{5,1,Bytes{255,0,0,0,255,0,0,0,255,255,255,255,0,0,0}};
    Bytes packed; msu2::to_rgb565(colors,packed);
    check(packed==Bytes({0xF8,0,0x07,0xE0,0,0x1F,0xFF,0xFF,0,0}),"RGB565 golden primaries, white, black, big-endian");
    msu2::Image solid{3,3,Bytes(27,117)};
    const auto sized=msu2::resize_crop(solid,160,80);
    check(sized.width==160 && sized.height==80 && sized.rgb==Bytes(38400,117),"resize/crop solid exact");
    // A 6x2 image has a centered four-column crop. Bilinear interpolation may
    // blend the boundary samples, so verify the interior and symmetric edges.
    msu2::Image strip{6,2,Bytes(36)};
    for (int y=0;y<2;++y) for (int x=0;x<6;++x) {
        const auto p=std::size_t(y*6+x)*3; strip.rgb[p]=x==0?255:0; strip.rgb[p+1]=(x>0&&x<5)?255:0; strip.rgb[p+2]=x==5?255:0;
    }
    const auto crop=msu2::resize_crop(strip,160,80);
    bool green=true;
    for (int y=0;y<80;++y) for (int x=20;x<140;++x) {
        const auto i=std::size_t(y*160+x)*3;
        green=green && crop.rgb[i]==0 && crop.rgb[i+1]==255 && crop.rgb[i+2]==0;
    }
    check(green,"centered crop retains green interior");
    check(crop.rgb[0]==crop.rgb[(159*3)+2] && crop.rgb[1]==crop.rgb[(159*3)+1] &&
          crop.rgb[0]<128 && crop.rgb[2]==0 && crop.rgb[159*3]==0,"centered crop symmetric boundary blend");
    for (const auto& malformed:{msu2::Image{},msu2::Image{1,1,{}},msu2::Image{1,1,Bytes(4)},msu2::Image{-1,1,Bytes(3)}}) {
        rejects([&]{msu2::to_rgb565(malformed,packed);},"malformed RGB888 image rejected");
        rejects([&]{msu2::resize_crop(malformed,160,80);},"malformed resize source rejected");
        rejects([&]{msu2::write_ppm(out,malformed);},"malformed PPM output rejected");
    }
    rejects([&]{msu2::resize_crop(solid,0,80);},"zero resize width rejected");
    for (const auto& name:{"bars","solid","checker","gradient","noise","moving"}) {
        const auto pattern=msu2::make_pattern(name,17);
        check(pattern.width==160 && pattern.height==80 && pattern.rgb.size()==38400,"pattern dimensions "+std::string(name));
        msu2::to_rgb565(pattern,packed); check(packed.size()==25600,"pattern conversion "+std::string(name));
    }
    rejects([]{msu2::make_pattern("unknown");},"unknown pattern rejected");
}
void latest_tests() {
    msu2::LatestFrame<int> q;
    q.put(1); int current=0; check(q.take(current) && current==1,"take in-flight frame");
    q.put(2); q.put(3); q.put(4);
    check(current==1,"in-flight frame never overwritten");
    check(q.dropped()==2 && q.take(current) && current==4,"backpressure drops old waiting frames and retains latest");
    q.put(5); q.close(); check(q.take(current) && current==5,"close drains one pending frame");
    check(!q.take(current),"closed empty queue stops consumer");
    q.put(6); check(!q.take(current) && q.dropped()==2,"put after close ignored");
    msu2::LatestFrame<int> blocking;
    std::atomic<bool> done=false;
    std::thread consumer([&]{int value=0; check(!blocking.take(value),"close wakes blocked consumer"); done=true;});
    blocking.close(); consumer.join(); check(done,"consumer woke");
    msu2::LatestFrame<int> failed;
    failed.close(std::make_exception_ptr(std::runtime_error("capture error")));
    rejects([&]{failed.take(current);},"producer exception reaches consumer");
}
}
int main() {
    try {
        protocol_tests(); std::cout << "PASS protocol golden/independent decode\n";
        image_tests(); std::cout << "PASS PPM/RGB565/crop/patterns\n";
        session_tests(); std::cout << "PASS fake transport handshake/ACK/failure/thread/chunk\n";
        handshake_timing_tests(); std::cout << "PASS handshake after a new broadcast: queued, parts, collision, cancel, unplug\n";
        split_plan_tests(); split_session_tests();
#ifndef _WIN32
        split_pty_tests();
#endif
        std::cout << "PASS planned payload writes: lengths, bytes, failures, partial writes\n";
        latest_tests(); std::cout << "PASS latest-frame backpressure\n";
        std::cout << "PASS " << checks << " assertions\n"; return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL after " << checks << " assertions: " << e.what() << '\n'; return 1; }
}
