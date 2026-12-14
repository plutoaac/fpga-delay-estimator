#pragma once
#include "physical_row2_unary_api.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>
#include <cerrno>
#include <set>
#include <tuple>
#include <vector>
#if defined(__linux__)
#include <sys/mman.h>
#endif
namespace row2_capsule {
// Private copy of the existing C100 default-init allocator semantics. The
// Half objects exist after resize(); the complete ABSENT fill must precede
// every min-reduce read. Default initialisation is not that required fill.
// No kernel header or second cost owner is introduced into this TU.
template<class T>struct FullRow2DefaultInitAllocator:std::allocator<T>{
    template<class U>struct rebind{using other=FullRow2DefaultInitAllocator<U>;};
    FullRow2DefaultInitAllocator()=default;
    template<class U>FullRow2DefaultInitAllocator(const FullRow2DefaultInitAllocator<U>&)noexcept{}
    template<class U>void construct(U*p)noexcept(std::is_nothrow_default_constructible<U>::value){::new(static_cast<void*>(p))U;}
    template<class U,class...A>void construct(U*p,A&&...a){::new(static_cast<void*>(p))U(std::forward<A>(a)...);}
};
inline void full_row2_hint_cache_pages(void*data,std::size_t bytes){
    constexpr std::size_t huge=std::size_t(1)<<21;
    const auto address=reinterpret_cast<std::uintptr_t>(data);
    // Same inward 2MiB alignment as c100_hint_huge_pages. Offset arithmetic
    // avoids rounding the allocation end past uintptr_t or allocator bounds.
    const std::size_t begin=(huge-(address&(huge-1)))&(huge-1);
    const std::size_t length=bytes>begin?((bytes-begin)/huge)*huge:0;
    const bool disabled=std::getenv("C100_NO_HUGEPAGE")!=nullptr;
    bool supported=false,requested=false;int rc=0,error=0;
#if defined(__linux__) && defined(MADV_HUGEPAGE)
    supported=true;
    if(length&&!disabled){requested=true;
        rc=::madvise(static_cast<unsigned char*>(data)+begin,length,MADV_HUGEPAGE);
        if(rc!=0)error=errno;
    }
#endif
    std::cerr<<"[full-row2-cache-pages] payload_bytes="<<bytes<<" default_init_elements=1 supported="<<supported
             <<" disabled_by_presence="<<disabled<<" inner_alignment_bytes="<<huge<<" eligible_begin_offset_bytes="<<begin
             <<" eligible_end_offset_bytes="<<(length?begin+length:begin)<<" eligible_bytes="<<length
             <<" requested="<<requested<<" request_bytes="<<(requested?length:0)<<" rc=";
    if(requested)std::cerr<<rc;else std::cerr<<"not_requested";
    std::cerr<<" os_errno="<<error<<" before_full_ABSENT_fill=1 thp_allocation_verified=0\n";
}

class PrefixUnary {
    using Half=std::uint16_t;using Signature=std::array<Half,40>;
    static constexpr Half ABSENT=65535;
    const Capsule&row_;
    std::vector<Half,FullRow2DefaultInitAllocator<Half>> joined_;
    std::vector<Half> source_class_,suffix_;
    std::array<unsigned char,P>source_{};
    std::array<std::int16_t,P>target_index_{};
    std::array<std::int16_t,H>m_index_{};
    std::array<std::array<unsigned char,40>,2>lane_of_rank_{};
    std::array<U,2>classes_{};
    std::array<std::size_t,2>plane_{};
    bool verify_=false,scalar_=false;
    double build_cpu_=0;
    D offers_=0,K_reads_=0;
    U max_suffix_=0,max_residual_=0;
    static std::size_t vector_index(U slot,U spine,U port,U d){return (((std::size_t(slot)*2+spine)*P+port)*2+d);}
    std::size_t suffix_index(U slot,U spine,U port,U d)const{
        return (((std::size_t(slot)*2+spine)*288+U(target_index_[port]))*2+d)*40;
    }
    static bool gate(U sy,U ty){U lo=std::min(sy,ty),hi=std::max(sy,ty);
        return (lo<100&&hi>149)||(lo<200&&hi>249)||(lo<300&&hi>349)||(lo<400&&hi>449);}
public:
    // Must be called only after Capsule(build_from_r212(...)) has returned:
    // its temporary RowEndpoint and public metadata are then already destroyed.
    template<class Architecture>PrefixUnary(const Architecture&a,const Capsule&row):row_(row){
        const double started=cpu();verify_=std::getenv("R212_FULL_ROW2_VERIFY")!=nullptr;
        scalar_=std::getenv("R212_FULL_ROW2_SCALAR")!=nullptr;
        if(verify_)pango::full_row2::value_kernel_selfcheck();
#if R212_HARD10_TRUE_INTERVAL_LIFT
        if(verify_)pango::full_row2::interval_rule_selfcheck();
#endif
        target_index_.fill(-1);m_index_.fill(-1);U ns=0,nt=0;
        for(U p=0;p<P;++p){source_[p]=a.is_search_state_port(std::uint16_t(p));
            if(source_[p])++ns;else target_index_[p]=std::int16_t(nt++);}
        need(ns==208&&nt==288,"full unary frozen source/target roles");
        std::vector<U>representative(row_.endpoint_slots(),BAD),ys;
        for(U y=0;y<H;++y){bool present=false;for(U x=76;x<=89;++x){U cell=y*W+x;
            if(!a.cell_exists(cell))continue;present=true;U k=row_.endpoint_slot(cell,0);
            need(k<representative.size(),"full endpoint slot");if(representative[k]==BAD)representative[k]=cell;}
            if(present)ys.push_back(y);}
        need(representative.size()==28,"complete28 physical slots");for(U c:representative)need(c!=BAD,"every slot represented");
        std::set<U>ms;for(U sy:ys)for(U ty:ys)if(gate(sy,ty))ms.insert(sy<ty?ty-sy:sy-ty);
        need(ms.size()==396&&*ms.begin()==51&&*ms.rbegin()==449,"whole public gate m domain");
        U mi=0;for(U m:ms)m_index_[m]=std::int16_t(mi++);
        source_class_.assign(55552,ABSENT);
        suffix_.assign(std::size_t(28)*2*288*2*40,ABSENT);
        std::array<std::map<Signature,Half>,2>books;
        std::array<std::vector<Signature>,2>representatives;
        representatives[0].reserve(2472);representatives[1].reserve(2468);
        D source_vectors=0,empty_sources=0,suffix_vectors=0;
        for(U k=0;k<28;++k)for(U s=0;s<2;++s)for(U p=0;p<P;++p)for(U d=0;d<2;++d){
            const auto*values=row_.endpoint_vector(representative[k],p,s,d);
            const U minimum=row_.endpoint_min(representative[k],p,s,d);U check=COST_INF;
            for(U w=0;w<40;++w)check=std::min(check,values[w]);need(check==minimum,"old complete40 minimum");
            if(!source_[p]){++suffix_vectors;auto*out=suffix_.data()+suffix_index(k,s,p,d);
                for(U w=0;w<40;++w)if(values[w]!=COST_INF){
                    need(D(values[w])+592U<65535U,"finite Q+unary delta fits unsigned16");
                    out[w]=Half(values[w]);max_suffix_=std::max(max_suffix_,values[w]);}
                continue;
            }
            ++source_vectors;if(minimum==COST_INF){++empty_sources;continue;}
            Signature key{};bool zero=false;
            for(U v=0;v<40;++v){if(values[v]==COST_INF)key[v]=ABSENT;
                else{U r=values[v]-minimum;need(r<=460U&&D(r)+minimum==values[v],"exact prefix normalization");
                    key[v]=Half(r);zero=zero||r==0;max_residual_=std::max(max_residual_,r);}}
            need(zero&&representatives[d].size()<ABSENT,"nonempty class has zero residual");
            auto inserted=books[d].emplace(key,Half(representatives[d].size()));
            if(inserted.second)representatives[d].push_back(key);
            need(representatives[d][inserted.first->second]==key,"all40 class signature including INF");
            source_class_[vector_index(k,s,p,d)]=inserted.first->second;
        }
        need(source_vectors==23296&&empty_sources==4480&&suffix_vectors==32256,"complete public endpoint reconstruction");
        need(representatives[0].size()==2472&&representatives[1].size()==2468,"complete prefix codebook counts");
        std::array<std::array<U,40>,2>rank{};
        for(U d=0;d<2;++d){classes_[d]=U(representatives[d].size());std::map<Signature,Half>().swap(books[d]);
            std::array<std::pair<U,U>,40>order{};for(U v=0;v<40;++v)order[v]={row_.first_port(d,v),v};
            std::sort(order.begin(),order.end());for(U r=0;r<40;++r){if(r)need(order[r-1].first<order[r].first,"canonical first ports unique");
                rank[d][order[r].second]=r;lane_of_rank_[d][r]=std::uint8_t(order[r].second);}}
        plane_[1]=std::size_t(classes_[0])*396*40;
        joined_.resize(std::size_t(classes_[0]+classes_[1])*396*40);
        need(D(joined_.capacity())*2==156499200,"one exact-size full unary owner");
        // Request only owned interior pages before first touch. Unlike the
        // streamed target cache, this min-reduce reads its initial ABSENT values.
        full_row2_hint_cache_pages(joined_.data(),sizeof(Half)*joined_.size());
        std::fill(joined_.begin(),joined_.end(),ABSENT); // complete mandatory initialisation
        for(U d=0;d<2;++d)for(U m:ms){const U b=row_.group_middle_min(d,m);U bcheck=COST_INF;
            std::array<Half,1600>packed{};
            for(U v=0;v<40;++v){need(row_.first_span(d,v)<=m,"whole gate consumes every first span once");
                for(U w=0;w<40;++w){const U t=row_.middle(d,v,m-row_.first_span(d,v),w);++K_reads_;
                    need(t!=COST_INF&&t>=b&&t-b<=592,"complete finite K-b bound");bcheck=std::min(bcheck,t);
                    packed[v*40+w]=Half(((t-b)<<6)|rank[d][v]);}}
            need(bcheck==b,"exact old group minimum");
            for(U c=0;c<classes_[d];++c){const auto&r=representatives[d][c];
                auto*out=joined_.data()+plane_[d]+(std::size_t(m_index_[m])*classes_[d]+c)*40;
                for(U v=0;v<40;++v)if(r[v]!=ABSENT){const U shifted=U(r[v])<<6;
                    for(U w=0;w<40;++w)out[w]=std::min(out[w],Half(std::min(U(packed[v*40+w])+shifted,U(65535))));
                    offers_+=40;}
                for(U w=0;w<40;++w)need(out[w]!=ABSENT&&(out[w]>>6)<=592&&(out[w]&63U)<40,"complete packed cost/witness range");
            }
        }
        build_cpu_=cpu()-started;
        std::cerr<<"[full-row2-unary-startup] table_bytes="<<2U*joined_.size()<<" table_capacity_bytes="<<2U*joined_.capacity()
            <<" classes0="<<classes_[0]<<" classes1="<<classes_[1]<<" legal_m=396 source_vectors="<<source_vectors
            <<" class_map_bytes="<<2U*source_class_.size()<<" suffix16_bytes="<<2U*suffix_.size()
            <<" maximum_suffix="<<max_suffix_<<" maximum_prefix_residual="<<max_residual_
            <<" original_T_build_reads="<<K_reads_<<" small_slice_offers="<<offers_<<" added_constructor_cpu="<<build_cpu_
            <<" extra_sssp=0 original_P_Q_T_retained=1 single_unary_owner=1 verify="<<verify_<<" value_kernel_selfcheck="<<verify_<<" scalar="<<scalar_
            <<" prepared_bytes="<<sizeof(pango::full_row2::Prepared)<<" heap_bytes="<<heap_bytes()<<'\n';
    }
    D heap_bytes()const{return 2U*D(joined_.capacity()+source_class_.capacity()+suffix_.capacity());}
    pango::full_row2::Prepared prepare(pango::full_row2::Key key)const{
        need(key.source_cell<PC&&key.target_cell<PC&&key.source_port<P&&key.target_port<P&&
             source_[key.source_port]&&!source_[key.target_port]&&key.F<COST_INF,"full unary normalized endpoint roles/F");
        U sy=key.source_cell/W,ty=key.target_cell/W,d=sy<ty?0U:1U,m=sy<ty?ty-sy:sy-ty;
        need(m>0&&m<H&&gate(sy,ty)&&m_index_[m]>=0,"full unary complete strict gate domain");
        U ps=row_.endpoint_slot(key.source_cell,key.source_port),qs=row_.endpoint_slot(key.target_cell,key.target_port);
        pango::full_row2::Prepared p{};p.key=key;p.direction=std::uint8_t(d);p.verify=verify_;p.scalar=scalar_;
        const U b=row_.group_middle_min(d,m);
        for(U s=0;s<2;++s){const U pm=row_.endpoint_min(key.source_cell,key.source_port,s,d),qm=row_.endpoint_min(key.target_cell,key.target_port,s,d);
            const Half c=source_class_[vector_index(ps,s,key.source_port,d)];
            need((pm==COST_INF)==(c==ABSENT),"prefix class absence is exact");
            if(c==ABSENT||qm==COST_INF)continue;need(c<classes_[d]&&b!=COST_INF,"finite unary row");
            auto&v=p.column[s];v.joined=joined_.data()+plane_[d]+(std::size_t(m_index_[m])*classes_[d]+c)*40;
            v.suffix=suffix_.data()+suffix_index(qs,s,key.target_port,d);v.base=D(key.F)+row_.line(s,sy,ty)+pm+b;v.suffix_min=qm;
            __builtin_prefetch(v.joined,0,1);__builtin_prefetch(v.joined+32,0,1);
            __builtin_prefetch(v.suffix,0,1);__builtin_prefetch(v.suffix+32,0,1);
        }
        return p;
    }
    FullResult choice(const pango::full_row2::Prepared&p,U threshold)const{
        FullResult r;U best_s=0,best_v=0,best_w=0;const U d=p.direction;
        for(U s=0;s<2;++s){const auto&c=p.column[s];if(!c.joined)continue;
            for(U w=0;w<40;++w)if(c.suffix[w]!=ABSENT){U word=c.joined[w],v=lane_of_rank_[d][word&63U];
                const D cost=c.base+(word>>6)+c.suffix[w];if(cost>=threshold)continue;
                const auto key=std::make_tuple(cost,U(s?90:75),row_.first_port(d,v),row_.last_port(d,w));
                const auto old=std::make_tuple(D(r.choice.cost),r.choice.spine,r.choice.first,r.choice.last);
                if(!r.has_U||key<old){r.has_U=true;r.choice.cost=U(cost);r.choice.spine=s?90:75;
                    r.choice.first=row_.first_port(d,v);r.choice.last=row_.last_port(d,w);best_s=s;best_v=v;best_w=w;}
            }
        }
        if(r.has_U){const auto&k=p.key;const U sy=k.source_cell/W,ty=k.target_cell/W,m=sy<ty?ty-sy:sy-ty;
            auto&c=r.choice;c.prefix=row_.endpoint_cost(k.source_cell,k.source_port,best_s,d,best_v);
            c.middle=row_.middle(d,best_v,m-row_.first_span(d,best_v),best_w);
            c.line=row_.line(best_s,sy,ty);c.suffix=row_.endpoint_cost(k.target_cell,k.target_port,best_s,d,best_w);
            need(D(k.F)+c.prefix+c.middle+c.line+c.suffix==c.cost,"complete original Choice decomposition");}
        return r;
    }
};
}
