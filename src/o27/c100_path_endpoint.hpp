#pragma once
// Architecture-only endpoint Bellman bounds and a bounded physical frontier.
// No numerical assets, allocation per query, or cross-query answer storage.
#include "pango_graph.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>
#include <tuple>
#include <vector>
#ifndef C100_PATH_OFFBAND_LINE
#define C100_PATH_OFFBAND_LINE 0
#endif

namespace pango {
class C100PathEndpoints {
    using U=std::uint32_t;
    static constexpr U INF=0xffffffffU;
    struct Edge {std::uint16_t sc,w;std::int16_t dx,dy;};
    struct Last {std::uint16_t tc,w;std::int16_t dx,dy;};
    std::array<std::vector<Edge>,208> out_;
    std::array<std::vector<Last>,288> in_;
    std::vector<std::uint16_t> direct_;
    struct Heap {U f,g,node;};
    struct Seen {U key=0,g=0,epoch=0;};
    // 32 expansions * maximum 32 contracted successors plus the root.
    mutable std::array<Heap,1025> heap_{};
    mutable std::array<Seen,4096> seen_{};
    mutable U epoch_=0;
    mutable unsigned heap_size_=0;
    void push(Heap v)const {
        if(heap_size_==heap_.size())throw std::runtime_error("C100 frontier heap cap");
        unsigned i=heap_size_++;
        while(i && heap_[(i-1)/2].f>v.f){heap_[i]=heap_[(i-1)/2];i=(i-1)/2;}
        heap_[i]=v;
    }
    Heap pop()const {
        Heap r=heap_[0],v=heap_[--heap_size_];unsigned i=0;
        while(2*i+1<heap_size_){unsigned c=2*i+1;if(c+1<heap_size_ && heap_[c+1].f<heap_[c].f)++c;if(heap_[c].f>=v.f)break;heap_[i]=heap_[c];i=c;}
        if(heap_size_)heap_[i]=v;return r;
    }
    Seen& slot(U key)const {
        unsigned i=(key*2654435761U)&4095U;
        for(unsigned n=0;n<4096;++n,i=(i+1)&4095U)
            if(seen_[i].epoch!=epoch_ || seen_[i].key==key)return seen_[i];
        throw std::runtime_error("C100 frontier visited cap");
    }
    static U node(unsigned s,int x,int y){return U((y*120+x)*208+int(s));}
    bool current(const Heap& q)const {const auto& z=slot(q.node);return z.epoch==epoch_ && z.key==q.node && z.g==q.g;}
  public:
    void load(const Architecture& a) {
        std::array<int,496> sc{},tc{};std::array<int,208> sp{};std::array<int,288> tp{};
        sc.fill(-1);tc.fill(-1);unsigned ns=0,nt=0;
        for(unsigned p=0;p<496;++p)if(a.is_search_state_port(p)){sc[p]=int(ns);sp[ns++]=int(p);}else{tc[p]=int(nt);tp[nt++]=int(p);}
        if(ns!=208 || nt!=288)throw std::runtime_error("C100 path partition");
        direct_.assign(208*288,65535U);
        for(unsigned s=0;s<208;++s) {
            auto& row=out_[s];row.clear();
            for(const auto& e:a.arcs_from(std::uint16_t(sp[s]))) {
                auto& d=direct_[s*288+unsigned(tc[e.target_port])];d=std::min(d,e.delay);
                const auto* n=a.net_from(e.target_port);if(!n)continue;
                auto it=std::find_if(row.begin(),row.end(),[&](const Edge& z){return z.sc==sc[n->target_port] && z.dx==n->delta_x && z.dy==n->delta_y;});
                if(it==row.end())row.push_back({std::uint16_t(sc[n->target_port]),e.delay,n->delta_x,n->delta_y});else it->w=std::min(it->w,e.delay);
            }
            if(row.size()>32)throw std::runtime_error("C100 path successor cap");
        }
        for(unsigned t=0;t<288;++t) {
            auto& row=in_[t];row.clear();
            for(const auto& e:a.reverse_arcs_from(std::uint16_t(tp[t]))) {
                const auto* n=a.reverse_net_to(e.target_port);if(!n)continue;
                row.push_back({std::uint16_t(tc[n->source_port]),e.delay,n->delta_x,n->delta_y});
            }
            if(row.size()>40)throw std::runtime_error("C100 path predecessor cap");
        }
    }
    U direct(unsigned s,unsigned t)const{return direct_[s*288+t];}
    static bool gate(int x,int y) {
        return std::min({x,119-x,y,549-y})<=12 ||
            (x>=64 && x<=101 && std::min({y%100,std::abs(y%100-49),std::abs(y%100-50),99-y%100})<=12);
    }
    template<class Core,class Forward,class Line>
    U first(unsigned s,unsigned t,int sx,int sy,int tx,int ty,Core core,Forward forward,Line line,U threshold=0)const {
        U d=direct(s,t),best=sx==tx && sy==ty && d!=65535U?d:INF;
        if(best<=threshold)return 0;
        for(const auto& e:out_[s]) {
            U w=forward(sx,sy,e.dx,e.dy);if(w==INF)continue;
            int x=int(w&127U),y=int((w>>7)&1023U),dx=tx-x,dy=ty-y;
            // Abort the entire bound; an omitted alternative could be cheapest.
            if(std::abs(dx)>119 || std::abs(dy)>50)return 0;
            U v=e.w+(w>>17)+line(x,y,tx,ty)+core(e.sc,t,dx,dy);
            if(v<=threshold)return 0;best=std::min(best,v);
        }
        return best==INF?0:best;
    }
    template<class Core,class Reverse,class Line>
    U last(unsigned s,unsigned t,int sx,int sy,int tx,int ty,Core core,Reverse reverse,Line line,U threshold=0)const {
        U d=direct(s,t),best=sx==tx && sy==ty && d!=65535U?d:INF;
        if(best<=threshold)return 0;
        for(const auto& e:in_[t]) {
            U w=reverse(tx,ty,e.dx,e.dy);if(w==INF)continue;
            int x=int(w&127U),y=int((w>>7)&1023U),dx=x-sx,dy=y-sy;
            if(std::abs(dx)>119 || std::abs(dy)>50)return 0;
            U v=e.w+(w>>17)+line(sx,sy,x,y)+core(s,e.tc,dx,dy);
            if(v<=threshold)return 0;best=std::min(best,v);
        }
        return best==INF?0:best;
    }
    // Minimum live frontier f remains a lower bound. A state is reopened after
    // every smaller g; quantized row heuristics need not be consistent.
    // Off-band states retain every alternative. Optional Line-only floor needs
    // no relaxed-core exactness or numerical assets; production default is h=0.
    // upper is a replayable physical Arc+Net path cost, exact only when <=bound.
    template<class Core,class Forward,class Line>
    U frontier(unsigned s,unsigned t,int sx,int sy,int tx,int ty,unsigned budget,
               Core core,Forward forward,Line line,U& upper,unsigned& expanded,unsigned& lookups,unsigned* offband=nullptr)const {
        if(budget>32)throw std::runtime_error("C100 frontier expansion cap");
        if(++epoch_==0){for(auto& z:seen_)z.epoch=0;++epoch_;}heap_size_=0;upper=INF;expanded=lookups=0;
        const auto h=[&](unsigned c,int x,int y)->U {
            int dx=tx-x,dy=ty-y;if(std::abs(dx)>119 || std::abs(dy)>50) {
                if(offband)++*offband;
#if C100_PATH_OFFBAND_LINE
                return line(x,y,tx,ty);
#else
                return 0;
#endif
            }
            ++lookups;return core(c,t,dx,dy)+line(x,y,tx,ty);
        };
        U root=node(s,sx,sy);auto& z=slot(root);z={root,0,epoch_};push({h(s,sx,sy),0,root});
        while(heap_size_) {
            if(!current(heap_[0])){pop();continue;}
            if(heap_[0].f>=upper)return upper;
            if(expanded==budget)return std::min(upper,heap_[0].f);
            Heap q=pop();unsigned c=q.node%208;int cell=int(q.node/208),x=cell%120,y=cell/120;
            if(x==tx && y==ty && direct(c,t)!=65535U)upper=std::min(upper,q.g+direct(c,t));
            ++expanded;
            for(const auto& e:out_[c]) {
                U w=forward(x,y,e.dx,e.dy);if(w==INF)continue;
                int xx=int(w&127U),yy=int((w>>7)&1023U);U g=q.g+e.w+(w>>17),key=node(e.sc,xx,yy);
                auto& v=slot(key);if(v.epoch==epoch_ && v.g<=g)continue;
                v={key,g,epoch_};push({g+h(e.sc,xx,yy),g,key});
            }
        }
        return upper==INF?0:upper;
    }
};
} // namespace pango
