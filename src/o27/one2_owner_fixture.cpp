// Lifecycle-only fixture for the actual RowCap implementation. No model/Gold.
#include "r212_final_one2_mode.hpp"
#include "fast43_rowcap.hpp"
#include "pango_graph.hpp"
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <tuple>
#if !FAST_MM45_CAPSULE
#error "Fixture requires FAST_MM45_CAPSULE=1"
#endif
namespace {
void need(bool yes,const char*message){if(!yes)throw std::runtime_error(message);}
template<class F>void rejects(F&&f){bool rejected=false;try{f();}catch(const std::runtime_error&){rejected=true;}need(rejected,"pending/identity misuse must reject");}
auto key(const pango::fast43::PairDescriptorResult&v){return std::make_tuple(v.present,v.phi,v.J,v.first,v.last,v.source_arc,v.middle,v.target_arc,v.span,v.remaining,v.source_options,v.target_options,v.eligible_sources,v.T_reads);}
auto key(const pango::fast43::RowCapResult&v){return std::make_tuple(v.output,v.cap,v.spine,v.first,v.last,v.prefix,v.middle,v.line,v.suffix,v.improved);}
unsigned number(const char*s){std::size_t n=0;const auto v=std::stoul(s,&n);need(s[n]=='\0'&&v<=0xffffffffUL,"fixture unsigned argument");return unsigned(v);}
}
int main(int argc,char**argv)try{
    need(argc==7,"usage: fixture ARCH scell sport tcell tport F");
    const unsigned sc=number(argv[2]),sp=number(argv[3]),tc=number(argv[4]),tp=number(argv[5]),F=number(argv[6]);
    const pango::Architecture arch(argv[1],false);
    {
        pango::fast43::RowCap cap(arch);
        const bool eager=!R212_OMIT_FINAL_ONE2;
        need(cap.one2_tables_built()==eager,"initial owner mode");
        const auto before=cap.apply(sc,sp,tc,tp,F,0xfffffffeU);
        const auto descriptor=cap.describe_pair(sp,tp,sc/120,tc/120,F,true);
        cap.verify_pair(arch,sp,tp,sc/120,tc/120,F,descriptor);
        cap.report(); // omitted-stage lifecycle must close without any One2 use
        rejects([&]{(void)cap.apply_one2(sc,sp,tc,tp,F,before.output);});
        need(cap.one2_tables_built()==eager,"bad consume cannot allocate");
        cap.prepare_capsule_one2(sc,sp,tc,tp,F);
        need(cap.one2_tables_built()==eager,"prepare is still metadata only");
        rejects([&]{cap.prepare_capsule_one2(sc,sp,tc,tp,F);});
        rejects([&]{cap.report();});
        rejects([&]{(void)cap.apply_one2(sc,sp,tc,tp,F^1U,before.output);});
        need(cap.one2_tables_built()==eager,"mismatched row cannot allocate");
        const auto first=cap.apply_one2(sc,sp,tc,tp,F,before.output);
        need(cap.one2_tables_built()&&first<=before.output,"first explicit call creates real owner");
        rejects([&]{(void)cap.apply_one2(sc,sp,tc,tp,F,before.output);});
        need(key(before)==key(cap.apply(sc,sp,tc,tp,F,0xfffffffeU)),"Row2 stable across One2 construction");
        need(key(descriptor)==key(cap.describe_pair(sp,tp,sc/120,tc/120,F,true)),"Descriptor stable across One2 construction");
        cap.prepare_capsule_one2(sc,sp,tc,tp,F);
        const auto second=cap.apply_one2(sc,sp,tc,tp,F,before.output);
        need(first==second,"reused owner yields same physical cap");
        cap.report();
        std::cout<<"fixture_output="<<first<<" row2_output="<<before.output<<" omit_mode="<<R212_OMIT_FINAL_ONE2<<" explicit_calls=2\n";
    } // actual lazy owner is destroyed before the borrowed Context/Capsule
    std::cout<<"lifecycle_complete=1\n";
    return 0;
}catch(const std::exception&e){std::cerr<<"One2 lifecycle fixture failed: "<<e.what()<<'\n';return 2;}
