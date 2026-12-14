#pragma once
// A test build's report of how the evaluation machine treats this process. With R212_ENV_PROBE=1 it runs after the output is
// complete and changes no delay. It prints to stderr. A log may not show stderr, so the main facts also go into what every
// log shows: peak memory, user CPU and system CPU, in steps far above their noise. Never part of a final package.
#ifndef R212_ENV_PROBE
#define R212_ENV_PROBE 0
#endif
#if R212_ENV_PROBE
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/statfs.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <x86intrin.h>
namespace pango::c100probe {
inline std::string read_text(const char* path) {
    std::ifstream file(path,std::ios::binary);
    if(!file)return "?";
    std::string text((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
    while(!text.empty()&&(text.back()=='\n'||text.back()==' '))text.pop_back();
    return text;
}
inline std::string field(const std::string& text,const std::string& key) {
    const auto at=text.find(key+":");
    if(at==std::string::npos)return "?";
    auto begin=at+key.size()+1U;
    while(begin<text.size()&&(text[begin]==' '||text[begin]=='\t'))++begin;
    return text.substr(begin,text.find('\n',begin)-begin);
}
inline long long field_number(const std::string& text,const std::string& key) {return std::atoll(field(text,key).c_str());}
inline double monotonic() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return double(t.tv_sec)+1e-9*double(t.tv_nsec);
}
inline void spin_plain(std::uint64_t n) {asm volatile("1: dec %0\n jnz 1b\n":"+r"(n)::"cc");}
inline void spin_mul128(std::uint64_t n) {asm volatile("1: vpmaddwd %%xmm1,%%xmm2,%%xmm3\n dec %0\n jnz 1b\n":"+r"(n)::"cc","xmm3");}
inline void spin_mul256(std::uint64_t n) {asm volatile("1: vpmaddwd %%ymm1,%%ymm2,%%ymm3\n dec %0\n jnz 1b\n vzeroupper\n":"+r"(n)::"cc","xmm3");}
inline void spin_mul512(std::uint64_t n) {asm volatile("1: vpmaddwd %%zmm1,%%zmm2,%%zmm3\n dec %0\n jnz 1b\n vzeroupper\n":"+r"(n)::"cc","xmm3");}
// Median iterations per time stamp tick. Each loop runs one iteration per cycle, so this is core clock over TSC clock.
template<class Spin> double rate(Spin spin) {
    spin(30000000U);    // Long enough to settle on a turbo level.
    double windows[33];
    for(auto& w:windows) {
        const auto a=__rdtsc();
        spin(2000000U);
        w=2000000.0/double(__rdtsc()-a);
    }
    std::nth_element(windows,windows+16,windows+33);
    return windows[16];
}
// Each store's address comes from the load before it. If loads may pass stores of unknown address, this runs about a load
// per cycle. If not, each load waits for the last store's address, that is for the last load.
inline double store_chain_ticks() {
    static volatile std::uint32_t indices[1024],sink[1024];
    for(unsigned i=0;i<1024U;++i)indices[i]=(i*37U)&1023U;
    double best=1e30;
    for(unsigned round=0;round<9U;++round) {
        const auto a=__rdtsc();
        for(std::uint32_t i=0;i<2000000U;++i)sink[indices[i&1023U]]=i;
        best=std::min(best,double(__rdtsc()-a)/2000000.0);
    }
    return best;
}
inline double cpu_seconds(bool system) {
    rusage r;
    getrusage(RUSAGE_SELF,&r);
    const auto& t=system?r.ru_stime:r.ru_utime;
    return double(t.tv_sec)+1e-6*double(t.tv_usec);
}
inline void burn_user(double seconds) {
    const double start=cpu_seconds(false);
    while(cpu_seconds(false)-start<seconds)spin_plain(3000000U);
}
inline void burn_system(double seconds) {
    const int zero=open("/dev/zero",O_RDONLY);
    if(zero<0)return;
    const std::size_t bytes=std::size_t(1)<<20U;
    auto* const buffer=static_cast<char*>(mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    const double start=cpu_seconds(true);
    while(buffer!=MAP_FAILED&&cpu_seconds(true)-start<seconds)if(read(zero,buffer,bytes)<=0)break;
    close(zero);
}
inline void report(const char* output) {
    std::cerr<<std::flush;
    const auto status=read_text("/proc/self/status");
    const auto smaps=read_text("/proc/self/smaps_rollup");
    const auto thp=read_text("/sys/kernel/mm/transparent_hugepage/enabled");
    utsname name{};
    uname(&name);
    struct statfs fs{};
    const int fs_error=statfs(output,&fs);
    const auto ssb=field(status,"Speculation_Store_Bypass");
    const long long rss=field_number(smaps,"Rss"),huge=field_number(smaps,"AnonHugePages");
    std::cerr<<"[env-probe] uname="<<name.release<<" | "<<name.version<<" | "<<name.machine<<'\n'
             <<"[env-probe] Seccomp="<<field(status,"Seccomp")<<" Seccomp_filters="<<field(status,"Seccomp_filters")
             <<" NoNewPrivs="<<field(status,"NoNewPrivs")<<" Speculation_Store_Bypass="<<ssb
             <<" SpeculationIndirectBranch="<<field(status,"SpeculationIndirectBranch")<<'\n'
             <<"[env-probe] Cpus_allowed_list="<<field(status,"Cpus_allowed_list")<<" Mems_allowed_list="<<field(status,"Mems_allowed_list")
             <<" VmHWM="<<field(status,"VmHWM")<<" VmRSS="<<field(status,"VmRSS")
             <<" voluntary="<<field(status,"voluntary_ctxt_switches")<<" nonvoluntary="<<field(status,"nonvoluntary_ctxt_switches")<<'\n'
             <<"[env-probe] thp_enabled="<<thp<<" thp_defrag="<<read_text("/sys/kernel/mm/transparent_hugepage/defrag")
             <<" smaps_Rss_kB="<<rss<<" smaps_AnonHugePages_kB="<<huge<<'\n'
             <<"[env-probe] vuln_ssb="<<read_text("/sys/devices/system/cpu/vulnerabilities/spec_store_bypass")
             <<" | vuln_v2="<<read_text("/sys/devices/system/cpu/vulnerabilities/spectre_v2")
             <<" | vuln_mds="<<read_text("/sys/devices/system/cpu/vulnerabilities/mds")<<'\n'
             <<"[env-probe] cmdline="<<read_text("/proc/cmdline")<<'\n'
             <<"[env-probe] output_fs_type=0x"<<std::hex<<(fs_error?0UL:(unsigned long)fs.f_type)<<std::dec<<" cgroup="<<read_text("/proc/self/cgroup")<<'\n'
             <<"[env-probe] memory_max="<<read_text("/sys/fs/cgroup/memory.max")<<" memory_limit_v1="<<read_text("/sys/fs/cgroup/memory/memory.limit_in_bytes")
             <<" MemTotal="<<field(read_text("/proc/meminfo"),"MemTotal")<<'\n';
    // The clocks: time stamp ticks per second, then each loop's core clock.
    const double t0=monotonic();
    const auto c0=__rdtsc();
    spin_plain(100000000U);
    const double tsc_hz=double(__rdtsc()-c0)/(monotonic()-t0);
    const double plain=rate(spin_plain),mul128=rate(spin_mul128),mul256=rate(spin_mul256);
    const double mul512=__builtin_cpu_supports("avx512bw")?rate(spin_mul512):0.0;
    const double after=rate(spin_plain),chain=store_chain_ticks();
    const double ghz=tsc_hz*1e-9;
    std::cerr<<"[env-probe] tsc_ghz="<<ghz<<" plain_ghz="<<plain*ghz<<" mul128_ghz="<<mul128*ghz<<" mul256_ghz="<<mul256*ghz
             <<" mul512_ghz="<<mul512*ghz<<" plain_again_ghz="<<after*ghz<<" store_chain_cycles="<<chain*plain<<std::endl;
    // Peak memory: (Speculation_Store_Bypass code + 6*huge page setting + 4) steps of 4 MiB above the normal peak.
    const unsigned ssb_code=ssb=="not vulnerable"?0U:ssb=="thread vulnerable"?1U:ssb=="thread mitigated"?2U:
                            ssb=="thread force mitigated"?3U:ssb=="globally mitigated"?4U:5U;
    const unsigned thp_code=thp.find("[always]")!=std::string::npos?0U:thp.find("[madvise]")!=std::string::npos?1U:thp.find("[never]")!=std::string::npos?2U:3U;
    const unsigned memory_steps=ssb_code+6U*thp_code+4U;
    // User CPU: (share of memory on huge pages + 4*clock lost to 256-bit multiplies) steps of 0.25 s.
    const unsigned huge_code=!rss?3U:huge*10>=rss*9?0U:huge*2>=rss?1U:huge*10>=rss?2U:3U;
    const double lost=(plain-mul256)*ghz;
    const unsigned lost_code=lost<0.1?0U:lost<0.3?1U:lost<0.6?2U:3U;
    const unsigned user_steps=huge_code+4U*lost_code;
    // System CPU: (store chain slow + 2*kernel from 5.16) steps of 0.3 s.
    int major=0,minor=0;
    std::sscanf(name.release,"%d.%d",&major,&minor);
    const unsigned system_steps=unsigned(chain*plain>=2.5)+2U*unsigned(major>5||(major==5&&minor>=16));
    std::cerr<<"[env-probe] memory_steps="<<memory_steps<<" user_steps="<<user_steps<<" system_steps="<<system_steps<<std::endl;
    burn_user(0.25*user_steps);
    burn_system(0.3*system_steps);
    const std::size_t step=std::size_t(4)<<20U;
    const long long gap_kb=std::max(0LL,field_number(status,"VmHWM")-field_number(read_text("/proc/self/status"),"VmRSS"));
    const std::size_t extra=std::size_t(gap_kb)*1024U+step*memory_steps;
    auto* const block=static_cast<char*>(mmap(nullptr,extra,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    if(block!=MAP_FAILED) {
        (void)madvise(block,extra,MADV_NOHUGEPAGE);
        for(std::size_t at=0;at<extra;at+=4096U)block[at]=1;
        munmap(block,extra);
    }
    std::cerr<<"[env-probe] VmHWM_after="<<field(read_text("/proc/self/status"),"VmHWM")<<std::endl;
}
}
#endif
