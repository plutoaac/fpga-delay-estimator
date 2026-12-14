#pragma once
// Included after the same RowCap Capsule definition. Only that stable Capsule
// is borrowed; no temporary pqv::Arch or additional Architecture is retained.
#include "fast43_rowcap.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <vector>
namespace pango {namespace pair45_detail {
using U=std::uint32_t;using D=std::uint64_t;using Result=fast43::PairDescriptorResult;
constexpr U P=496,H=550,INF=std::numeric_limits<U>::max();
inline void need(bool v,const char*s){if(!v)throw std::runtime_error(s);}
inline U finite(D v){need(v<INF,"pair45 finite virtual cost");return U(v);}
class Descriptor {
    const row2_capsule::Capsule&row_;
    std::vector<U>offsets_,words_;
    std::array<std::uint8_t,P>lane_{};
    static constexpr std::array<int,8>DY{{-12,-4,-2,-1,1,2,4,12}};
    static U group(int dy){const auto p=std::find(DY.begin(),DY.end(),dy);need(p!=DY.end(),"complete vertical displacement groups");return U(p-DY.begin());}
    static bool direction(U g,U d){return d==0?g>=4:g<4;}
    static U arc(const Architecture&a,U s,U t){for(const auto&e:a.arcs_from(std::uint16_t(s)))if(e.target_port==t)return e.delay;return INF;}
    static void offer(Result&r,D total,U first,U last,U sa,U mid,U ta,U span,U remaining){
        const U cost=finite(total);
        if(!r.present||std::make_tuple(cost,first,last)<std::make_tuple(r.phi,r.first,r.last)){
            r.present=true;r.phi=cost;r.first=first;r.last=last;r.source_arc=sa;r.middle=mid;r.target_arc=ta;r.span=span;r.remaining=remaining;}
    }
public:
    Descriptor(const Architecture&a,const row2_capsule::Capsule&row):row_(row){
        need(a.port_count()==P,"pair45 public raw port domain");lane_.fill(255);
        for(U d=0;d<2;++d)for(U v=0;v<40;++v){const U z=row_.first_port(d,v),i=row_.last_port(d,v);need(z<P&&i<P&&lane_[z]==255,"pair45 lane raw extent");
            const auto*n=a.net_from(std::uint16_t(z));need(n&&!n->delta_x&&n->delta_y&&n->target_port==i&&U(n->delta_y>0?0:1)==d&&U(std::abs(int(n->delta_y)))==row_.first_span(d,v),"same T first/paired input/span");
            if(v)need(row_.last_port(d,v-1)<i,"same sorted input lane indexing");lane_[z]=std::uint8_t(v);}
        std::vector<std::vector<U>>lists(P*8);U sources=0,targets=0;
        const auto put=[&](U p,U g,U z,U fee){need(z<P&&fee<=255&&lane_[z]<40,"complete finite Arc word");lists[p*8+g].push_back(z|(fee<<9));};
        for(U p=0;p<P;++p)for(const auto&e:a.arcs_from(std::uint16_t(p))){
            if(const auto*n=a.net_from(e.target_port);n&&!n->delta_x){put(p,group(n->delta_y),e.target_port,e.delay);++sources;}
            if(const auto*n=a.reverse_net_to(std::uint16_t(p));n&&!n->delta_x){put(e.target_port,group(n->delta_y),n->source_port,e.delay);++targets;}}
        offsets_.reserve(P*8+1);words_.reserve(sources+targets);offsets_.push_back(0);
        for(auto&v:lists){std::sort(v.begin(),v.end(),[](U x,U y){return (x&511)<(y&511);});
            for(std::size_t k=1;k<v.size();++k)need((v[k-1]&511)!=(v[k]&511),"unique full raw option");
            words_.insert(words_.end(),v.begin(),v.end());offsets_.push_back(U(words_.size()));}
        need(sources==1984&&targets==2912&&offsets_.size()==3969&&words_.size()==4896,"complete public finite lists; no truncation");
        U max_source=0,max_target=0;
        for(U p=0;p<P;++p)for(U d=0;d<2;++d){U n=0;for(U g=0;g<8;++g)if(direction(g,d))n+=offsets_[p*8+g+1]-offsets_[p*8+g];
            auto&maximum=a.is_search_state_port(std::uint16_t(p))?max_source:max_target;maximum=std::max(maximum,n);}
        need(max_source==9&&max_target==10&&numeric_bytes()==35956,"fixed full architecture list limits");
    }
    template<bool Measure>Result sparse(U s,U t,U sy,U ty,U F)const{
        const U d=ty>sy?0:1,m=ty>sy?ty-sy:sy-ty;
        need(s<P&&t<P&&sy<H&&ty<H&&m>0,"normalized pair descriptor domain");
        struct Target{U w,fee;};std::array<Target,10>last{};U count=0;Result r;
        // Capacity10 is the proved complete public maximum, never a topK.
        for(U g=0;g<8;++g)if(direction(g,d))for(U k=offsets_[t*8+g];k<offsets_[t*8+g+1];++k){need(count<last.size(),"full target option capacity");const U word=words_[k];last[count++]={lane_[word&511],word>>9};}
        r.target_options=count;
        for(U g=0;g<8;++g)if(direction(g,d))for(U k=offsets_[s*8+g];k<offsets_[s*8+g+1];++k){
            const U word=words_[k],z=word&511,v=lane_[z],sa=word>>9,span=row_.first_span(d,v);++r.source_options;
            if(span>m)continue;const U remain=m-span;++r.eligible_sources;
            for(U j=0;j<count;++j){if constexpr(Measure)++r.T_reads;const U mid=row_.middle(d,v,remain,last[j].w);if(mid==INF)continue;
                offer(r,D(sa)+mid+last[j].fee,z,row_.last_port(d,last[j].w),sa,mid,last[j].fee,span,remain);}}
        if(r.present)r.J=finite(D(F)+row_.line(0,sy,ty)+r.phi);
        if constexpr(Measure)need(r.T_reads<=90,"complete sparse T read bound");
        return r;
    }
    Result literal(const Architecture&a,U s,U t,U sy,U ty,U F)const{
        const U d=ty>sy?0:1,m=ty>sy?ty-sy:sy-ty;Result r;
        for(U w=0;w<40;++w)r.target_options+=arc(a,row_.last_port(d,w),t)!=INF;
        for(U v=0;v<40;++v){const U z=row_.first_port(d,v);const auto*n=a.net_from(std::uint16_t(z));need(n,"literal first Net");const U span=U(std::abs(int(n->delta_y))),sa=arc(a,s,z);
            if(sa!=INF){++r.source_options;r.eligible_sources+=span<=m;}
            for(U w=0;w<40;++w){if(sa==INF||span>m)continue;const U input=row_.last_port(d,w),ta=arc(a,input,t);if(ta==INF)continue;
                const U remain=m-span,mid=row_.middle(d,v,remain,w);++r.T_reads;if(mid==INF)continue;const D total=D(sa)+mid+ta;need(total<INF,"literal cost range");
                if(!r.present||std::make_tuple(total,z,input)<std::make_tuple(D(r.phi),r.first,r.last)){
                    r.present=true;r.phi=U(total);r.first=z;r.last=input;r.source_arc=sa;r.middle=mid;r.target_arc=ta;r.span=span;r.remaining=remain;}}}
        D line=0;for(const auto&l:a.line_gaps())if(!l.vertical&&int(std::min(sy,ty))<=l.site&&l.site<int(std::max(sy,ty)))line+=l.delay;
        need(line==row_.line(0,sy,ty),"literal public HLine same borrowed Line");if(r.present)r.J=finite(D(F)+line+r.phi);return r;
    }
    static bool equal(const Result&a,const Result&b){
        if(a.present!=b.present||std::tie(a.source_options,a.target_options,a.eligible_sources,a.T_reads)!=std::tie(b.source_options,b.target_options,b.eligible_sources,b.T_reads))return false;
        return !a.present||std::tie(a.phi,a.J,a.first,a.last,a.source_arc,a.middle,a.target_arc,a.span,a.remaining)==std::tie(b.phi,b.J,b.first,b.last,b.source_arc,b.middle,b.target_arc,b.span,b.remaining);
    }
    void verify_metadata(const Architecture&a)const{
        U n=0;for(U p=0;p<P;++p)for(U g=0;g<8;++g){U k=offsets_[p*8+g],end=offsets_[p*8+g+1];
            for(U z=0;z<P;++z){const auto*net=a.net_from(std::uint16_t(z));if(!net||net->delta_x||net->delta_y!=DY[g])continue;
                const U fee=a.is_search_state_port(std::uint16_t(p))?arc(a,p,z):arc(a,net->target_port,p);if(fee==INF)continue;
                need(k<end&&words_[k]==(z|(fee<<9)),"all finite options equal original Arc definition");++k;++n;}need(k==end,"no extra finite option");}
        need(n==4896,"all finite metadata entries verified");
        for(U d=0;d<2;++d)for(U v=0;v<40;++v)for(U w=0;w<40;++w){need(row_.middle(d,v,0,w)==(v==w?0U:INF),"T zero remaining identity");
            need(row_.middle(d,v,row_.first_span(d,w),w)==arc(a,row_.last_port(d,v),row_.first_port(d,w)),"same T span/raw binding");}
    }
    D numeric_bytes()const{return D(offsets_.size()+words_.size())*sizeof(U)+lane_.size();}
    D capacity_bytes()const{return D(offsets_.capacity()+words_.capacity())*sizeof(U)+lane_.size();}
};
}}
