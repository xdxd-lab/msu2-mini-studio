// Bounded, non-sanitized process resource probe. Fake source/transport only.
#include "msu2app/controller.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <libproc.h>
#include <mach/mach.h>
#include <sys/proc_info.h>
#include <sys/resource.h>
#include <unistd.h>

using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;

namespace {
struct Resources {
    std::atomic<unsigned> opens{0},active_transports{0},destroyed_transports{0};
    std::atomic<unsigned> active_leases{0},source_calls{0},window_writes{0},payload_writes{0};
};

struct Lease {
    explicit Lease(Resources& r):resources(r){++resources.active_leases;}
    ~Lease(){--resources.active_leases;}
    Resources& resources;
};

class FakeTransport final:public msu2::Transport {
public:
    explicit FakeTransport(Resources& r):resources_(r),rx_{0,'M','S','N','0','1'} {
        ++resources_.opens;++resources_.active_transports;
    }
    ~FakeTransport() override {--resources_.active_transports;++resources_.destroyed_transports;}
    std::size_t read(std::uint8_t* dst,std::size_t capacity,msu2::Milliseconds timeout) override {
        if(rx_.empty()){std::this_thread::sleep_for(std::min(timeout,msu2::Milliseconds(1)));return 0;}
        const auto count=std::min(capacity,rx_.size());
        for(std::size_t i=0;i<count;++i){dst[i]=rx_.front();rx_.pop_front();}
        return count;
    }
    void write_all(const std::uint8_t* bytes,std::size_t count,msu2::Milliseconds) override {
        if(count==6&&bytes[0]==0){rx_.insert(rx_.end(),bytes,bytes+count);return;}
        if(count==18&&bytes[0]==2&&bytes[1]==0){
            ++resources_.window_writes;
            rx_.insert(rx_.end(),{2,3,7,0,0,0});
            return;
        }
        ++resources_.payload_writes;
    }
    void discard_input() override {rx_.clear();}
private:
    Resources& resources_;
    std::deque<std::uint8_t> rx_;
};

struct Metrics {std::uint64_t rss_bytes=0;std::uint64_t fds=0,threads=0;double cpu_seconds=0;};
Metrics metrics(){
    Metrics m;
    mach_task_basic_info_data_t task{};mach_msg_type_number_t task_count=MACH_TASK_BASIC_INFO_COUNT;
    if(task_info(mach_task_self(),MACH_TASK_BASIC_INFO,reinterpret_cast<task_info_t>(&task),&task_count)!=KERN_SUCCESS)
        throw std::runtime_error("task_info(MACH_TASK_BASIC_INFO) failed");
    m.rss_bytes=task.resident_size;
    thread_act_array_t thread_list=nullptr;mach_msg_type_number_t thread_count=0;
    if(task_threads(mach_task_self(),&thread_list,&thread_count)!=KERN_SUCCESS)
        throw std::runtime_error("task_threads failed");
    m.threads=thread_count;
    for(mach_msg_type_number_t i=0;i<thread_count;++i)mach_port_deallocate(mach_task_self(),thread_list[i]);
    if(thread_list)vm_deallocate(mach_task_self(),reinterpret_cast<vm_address_t>(thread_list),thread_count*sizeof(thread_t));
    std::vector<std::uint8_t> fds(256*1024);
    int fd_bytes=0;
    for(;;){
        fd_bytes=proc_pidinfo(getpid(),PROC_PIDLISTFDS,0,fds.data(),static_cast<int>(fds.size()));
        if(fd_bytes<=0)throw std::runtime_error("proc_pidinfo(PROC_PIDLISTFDS) failed or returned no descriptors");
        if(static_cast<std::size_t>(fd_bytes)<fds.size())break;
        if(fds.size()>=8*1024*1024)throw std::runtime_error("FD list exceeded 8 MiB probe buffer");
        fds.resize(fds.size()*2);
    }
    if(static_cast<std::size_t>(fd_bytes)%sizeof(proc_fdinfo)!=0)throw std::runtime_error("proc_pidinfo returned a partial FD record");
    m.fds=static_cast<std::uint64_t>(fd_bytes)/sizeof(proc_fdinfo);
    rusage usage{};if(getrusage(RUSAGE_SELF,&usage)!=0)throw std::runtime_error("getrusage failed");
    const auto seconds=[](const timeval& t){return static_cast<double>(t.tv_sec)+static_cast<double>(t.tv_usec)/1e6;};
    m.cpu_seconds=seconds(usage.ru_utime)+seconds(usage.ru_stime);
    return m;
}
std::uint64_t probe_file_bytes(const std::filesystem::path& path){
    std::error_code ec;const auto n=std::filesystem::file_size(path,ec);return ec?0:static_cast<std::uint64_t>(n);
}
void wait_idle(msu2app::Controller& app){
    const auto deadline=Clock::now()+10s;
    while(app.snapshot().busy){if(Clock::now()>=deadline)throw std::runtime_error("controller did not become idle within 10 seconds");std::this_thread::sleep_for(5ms);}
}
}

