#pragma once
// Full-coverage diagnostic bookkeeping; no clocks, allocations or query IO.
#ifndef R212_DISTRIBUTION_COUNTS
#define R212_DISTRIBUTION_COUNTS 0
#endif
#ifndef R212_DIAG_BYPASS_R137
#define R212_DIAG_BYPASS_R137 0
#endif
#ifndef R212_DIAG_BYPASS_ROW2
#define R212_DIAG_BYPASS_ROW2 0
#endif
static_assert(R212_DISTRIBUTION_COUNTS==0 || R212_DISTRIBUTION_COUNTS==1,"count switch");
#ifndef R212_R137_STAGE
#define R212_R137_STAGE 0
#endif
static_assert(R212_R137_STAGE>=0 && R212_R137_STAGE<=3,"R137 diagnostic stage");
#include <cstdint>
#if R212_DISTRIBUTION_COUNTS
#include <array>
#include <iostream>
namespace distribution_diag {
using U=std::uint64_t;
struct R137 {
 U calls=0,bypassed=0,eligible=0,out_of_domain=0,no_mask=0,no_span=0,multiple_blocks=0;
 U source_empty=0,target_empty=0,endpoint_empty=0,enumerated=0,nf_zero=0,nl_zero=0;
 U source_entries=0,target_entries=0,nf=0,nl=0,nf_left=0,nf_right=0,nl_left=0,nl_right=0;
 U pair_slots=0,same_side_pairs=0,no_same_side=0,success=0,nonfinite=0;
 U parse_bypassed=0,combination_bypassed=0,actual_pair_slots=0,actual_core_calls=0;
 std::array<U,33> nf_hist{};std::array<U,41> nl_hist{};std::array<U,7> pair_hist{};
};
struct Effect {U attempts=0,returned=0,changed=0,same=0,decreased=0,increased=0,total_decrease=0;};
inline R137 r137[2];inline Effect effect[2];
inline U single_cut=0,single_early=0,single_early_equal=0;
inline unsigned pair_bin(unsigned n){return n==0?0:n<=4?1:n<=16?2:n<=64?3:n<=256?4:n<=1024?5:6;}
inline void effect_count(unsigned c,bool returned,std::uint32_t before,std::uint32_t after){
 auto&e=effect[c];++e.attempts;e.returned+=returned;e.changed+=after!=before;e.same+=after==before;
 e.decreased+=after<before;e.increased+=after>before;if(after<before)e.total_decrease+=before-after;
}
inline bool valid_r137(){
 if(single_cut!=single_early+r137[0].calls||single_early_equal>single_early)return false;
 for(unsigned c=0;c<2;++c){const auto&r=r137[c];const auto&e=effect[c];
  U nf_rows=0,nl_rows=0,pair_rows=0;for(auto n:r.nf_hist)nf_rows+=n;for(auto n:r.nl_hist)nl_rows+=n;for(auto n:r.pair_hist)pair_rows+=n;
  if(r.calls!=r.bypassed+r.eligible+r.out_of_domain+r.no_mask+r.no_span+r.multiple_blocks||
     r.eligible!=r.endpoint_empty+r.enumerated+r.parse_bypassed||r.enumerated!=r.success+r.nonfinite+r.combination_bypassed||
     nf_rows!=r.enumerated||nl_rows!=r.enumerated||pair_rows!=r.enumerated||
     r.nf!=r.nf_left+r.nf_right||r.nl!=r.nl_left+r.nl_right||r.same_side_pairs>r.pair_slots||
     r.actual_pair_slots>r.pair_slots||r.actual_core_calls>r.same_side_pairs||
     (R212_R137_STAGE==0 && (r.actual_pair_slots!=r.pair_slots||r.actual_core_calls!=r.same_side_pairs||r.parse_bypassed||r.combination_bypassed))||
     (R212_R137_STAGE==1 && (r.actual_pair_slots||r.actual_core_calls||r.parse_bypassed||r.combination_bypassed!=r.enumerated))||
     (R212_R137_STAGE>=2 && (r.actual_pair_slots||r.actual_core_calls||r.enumerated||r.combination_bypassed))||
     (R212_R137_STAGE==3 && r.bypassed!=r.calls)||
     e.attempts!=r.calls||e.returned!=r.success||e.attempts!=e.changed+e.same||e.changed!=e.decreased+e.increased)return false;
 }
 return true;
}
inline void report_r137(){
 std::cerr<<"[distribution-single-cut] eligible="<<single_cut<<" lower_ge_B_early="<<single_early<<" lower_eq_B_early="<<single_early_equal<<'\n';
 for(unsigned c=0;c<2;++c){const auto&r=r137[c];const auto&e=effect[c];
 std::cerr<<"[distribution-r137] context="<<c<<" r137_stage="<<R212_R137_STAGE<<" calls="<<r.calls<<" bypassed="<<r.bypassed
 <<" eligible="<<r.eligible<<" out_of_domain="<<r.out_of_domain<<" no_mask="<<r.no_mask<<" no_span="<<r.no_span<<" multiple_blocks="<<r.multiple_blocks
 <<" source_empty="<<r.source_empty<<" target_empty="<<r.target_empty<<" endpoint_empty="<<r.endpoint_empty<<" enumerated="<<r.enumerated<<" nf_zero="<<r.nf_zero<<" nl_zero="<<r.nl_zero
 <<" source_entries="<<r.source_entries<<" target_entries="<<r.target_entries<<" nf="<<r.nf<<" nl="<<r.nl
 <<" nf_left="<<r.nf_left<<" nf_right="<<r.nf_right<<" nl_left="<<r.nl_left<<" nl_right="<<r.nl_right
 <<" pair_slots="<<r.pair_slots<<" same_side_pairs="<<r.same_side_pairs<<" potential_same_side_pairs="<<r.same_side_pairs
 <<" actual_pair_slots="<<r.actual_pair_slots<<" core_calls="<<r.actual_core_calls<<" no_same_side="<<r.no_same_side
 <<" parse_bypassed="<<r.parse_bypassed<<" combination_bypassed="<<r.combination_bypassed
 <<" success="<<r.success<<" nonfinite="<<r.nonfinite<<" effect_attempts="<<e.attempts<<" effect_returned="<<e.returned<<" P_changed="<<e.changed<<" P_same="<<e.same
 <<" P_decreased="<<e.decreased<<" P_increased="<<e.increased<<" total_P_decrease="<<e.total_decrease<<" all_calls=1 sampled=0\n";
 for(unsigned k=0;k<r.nf_hist.size();++k)std::cerr<<"[distribution-r137-nf] context="<<c<<" nf="<<k<<" rows="<<r.nf_hist[k]<<'\n';
 for(unsigned k=0;k<r.nl_hist.size();++k)std::cerr<<"[distribution-r137-nl] context="<<c<<" nl="<<k<<" rows="<<r.nl_hist[k]<<'\n';
 for(unsigned k=0;k<r.pair_hist.size();++k)std::cerr<<"[distribution-r137-pairs] context="<<c<<" bin="<<k<<" rows="<<r.pair_hist[k]<<'\n';
 }
}
}
#endif
