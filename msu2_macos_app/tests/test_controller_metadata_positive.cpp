#include "msu2app/controller.hpp"
#include "msu2app/platform.hpp"
#include "msu2/trace.hpp"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
using namespace std::chrono_literals;
namespace {
std::atomic<bool> recovery_mode{false};
std::atomic<int> recovery_grabs{0}, recovery_instances{0}, recovery_full_windows{0}, recovery_window_commands{0}, recovery_sent_at_grab{0};
std::atomic<bool> recovery_handshake_done{false}, recovery_post_handshake_grab{false};
std::int64_t recovery_callback_ns=0;
struct Gate {
 std::mutex m; std::condition_variable cv; int permit=0, entered=0, acks=0; bool closed=false;
 bool next(int& i){std::unique_lock<std::mutex> l(m);++entered;cv.notify_all();cv.wait(l,[&]{return permit>i||closed;});if(closed)return false;++i;return true;}
 void wait(int& v,int n,const char* what){std::unique_lock<std::mutex> l(m);if(!cv.wait_for(l,8s,[&]{return v>=n||closed;} )||v<n)throw std::runtime_error(std::string("watchdog: ")+what);}
 void release(int n){std::lock_guard<std::mutex> l(m);permit=n;cv.notify_all();}
 void ack(){std::lock_guard<std::mutex> l(m);++acks;cv.notify_all();}
 void close(){std::lock_guard<std::mutex> l(m);closed=true;cv.notify_all();}
}; Gate gate;
struct GateUnblock { ~GateUnblock(){gate.close();} };
std::vector<std::string> csv(const std::string& s){std::vector<std::string> out;std::string x;bool q=false;for(size_t i=0;i<s.size();++i){char c=s[i];if(c=='"'){if(q&&i+1<s.size()&&s[i+1]=='"'){x+='"';++i;}else q=!q;}else if(c==','&&!q){out.push_back(x);x.clear();}else x+=c;}if(q)throw std::runtime_error("bad CSV quoting");out.push_back(x);return out;}
void check(bool b,const char*m){if(!b)throw std::runtime_error(m);}
}
namespace msu2app {
struct ScreenCapture::Impl{};
ScreenCapture::ScreenCapture():impl_(std::make_unique<Impl>()){}
ScreenCapture::~ScreenCapture()=default;
msu2::Image ScreenCapture::grab(SourceMetadata* m){int sample;if(recovery_mode){sample=recovery_grabs.fetch_add(1);if(sample==1&&recovery_handshake_done.load())recovery_post_handshake_grab=true;if(m){m->available=true;m->epoch=1;m->sequence=sample+1;if(sample==0)recovery_callback_ns=msu2::trace_now_ns();m->callback_ns=sample==1?recovery_callback_ns:msu2::trace_now_ns();}}else{static thread_local int i=0;if(!gate.next(i))return {};sample=i-1;if(m){m->available=true;m->epoch=sample<3?1:2;m->sequence=sample<2?10:(sample==2?11:1);static std::int64_t cached[3]={};int slot=(sample<2?0:(sample==2?1:2));if(!cached[slot])cached[slot]=msu2::trace_now_ns()-1000000;m->callback_ns=cached[slot];}}msu2::Image im;im.width=160;im.height=80;im.rgb.assign(160*80*3,recovery_mode?static_cast<std::uint8_t>(40+sample):42);return im;}
std::vector<Device> enumerate_devices(){return {};}
msu2::Image load_image(const std::string&){return {};}
void save_image_png(const std::string&,const msu2::Image&){}
bool capture_permission(){return true;}bool request_capture_permission(){return true;}
}
namespace {
struct Fake final:msu2::Transport {
 int instance=recovery_mode?++recovery_instances:0; bool first_window=true;
 std::vector<uint8_t> rx{0,'M','S','N','0','1'};
 size_t read(uint8_t*d,size_t n,msu2::Milliseconds)override{if(rx.empty())return 0;size_t k=std::min(n,rx.size());for(size_t j=0;j<k;++j){d[j]=rx.front();rx.erase(rx.begin());}if(k>=2&&d[0]==2&&d[1]==3)gate.ack();return k;}
 void discard_input()override{rx.clear();}
 void write_all(const uint8_t*p,size_t n,msu2::Milliseconds)override{if(n==6&&p[0]==0){rx.insert(rx.end(),p,p+n);if(recovery_mode&&instance>1)recovery_handshake_done=true;}else if(n==18&&p[0]==2&&p[1]==0){if(recovery_mode&&instance>1){++recovery_window_commands;if(p[2]==0&&p[3]==0&&p[4]==0&&p[5]==0&&p[8]==0&&p[9]==160&&p[10]==0&&p[11]==80)++recovery_full_windows;recovery_sent_at_grab=recovery_grabs.load();}if(recovery_mode&&instance==1&&first_window){first_window=false;return;}rx.insert(rx.end(),{2,3,7,0,0,0});}}
};
void verify(const std::string& dir){std::ifstream in(dir+"/diagnostics.csv");check(bool(in),"missing diagnostics csv");std::string line;check(bool(std::getline(in,line)),"missing header");check(line=="t_us,kind,stage,result,frame,patch,v0,v1,v2,v3,v4,v5,rx_len,rx_hex,detail","unexpected header");std::vector<std::vector<std::string>> rows;while(std::getline(in,line)){auto f=csv(line);check(f.size()==15,"CSV column count");rows.push_back(std::move(f));}const int epochs[]={1,1,1,2},seqs[]={10,10,11,1},reps[]={0,1,0,0};std::map<int,int> frame_sample;bool got_identity[4]={},got_cb[4]={},got_take[4]={},end=false;int ids=0,cbs=0,takes=0;for(const auto& f:rows){if(f[1]=="log"&&f[2]=="end")end=true;if(f[1]=="capture"&&f[2]=="identity"){int sample=ids++,frame=std::stoi(f[4]);check(sample<4,"too many identity rows");check(f[3]=="available"&&std::stoi(f[6])==epochs[sample]&&std::stoi(f[7])==seqs[sample]&&std::stoi(f[8])==reps[sample],"identity tuple mismatch");check(frame_sample.emplace(frame,sample).second,"duplicate identity frame");got_identity[sample]=true;}}for(const auto& f:rows){if((f[2]=="identity"&&f[1]=="capture")||(f[2]=="callback_to_host"&&f[1]=="frame")||(f[2]=="take"&&f[1]=="frame"))check(std::stoll(f[12])==0&&f[13].empty(),"RX fields should be empty for frame diagnostics");if(f[1]=="frame"&&f[2]=="callback_to_host"){int frame=std::stoi(f[4]);check(frame_sample.count(frame),"callback has no identity");int n=frame_sample[frame];check(f[3]=="ok"&&std::stoll(f[6])>=0,"callback age invalid");check(std::stoi(f[7])==epochs[n]&&std::stoi(f[8])==seqs[n]&&std::stoi(f[9])==reps[n],"callback identity mismatch");got_cb[n]=true;++cbs;}if(f[1]=="frame"&&f[2]=="take"){int frame=std::stoi(f[4]);check(frame_sample.count(frame),"take has no identity");int n=frame_sample[frame];check(std::stoll(f[6])>=0,"queue age invalid");got_take[n]=true;++takes;}}check(end,"missing log,end");check(ids==4&&cbs==4&&takes==4,"missing frame records");for(int i=0;i<4;++i)check(got_identity[i]&&got_cb[i]&&got_take[i],"frame diagnostics incomplete");}
void verify_recovery_without_diagnostics(const std::string& root){
 setenv("MSU2_DIAGNOSTICS","0",1);recovery_mode=true;recovery_grabs=0;recovery_instances=0;recovery_full_windows=0;recovery_window_commands=0;recovery_sent_at_grab=0;recovery_handshake_done=false;recovery_post_handshake_grab=false;recovery_callback_ns=0;
 msu2app::Dependencies d;d.lease=[](const std::string&){return std::make_shared<int>(1);};d.transport=[](const std::string&){return std::make_unique<Fake>();};d.device_identity=[](const std::string&){return std::string("fake-desktop-device");};
 auto app=std::make_unique<msu2app::Controller>(root,std::move(d));msu2app::Settings s;s.port="/dev/offline-recovery";s.source="desktop";s.fps=1;s.differential=false;s.timeout_ms=100;s.auto_reconnect=true;app->start_stream(s);
 const auto deadline=std::chrono::steady_clock::now()+10s;msu2app::Snapshot state;
 // The first window times out and latches. Only a manual connect reopens it.
 auto idle=[&]{do{std::this_thread::sleep_for(5ms);state=app->snapshot();}while(state.busy&&std::chrono::steady_clock::now()<deadline);check(!state.busy,"worker did not become idle");};
 idle();check(state.guard_stopped&&recovery_instances.load()==1,"timeout must latch without reopening");
 app->connect(s);idle();check(state.connected&&!state.guard_stopped&&recovery_window_commands.load()==0,"manual connect must not send a window");
 // The next grab returns the callback cached before the handshake.
 recovery_grabs=1;app->start_stream(s);
 while(std::chrono::steady_clock::now()<deadline){state=app->snapshot();if(recovery_full_windows.load()>=1&&state.sent>=1)break;std::this_thread::sleep_for(5ms);}
 app->stop();app.reset();recovery_mode=false;
 check(recovery_instances.load()>=2,"manual connect did not reopen fake transport");check(recovery_handshake_done.load()&&recovery_post_handshake_grab.load(),"cached callback grab did not begin after successful reconnect handshake");check(recovery_grabs.load()>=3,"fresh callback was not requested after stale cached callback");check(recovery_window_commands.load()==1&&recovery_full_windows.load()==1,"recovery must send exactly one 160x80 full window");check(recovery_sent_at_grab.load()==3,"full window after manual connect did not wait for fresh callback");check(!state.preview.rgb.empty()&&state.preview.rgb.front()==42,"first delivered recovery image did not contain the fresh callback marker");check(state.reconnects>=1&&state.sent>=1,"recovery update was not delivered");
}
}
int main(int argc,char**argv){try{if(argc!=2)throw std::runtime_error("usage: test_controller_metadata_positive LOG_ROOT");setenv("MSU2_DIAGNOSTICS","1",1);msu2app::Dependencies d;d.lease=[](const std::string&){return std::make_shared<int>(1);};d.transport=[](const std::string&){return std::make_unique<Fake>();};std::string dir;auto app=std::make_unique<msu2app::Controller>(argv[1],std::move(d));GateUnblock unblocking;msu2app::Settings s;s.port="/dev/offline-metadata";s.source="desktop";s.fps=1;s.differential=false;s.timeout_ms=100;app->start_stream(s);for(int i=1;i<=4;++i){int entered=i;gate.wait(gate.entered,entered,"grab entered");gate.release(i);gate.wait(gate.acks,i,"frame ACK");}dir=app->snapshot().log_directory;app->stop();gate.close();app.reset();verify(dir);verify_recovery_without_diagnostics(std::string(argv[1])+"/recovery");std::cout<<"metadata positive controller diagnostics and reconnect passed\n";return 0;}catch(const std::exception&e){recovery_mode=false;gate.close();std::cerr<<"metadata positive failed: "<<e.what()<<"\n";return 1;}}