int main(int argc,char** argv){
    try{
        if(argc<2||argc>4)throw std::runtime_error("usage: controller_resource_probe OUTPUT_DIR [DURATION_SECONDS:1..86400] [DIAGNOSTICS_LEVEL:0..2]");
        unsigned duration_seconds=120;
        if(argc>=3){
            const std::string value=argv[2];
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),duration_seconds);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||duration_seconds<1||duration_seconds>86400)
                throw std::runtime_error("duration must be an integer from 1 to 86400 seconds");
        }
        const auto duration=std::chrono::seconds(duration_seconds);
        alarm(duration_seconds+60); // hard bound includes Stop and Controller destruction
        unsigned diagnostics_level=0;
        if(argc==4){
            const std::string value=argv[3];
            const auto parsed=std::from_chars(value.data(),value.data()+value.size(),diagnostics_level);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||diagnostics_level>2)
                throw std::runtime_error("diagnostics level must be an integer from 0 to 2");
        }
        if(diagnostics_level) {
            if(setenv("MSU2_DIAGNOSTICS",std::to_string(diagnostics_level).c_str(),1)!=0)
                throw std::runtime_error("cannot set diagnostics environment");
        } else unsetenv("MSU2_DIAGNOSTICS");
        const std::filesystem::path output=argv[1];std::filesystem::create_directories(output);
        const auto csv_path=output/"samples.csv";std::ofstream csv(csv_path);
        if(!csv)throw std::runtime_error("cannot create samples.csv");
        csv<<"phase,elapsed_s,rss_bytes,cpu_seconds,window_cpu_percent,fds,threads,sent,bytes,ack_timeouts,transport_errors,active_fake_transports,active_fake_leases,source_calls\n";
        Resources resources;
        auto deps=msu2app::Dependencies{};
        deps.lease=[&](const std::string&){return std::make_shared<Lease>(resources);};
        deps.transport=[&](const std::string&){return std::make_unique<FakeTransport>(resources);};
        // Supplying identity is required: Controller otherwise enumerates
        // IORegistry to identify a real port even when transport is injected.
        deps.device_identity=[](const std::string&){return std::string("fake-resource-probe-device");};
        deps.source=[&](const msu2app::Settings& settings,unsigned id){++resources.source_calls;return msu2::make_pattern(settings.source,id);};

        const auto baseline=metrics();
        csv<<"baseline,0,"<<baseline.rss_bytes<<','<<baseline.cpu_seconds<<",0,"<<baseline.fds<<','<<baseline.threads<<",0,0,0,0,0,0,0\n";
        msu2app::Snapshot last;Metrics stopped{},disconnected{},final{};std::uint64_t events_size=0,stream_size=0;
        auto record=[&](const char* phase,double elapsed,const Metrics& m,const msu2app::Snapshot& s,double cpu_pct){
            csv<<phase<<','<<elapsed<<','<<m.rss_bytes<<','<<m.cpu_seconds<<','<<cpu_pct<<','<<m.fds<<','<<m.threads<<','
               <<s.sent<<','<<s.bytes<<','<<s.ack_timeouts<<','<<s.transport_errors<<','<<resources.active_transports.load()<<','
               <<resources.active_leases.load()<<','<<resources.source_calls.load()<<'\n';csv.flush();
        };
        double measured_seconds=0;
        Metrics peak{};bool have_peak=false;double peak_cpu_pct=0;std::uint64_t peak_fds=0,peak_threads=0;
        {
        msu2app::Controller app(output.string()+"/controller-logs",std::move(deps));
        msu2app::Settings settings;settings.port="/dev/fake-msu2-resource-probe";settings.source="moving";
        settings.fps=30;settings.pair=true;settings.differential=false;settings.timeout_ms=200;settings.chunk=600;
        app.connect(settings);wait_idle(app);
        if(!app.snapshot().connected||resources.opens!=1)throw std::runtime_error("fake connection setup failed");
        app.start_stream(settings);
        const auto run_start=Clock::now();auto previous_time=run_start;auto next_sample=run_start+1s;
        auto last_progress=run_start;double previous_cpu=metrics().cpu_seconds;std::uint64_t previous_sent=0;
        while(Clock::now()<run_start+duration){
            std::this_thread::sleep_until(next_sample);next_sample+=1s;
            const auto now=Clock::now();const double elapsed=std::chrono::duration<double>(now-run_start).count();
            const auto m=metrics();const auto state=app.snapshot();last=state;
            if(!state.busy||!state.streaming||!state.connected||state.paused)
                throw std::runtime_error("stream stopped, disconnected, or paused before the requested sample interval completed");
            if(state.ack_timeouts||state.handshake_failures||state.transport_errors)
                throw std::runtime_error("fake stream reported a connection or transport failure");
            if(state.sent>previous_sent)last_progress=now;
            else if(now-last_progress>=2s)throw std::runtime_error("completed frame count made no progress for 2 seconds");
            const double wall=std::chrono::duration<double>(now-previous_time).count();
            const double cpu_pct=wall>0?std::max(0.0,(m.cpu_seconds-previous_cpu)/wall*100.0):0;
            record("active",elapsed,m,state,cpu_pct);
            if(!have_peak||m.rss_bytes>peak.rss_bytes)peak.rss_bytes=m.rss_bytes;
            have_peak=true;
            peak_fds=std::max(peak_fds,m.fds);peak_threads=std::max(peak_threads,m.threads);peak_cpu_pct=std::max(peak_cpu_pct,cpu_pct);
            previous_time=now;previous_cpu=m.cpu_seconds;previous_sent=state.sent;
        }
        measured_seconds=std::chrono::duration<double>(Clock::now()-run_start).count();
        if(measured_seconds<duration_seconds||!have_peak)throw std::runtime_error("probe did not complete its full active interval");
        app.stop();wait_idle(app);last=app.snapshot();
        stopped=metrics();record("stopped_connected",measured_seconds,stopped,last,0);
        if(!last.connected||last.streaming)throw std::runtime_error("Stop must leave the fake connection ready and the stream stopped");
        app.disconnect();
        // disconnect() queues a request without marking busy; a Stop-completed
        // idle snapshot is not proof that the worker has processed that request.
        // close() releases the resources before publishing connected=false.
        const auto disconnect_deadline=Clock::now()+10s;
        while(app.snapshot().connected||app.snapshot().busy){
            if(Clock::now()>=disconnect_deadline)throw std::runtime_error("fake disconnect did not complete within 10 seconds");
            std::this_thread::sleep_for(5ms);
        }
        last=app.snapshot();
        disconnected=metrics();record("disconnected",measured_seconds,disconnected,last,0);
        if(resources.active_transports!=0||resources.active_leases!=0)throw std::runtime_error("fake resources remain after disconnect");
        }
        final=metrics();
        csv.close();
        events_size=probe_file_bytes(last.log_directory+"/events.log");
        stream_size=probe_file_bytes(last.log_directory+"/stream_1.csv");
        const auto diagnostic_path=std::filesystem::path(last.log_directory)/"diagnostics.csv";
        bool diagnostic_begin=false,diagnostic_end=false;
        if(diagnostics_level){
            std::ifstream diagnostic(diagnostic_path);
            std::string row;
            while(std::getline(diagnostic,row)){
                if(row.find(",log,begin,")!=std::string::npos)diagnostic_begin=true;
                if(row.find(",log,end,")!=std::string::npos)diagnostic_end=true;
            }
            if(!diagnostic_begin||!diagnostic_end)throw std::runtime_error("requested diagnostics missing begin or drained end record");
        }
        std::ofstream summary(output/"summary.txt");
        summary<<"duration_seconds="<<duration_seconds<<"\nmeasured_seconds="<<measured_seconds<<"\nmeasurement=process resident_size, getrusage user+system CPU seconds, proc_pidinfo FD count, task_threads count\n"
               <<"source=make_pattern(moving); transport=FakeTransport; sanitizer=off\n"
               <<"diagnostics_level="<<diagnostics_level<<"\ndiagnostics_log_bytes="<<probe_file_bytes(diagnostic_path)<<"\ndiagnostics_begin="<<diagnostic_begin<<"\ndiagnostics_end="<<diagnostic_end<<'\n'
               <<"baseline_rss_bytes="<<baseline.rss_bytes<<"\nbaseline_cpu_seconds="<<baseline.cpu_seconds<<"\nbaseline_fds="<<baseline.fds<<"\nbaseline_threads="<<baseline.threads<<'\n'
               <<"active_peak_sampled_rss_bytes="<<peak.rss_bytes<<"\nactive_peak_sampled_fds="<<peak_fds<<"\nactive_peak_sampled_threads="<<peak_threads<<"\nactive_peak_1s_cpu_percent="<<peak_cpu_pct<<'\n'
               <<"stopped_connected_rss_bytes="<<stopped.rss_bytes<<"\nstopped_connected_cpu_seconds="<<stopped.cpu_seconds<<"\nstopped_connected_fds="<<stopped.fds<<"\nstopped_connected_threads="<<stopped.threads<<'\n'
               <<"disconnected_rss_bytes="<<disconnected.rss_bytes<<"\ndisconnected_cpu_seconds="<<disconnected.cpu_seconds<<"\ndisconnected_fds="<<disconnected.fds<<"\ndisconnected_threads="<<disconnected.threads<<'\n'
               <<"final_rss_bytes="<<final.rss_bytes<<"\nfinal_cpu_seconds="<<final.cpu_seconds<<"\nfinal_fds="<<final.fds<<"\nfinal_threads="<<final.threads<<'\n'
               <<"sent="<<last.sent<<"\nack_timeouts="<<last.ack_timeouts<<"\ntransport_errors="<<last.transport_errors<<'\n'
               <<"fake_opens="<<resources.opens<<"\nfake_transports_destroyed="<<resources.destroyed_transports<<"\nfake_resources_after_disconnect="<<resources.active_transports+resources.active_leases<<'\n'
               <<"events_log_bytes="<<events_size<<"\nstream_csv_bytes="<<stream_size<<'\n';
        summary.close();
        if(!summary||last.sent==0||last.ack_timeouts!=0||last.transport_errors!=0||resources.opens!=1||resources.destroyed_transports!=1)
            throw std::runtime_error("resource probe completion invariant failed");
        alarm(0);
        std::cout<<"Resource probe completed ("<<duration_seconds<<" s, fake source/transport only): "<<(output/"summary.txt")<<'\n';
        return 0;
    }catch(const std::exception& e){alarm(0);std::cerr<<"Resource probe failed: "<<e.what()<<'\n';return 1;}
}
