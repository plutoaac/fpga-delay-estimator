#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <set>
#include <tuple>
#include <vector>
namespace row2_capsule {
class TargetMinUnary {
    using Half=std::uint16_t;using Signature=std::array<Half,40>;
    static constexpr Half ABSENT=65535;
    const Capsule&row_;
    std::vector<std::uint8_t>cost_;
    std::vector<Half>source_class_;
    std::array<unsigned char,P>source_{};
    std::array<std::int16_t,H>m_index_{};
    std::array<std::array<unsigned char,40>,2>column_{};
    std::array<std::vector<unsigned char>,2>lanes_;
    std::array<U,2>classes_{};
    std::array<std::size_t,2>plane_{};
    bool verify_=false;
    mutable D calls_=0,reads_=0,pruned_=0,missing_=0,verified_=0,QA_T_reads_=0,QA_cheap_T_reads_=0;
#if R212_HARD10_TARGET_MIN_PREPARED
    mutable D prepared_calls_=0,address_hints_=0,prepared_verified_=0;
#endif
    static std::size_t vi(U slot,U s,U p,U d){return (((std::size_t(slot)*2+s)*P+p)*2+d);}
    static bool gate(U sy,U ty){U lo=std::min(sy,ty),hi=std::max(sy,ty);
        return (lo<100&&hi>149)||(lo<200&&hi>249)||(lo<300&&hi>349)||(lo<400&&hi>449);}
    struct Context{U slot,d,m,sy,ty,target_slot;};
    Context context(const Query&q)const{
        need(q.source_cell<PC&&q.target_cell<PC&&q.source_port<P&&q.target_port<P&&source_[q.source_port]&&
             !source_[q.target_port]&&q.F<COST_INF,"target-min normalized roles/F");
        U sy=q.source_cell/W,ty=q.target_cell/W,m=sy<ty?ty-sy:sy-ty;
        need(m>0&&m<H&&gate(sy,ty)&&m_index_[m]>=0,"target-min complete public gate m");
        const U slot=row_.endpoint_slot(q.source_cell,q.source_port);
        const U ts=row_.endpoint_slot(q.target_cell,q.target_port);
        return {slot,sy<ty?0U:1U,m,sy,ty,ts};
    }
    static void pack4(std::uint8_t*out,const Half*v){
        const D bits=D(v[0])|(D(v[1])<<10)|(D(v[2])<<20)|(D(v[3])<<30);
        for(U j=0;j<5;++j)out[j]=std::uint8_t(bits>>(8*j));
    }
    static U read10(const std::uint8_t*p,std::size_t element){
        const std::size_t bit=element*10,byte=bit>>3;const U shift=U(bit&7U);
        // shift is0/2/4/6. Exactly two real bytes; no u32 overread/alias.
        return ((U(p[byte])|(U(p[byte+1])<<8))>>shift)&1023U;
    }
    static void codec_selfcheck(){
        for(U mask=0;mask<16;++mask){std::array<std::uint8_t,7>b{};b[0]=0xA5;b[6]=0x5A;
            Half v[4];for(U i=0;i<4;++i)v[i]=(mask&(1U<<i))?592:0;pack4(b.data()+1,v);
            need(b[0]==0xA5&&b[6]==0x5A,"target-min pack5 canaries");
            for(U i=0;i<4;++i)need(read10(b.data()+1,i)==v[i],"target-min all four bit phases and range ends");}
    }
public:
    template<class Architecture>TargetMinUnary(const Architecture&a,const Capsule&row):row_(row){
        const double started=cpu();verify_=std::getenv("R212_TARGET_MIN_VERIFY")!=nullptr;codec_selfcheck();
        m_index_.fill(-1);for(auto&v:column_)v.fill(255);U ns=0,nt=0;
        for(U p=0;p<P;++p){source_[p]=a.is_search_state_port(std::uint16_t(p));source_[p]?++ns:++nt;}
        need(ns==208&&nt==288,"target-min complete port roles");
        std::vector<U>rep(row_.endpoint_slots(),BAD),ys;
        for(U y=0;y<H;++y){bool present=false;for(U x=76;x<=89;++x)if(a.cell_exists(y*W+x)){
            present=true;U slot=row_.endpoint_slot(y*W+x,0);need(slot<rep.size(),"target-min slot extent");if(rep[slot]==BAD)rep[slot]=y*W+x;}
            if(present)ys.push_back(y);}
        need(rep.size()==28,"complete28 slots");for(U c:rep)need(c!=BAD,"each public slot represented");
        std::set<U>ms;for(U sy:ys)for(U ty:ys)if(gate(sy,ty))ms.insert(sy<ty?ty-sy:sy-ty);
        need(ms.size()==396&&*ms.begin()==51&&*ms.rbegin()==449,"complete396 public m");U mi=0;for(U m:ms)m_index_[m]=std::int16_t(mi++);
        source_class_.assign(55552,ABSENT);
        std::array<std::map<Signature,Half>,2>book;std::array<std::vector<Signature>,2>sig;
        sig[0].reserve(2472);sig[1].reserve(2468);std::array<D,2>masks{};D targets=0,empty_targets=0,sources=0,empty_sources=0;
        for(U k=0;k<28;++k)for(U s=0;s<2;++s)for(U p=0;p<P;++p)for(U d=0;d<2;++d){
            const auto*v=row_.endpoint_vector(rep[k],p,s,d);U minimum=COST_INF,wstar=255;
            for(U w=0;w<40;++w)if(v[w]<minimum){minimum=v[w];wstar=w;}
            need(minimum==row_.endpoint_min(rep[k],p,s,d),"original complete-vector minimum");
            if(!source_[p]){++targets;empty_targets+=wstar==255;
                need(wstar==row_.endpoint_argmin(rep[k],p,s,d),"actual private Q argmin has original strict tie");
                if(wstar!=255)masks[d]|=D(1)<<wstar;continue;}
            ++sources;if(minimum==COST_INF){++empty_sources;continue;}Signature key{};bool zero=false;
            for(U w=0;w<40;++w){if(v[w]==COST_INF)key[w]=ABSENT;
                else{U r=v[w]-minimum;need(r<=460&&D(r)+minimum==v[w],"full exact prefix class");key[w]=Half(r);zero=zero||r==0;}}
            need(zero&&sig[d].size()<ABSENT,"nonempty prefix zero residual");auto it=book[d].emplace(key,Half(sig[d].size()));
            if(it.second)sig[d].push_back(key);need(sig[d][it.first->second]==key,"complete attached-lane class equality");
            source_class_[vi(k,s,p,d)]=it.first->second;
        }
        need(targets==32256&&empty_targets==4928&&sources==23296&&empty_sources==4480,"complete physical endpoint coverage");
        need(sig[0].size()==2472&&sig[1].size()==2468,"complete source classes");
        for(U d=0;d<2;++d){classes_[d]=U(sig[d].size());std::map<Signature,Half>().swap(book[d]);
            for(U w=0;w<40;++w)if(masks[d]&(D(1)<<w)){column_[d][w]=std::uint8_t(lanes_[d].size());lanes_[d].push_back(std::uint8_t(w));}}
        need(lanes_[0].size()==26&&lanes_[1].size()==25,"whole public Q-argmin column counts");
        plane_[1]=std::size_t(classes_[0])*396*lanes_[0].size();
        const std::size_t entries=plane_[1]+std::size_t(classes_[1])*396*lanes_[1].size();
        need(entries==49884912&&entries%4==0,"complete selected-column word domain");
        cost_.resize(entries/4*5);need(cost_.capacity()==62356140,"one directly allocated62MB cache");
        std::array<Half,4>pending{};U used=0;std::size_t emitted=0,at=0;D checked=0,offers=0,Treads=0;
        const auto emit=[&](Half value){need(value<=592,"cost-only10bit exact winner range");pending[used++]=value;
            if(used==4){need(at+5<=cost_.size(),"pack5 output extent");pack4(cost_.data()+at,pending.data());
                for(U j=0;j<4;++j){need(read10(cost_.data(),emitted+j)==pending[j],"every selected Hcost decodes exactly");++checked;}
                at+=5;emitted+=4;used=0;}};
        for(U d=0;d<2;++d)for(U m:ms){U b=row_.group_middle_min(d,m),minimum=COST_INF;std::array<Half,1600>K{};
            for(U v=0;v<40;++v){need(row_.first_span(d,v)<=m,"all source spans included once");
                for(U w=0;w<40;++w){U t=row_.middle(d,v,m-row_.first_span(d,v),w);++Treads;
                    need(t!=COST_INF&&t>=b&&t-b<=592,"complete gate K bound");minimum=std::min(minimum,t);K[v*40+w]=Half(t-b);}}
            need(minimum==b,"original full group minimum, not selected-column minimum");
            for(U c=0;c<classes_[d];++c){std::array<Half,40>h;h.fill(ABSENT);const auto&r=sig[d][c];
                need(emitted+used==plane_[d]+(std::size_t(m_index_[m])*classes_[d]+c)*lanes_[d].size(),
                     "constructor stream and query column indexing agree");
                for(U v=0;v<40;++v)if(r[v]!=ABSENT){for(U w=0;w<40;++w)
                    h[w]=std::min(h[w],Half(U(r[v])+K[v*40+w]));offers+=40;}
                // Only80B scratch, never a156MB full H owner or u32 tensor.
                for(U w:lanes_[d])emit(h[w]);
            }
        }
        need(used==0&&emitted==entries&&at==cost_.size()&&checked==entries,"complete pack/last-two-byte boundary");
        need(((entries-1)*10>>3)+2==cost_.size(),"last read uses exactly the final two bytes");
        std::cerr<<"[target-min-unary-startup] cache_bytes="<<cost_.size()<<" cache_capacity_bytes="<<cost_.capacity()
            <<" words="<<entries<<" reconstructed_words="<<checked<<" columns0=26 columns1=25"
            <<" lane_mask0="<<masks[0]<<" lane_mask1="<<masks[1]<<" class_map_bytes="<<2U*source_class_.size()
            <<" metadata_heap_capacity_bytes="<<2U*source_class_.capacity()+lanes_[0].capacity()+lanes_[1].capacity()
            <<" Q16_bytes=0 full_H_owner_bytes=0 source_v_complete=40 target_tie=original_strict_first"
            <<" original_T_build_reads="<<Treads<<" full_row_offers="<<offers<<" constructor_cpu="<<cpu()-started
            <<" verify="<<verify_<<" codec_selfcheck=1 extra_sssp=0\n";
    }
    bool verify_enabled()const{return verify_;}
#if R212_HARD10_TARGET_MIN_PREPARED
    pango::target_min_prepared::Prepared prepare(const Query&q)const{
        const auto z=context(q);pango::target_min_prepared::Prepared p{};p.mandatory=q.F;p.verify=verify_;++prepared_calls_;
        const U b=row_.group_middle_min(z.d,z.m);
        for(U s=0;s<2;++s){const U pm=row_.endpoint_min(q.source_cell,q.source_port,s,z.d),qm=row_.endpoint_min(q.target_cell,q.target_port,s,z.d);
            if(pm==COST_INF||qm==COST_INF)continue;
            p.base[s]=D(q.F)+row_.line(s,z.sy,z.ty)+pm+qm+b;
            const U w=row_.endpoint_argmin(q.target_cell,q.target_port,s,z.d),c=source_class_[vi(z.slot,s,q.source_port,z.d)];
            need(w<40&&column_[z.d][w]!=255&&c<classes_[z.d],"all legal target-min lookup keys covered; no slow fallback");
            const auto index=plane_[z.d]+(std::size_t(m_index_[z.m])*classes_[z.d]+c)*lanes_[z.d].size()+column_[z.d][w];
            const auto bit=index*10,byte=bit>>3;need(byte+1<cost_.size(),"prepared target-min actual two-byte extent");
            p.address[s]=cost_.data()+byte;p.shift[s]=std::uint8_t(bit&7U);
            __builtin_prefetch(p.address[s],0,1);++address_hints_; // one exact-address hint; no locality sweep
        }
        return p;
    }
#if R212_HARD10_TINY12_TARGET_FEATURE
    // Schema4: prepare only the physical target-Qargmin upper. No Pargmin,
    // first-span selection or original cheap T read enters the normal query.
    pango::target_min_prepared::Prepared prepare_for_features(const Query&q)const{
        const auto z=context(q);pango::target_min_prepared::Prepared p{};
        p.mandatory=q.F;p.verify=verify_;++prepared_calls_;
        const U b=row_.group_middle_min(z.d,z.m);
        for(U s=0;s<2;++s){
            const auto pm=row_.minimum_at_slot(z.slot,q.source_port,s,z.d);
            const auto qm=row_.minimum_argmin_at_slot(z.target_slot,q.target_port,s,z.d);
            if(pm.minimum==COST_INF||qm.minimum==COST_INF)continue;
            const U w=qm.argmin,c=source_class_[pm.index];
            need(w<40&&column_[z.d][w]!=255&&c<classes_[z.d],
                 "schema4 original Qargmin and source class");
            p.base[s]=D(q.F)+row_.line(s,z.sy,z.ty)+pm.minimum+qm.minimum+b;
            const auto index=plane_[z.d]+(std::size_t(m_index_[z.m])*classes_[z.d]+c)*lanes_[z.d].size()+column_[z.d][w];
            const auto bit=index*10,byte=bit>>3;need(byte+1<cost_.size(),"schema4 target two-byte extent");
            p.address[s]=cost_.data()+byte;p.shift[s]=std::uint8_t(bit&7U);
            __builtin_prefetch(p.address[s],0,1);++address_hints_;
        }
        return p;
    }
#endif
    // One pair of endpoint slots supplies both the unchanged Parg/Qarg cheap
    // path and the target-Qargmin cache plan. Never use target U as a feature.
    pango::target_min_prepared::Prepared prepare_with_cheap(const Query&q,U&upper)const{
        const auto z=context(q);pango::target_min_prepared::Prepared p{};
        p.mandatory=q.F;p.verify=verify_;upper=COST_INF;++prepared_calls_;
        const U b=row_.group_middle_min(z.d,z.m);
        for(U s=0;s<2;++s){
            const auto pm=row_.minimum_argmin_at_slot(z.slot,q.source_port,s,z.d);
            const auto qm=row_.minimum_argmin_at_slot(z.target_slot,q.target_port,s,z.d);
            if(pm.minimum==COST_INF||qm.minimum==COST_INF)continue;
            const D common=D(q.F)+row_.line(s,z.sy,z.ty)+pm.minimum+qm.minimum;
            const U v=pm.argmin,w=qm.argmin,c=source_class_[pm.index];
            need(v<40&&w<40&&column_[z.d][w]!=255&&c<classes_[z.d],
                 "shared Tiny target-min complete original endpoint keys");
            p.base[s]=common+b;
            const auto index=plane_[z.d]+(std::size_t(m_index_[z.m])*classes_[z.d]+c)*lanes_[z.d].size()+column_[z.d][w];
            const auto bit=index*10,byte=bit>>3;need(byte+1<cost_.size(),"shared target-min actual two-byte extent");
            p.address[s]=cost_.data()+byte;p.shift[s]=std::uint8_t(bit&7U);
            __builtin_prefetch(p.address[s],0,1);++address_hints_;
            if(row_.first_span(z.d,v)>z.m)continue;
            const U mid=row_.middle(z.d,v,z.m-row_.first_span(z.d,v),w);
            if(mid!=COST_INF&&common+mid<COST_INF)upper=std::min(upper,U(common+mid));
        }
        if(verify_){
            const auto original=prepare(q);
            need(p.mandatory==original.mandatory&&p.verify==original.verify,"shared target mandatory/verify");
            for(U s=0;s<2;++s)need(p.address[s]==original.address[s]&&p.base[s]==original.base[s]&&p.shift[s]==original.shift[s],
                "shared target original prepared address/base/shift");
            need(upper==row_.cheap_upper(q),"shared target original Parg/Qarg uncensored cheap U");
        }
        return p;
    }
    void verify_prepared(const Query&q,const pango::target_min_prepared::Prepared&p,U H,U output)const{
        const auto z=context(q);need(p.mandatory==q.F,"QA same current-row F");
        const U b=row_.group_middle_min(z.d,z.m);
        for(U s=0;s<2;++s){const U pm=row_.endpoint_min(q.source_cell,q.source_port,s,z.d),qm=row_.endpoint_min(q.target_cell,q.target_port,s,z.d);
            if(pm==COST_INF||qm==COST_INF){need(p.address[s]==nullptr,"QA missing plan candidate");continue;}
            const D base=D(q.F)+row_.line(s,z.sy,z.ty)+pm+qm+b;
            const U w=row_.endpoint_argmin(q.target_cell,q.target_port,s,z.d),c=source_class_[vi(z.slot,s,q.source_port,z.d)];
            const auto index=plane_[z.d]+(std::size_t(m_index_[z.m])*classes_[z.d]+c)*lanes_[z.d].size()+column_[z.d][w];
            const auto bit=index*10;
            need(p.address[s]==cost_.data()+(bit>>3)&&p.shift[s]==(bit&7U)&&p.base[s]==base,"QA complete prepared address/shift/base");
        }
        need(cap(q,H)==output,"prepared consumer equals unchanged parent cap and40v literal");++prepared_verified_;
    }
#endif
    FullResult literal(const Query&q,U threshold)const{
        const auto z=context(q);FullResult r;
        for(U s=0;s<2;++s){const auto*Pval=row_.endpoint_vector(q.source_cell,q.source_port,s,z.d);
            const auto*Qval=row_.endpoint_vector(q.target_cell,q.target_port,s,z.d);U qm=COST_INF,wstar=255;
            for(U w=0;w<40;++w)if(Qval[w]<qm){qm=Qval[w];wstar=w;}
            need(wstar==row_.endpoint_argmin(q.target_cell,q.target_port,s,z.d),"query original target tie");
            if(wstar==255)continue;const U lf=row_.line(s,z.sy,z.ty);
            for(U v=0;v<40;++v)if(Pval[v]!=COST_INF&&row_.first_span(z.d,v)<=z.m){
                U t=row_.middle(z.d,v,z.m-row_.first_span(z.d,v),wstar);++QA_T_reads_;if(t==COST_INF)continue;
                const D cost=D(q.F)+lf+Pval[v]+t+qm;if(cost>=threshold)continue;
                const auto key=std::make_tuple(cost,U(s?90:75),row_.first_port(z.d,v),row_.last_port(z.d,wstar));
                const auto old=std::make_tuple(D(r.choice.cost),r.choice.spine,r.choice.first,r.choice.last);
                if(!r.has_U||key<old){r.has_U=true;r.choice={U(cost),s?90U:75U,row_.first_port(z.d,v),row_.last_port(z.d,wstar),Pval[v],t,lf,qm};}
            }
        }return r;
    }
    U cap(const Query&q,U threshold)const{
        const auto z=context(q);D best=threshold;++calls_;const U b=row_.group_middle_min(z.d,z.m);
        for(U s=0;s<2;++s){const U pm=row_.endpoint_min(q.source_cell,q.source_port,s,z.d),qm=row_.endpoint_min(q.target_cell,q.target_port,s,z.d);
            if(pm==COST_INF||qm==COST_INF){++missing_;continue;}
            // This is a lower bound on this candidate family, never on Gold.
            const D base=D(q.F)+row_.line(s,z.sy,z.ty)+pm+qm+b;
            if(base>=best){++pruned_;continue;}
            const U w=row_.endpoint_argmin(q.target_cell,q.target_port,s,z.d),c=source_class_[vi(z.slot,s,q.source_port,z.d)];
            need(w<40&&column_[z.d][w]!=255&&c<classes_[z.d],"all legal target-min lookup keys covered; no slow fallback");
            const auto index=plane_[z.d]+(std::size_t(m_index_[z.m])*classes_[z.d]+c)*lanes_[z.d].size()+column_[z.d][w];
            const U delta=read10(cost_.data(),index);++reads_;best=std::min(best,base+delta);
        }
        const U value=U(best);
        if(verify_){const auto expected=literal(q,threshold);need(value==(expected.has_U?expected.choice.cost:threshold),"cached target-min equals independent40v literal");
            const auto cheap=row_.cheap_upper(q);
            need(value<=std::min(threshold,cheap),"target-min contains original Parg/Qarg cheap candidate");
            if(expected.has_U){const auto&c=expected.choice;need(D(q.F)+c.prefix+c.middle+c.line+c.suffix==value,"canonical target-min complete decomposition");}
            ++verified_;}
        return value;
    }
    void report()const{
#if R212_HARD10_TARGET_MIN_PREPARED
        std::cerr<<"[target-min-prepared-owner] prepared_records="<<prepared_calls_<<" address_hints_requested="<<address_hints_
                 <<" prepared_verified="<<prepared_verified_<<" raw_cap_counter_scope=scalar_or_prepared_QA"
                 <<" one_hint_per_nonempty_candidate=1 locality=1 hardware_effect_unmeasured=1\n";
#endif
        std::cerr<<"[target-min-unary-complete] cap_calls="<<calls_<<" actual_cache_word_reads="<<reads_
        <<" candidate_base_pruned="<<pruned_<<" missing_spines="<<missing_<<" literal_verified="<<verified_
        <<" reference_literal_T_reads="<<QA_T_reads_<<" QA_cheap_T_reads="<<QA_cheap_T_reads_
        <<" normal_target_lookup_T_reads=0 original_Tiny_cheap_T_reads_max_per_prepare="
        <<(R212_HARD10_TINY12_TARGET_FEATURE?0:2)
        <<" old_v_argmin_Tmin_used_in_normal=0\n";}
};
}
