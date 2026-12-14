#pragma once
// QA ONLY. Explicit sorted raw-z enumeration, independent geometry/Arc lookup
// and uncontracted Capsule75/90 vectors. Never reads the new cost/min table.
#include "query_context.hpp"
namespace one2_7590 {
class Reference {
    const pqv::Arch&a_;
    const row2_capsule::Capsule&row_;
    using U=pqv::U;using D=pqv::D;using Node=pqv::Node;
    using Query=column_transfer::NormalizedQuery;
    static constexpr U INF=column_transfer::COST_INF;
    U arc(U from,U to)const{
        const auto&es=a_.arcs[from];const auto e=std::lower_bound(es.begin(),es.end(),to,[](const pqv::Arc&edge,U p){return edge.to<p;});
        return e==es.end()||e->to!=to?INF:e->w;
    }
    U mask(const Query&q)const{
        pqv::need(a_.blocks.size()<=32,"One2 reference full cut mask");U result=0;
        const int sx=int(q.n.s.cell%pqv::W),tx=int(q.n.t.cell%pqv::W),sy=int(q.n.s.cell/pqv::W),ty=int(q.n.t.cell/pqv::W);
        for(U i=0;i<a_.blocks.size();++i){const auto&b=a_.blocks[i];
            if(!b.vertical&&b.horizontal&&b.lo>0&&b.hi<int(pqv::H)-1&&sx>=b.l&&sx<=b.r&&tx>=b.l&&tx<=b.r&&std::min(sy,ty)<b.lo&&std::max(sy,ty)>b.hi)result|=U(1)<<i;
        }
        return result;
    }
    bool free_side(const Query&q,U cell,bool source)const{
        const U cuts=mask(q);const int y=int(cell/pqv::W);const bool below=source==(q.direction==0);
        for(U i=0;i<a_.blocks.size();++i)if(cuts&(U(1)<<i)){
            const auto&b=a_.blocks[i];if(below?y>=b.lo:y<=b.hi)return false;
        }
        return true;
    }
    bool moved(const Query&q,U z,bool source,Query&core,U&net,U&edge)const{
        const auto n=a_.nets[z];Node s=q.n.s,t=q.n.t;
        if(source){
            edge=arc(s.port,z);if(edge==INF)return false;
            const auto landing=pqv::land_build(a_,s.cell,0,n.dy);if(!landing.legal||landing.cell%pqv::W!=s.cell%pqv::W||!free_side(q,landing.cell,true))return false;
            s={landing.cell,n.to};net=landing.fee;
        }else{
            edge=arc(n.to,t.port);if(edge==INF)return false;
            const auto back=pqv::land_build(a_,t.cell,0,-n.dy);if(!back.legal)return false;
            const auto forward=pqv::land_build(a_,back.cell,0,n.dy);
            if(!forward.legal||forward.cell!=t.cell||forward.fee!=back.fee||back.cell%pqv::W!=t.cell%pqv::W||!free_side(q,back.cell,false))return false;
            t={back.cell,z};net=forward.fee;
        }
        core=column_transfer::normalize_query(a_,s,t);
        pqv::need(core.valid&&pqv::same(core.raw_s,core.n.s)&&pqv::same(core.raw_t,core.n.t)&&core.n.fee==0,"One2 reference moved core already normalized");
        return core.gate&&core.direction==q.direction&&mask(core)==mask(q);
    }
    void join(U&best,const Query&q,const Query&core,U outer,U edge,U spine)const{
        const U d=q.direction,m=core.m;
        const U pm=row_.endpoint_min(core.n.s.cell,core.n.s.port,spine,d),sm=row_.endpoint_min(core.n.t.cell,core.n.t.port,spine,d),gm=row_.group_middle_min(d,m);
        if(pm==INF||sm==INF||gm==INF)return;
        const D fixed=q.n.fee+D(outer)+D(edge)+row_.line(spine,core.n.s.cell/pqv::W,core.n.t.cell/pqv::W);
        const D group_lower=fixed+D(pm)+D(sm)+D(gm);
        if(best==INF)pqv::need(group_lower<INF,"One2 uncensored reference finite group fits u32");
        if(group_lower>=best)return;
        const U*p=row_.endpoint_vector(core.n.s.cell,core.n.s.port,spine,d),*s=row_.endpoint_vector(core.n.t.cell,core.n.t.port,spine,d);
        for(U v=0;v<40;++v){const U span=row_.first_span(d,v);if(p[v]==INF||span>m)continue;
            const U remain=m-span,tm=row_.tmin(d,v,remain);if(tm==INF)continue;
            const D row_lower=fixed+D(p[v])+D(tm)+D(sm);
            if(best==INF)pqv::need(row_lower<INF,"One2 uncensored reference finite row fits u32");
            if(row_lower>=best)continue;
            for(U w=0;w<40;++w){if(s[w]==INF)continue;const U t=row_.middle(d,v,remain,w);if(t==INF)continue;
                const D total=fixed+D(p[v])+t+s[w];pqv::need(total<INF,"One2 explicit raw-z finite path fits u32");if(total<best)best=U(total);
            }
        }
    }
public:
    Reference(const pqv::Arch&a,const row2_capsule::Capsule&capsule):a_(a),row_(capsule){}
    U full(const Query&q)const{
        pqv::need(q.valid&&q.gate&&!q.n.resolved&&q.n.fee<INF&&q.direction<2,"One2 reference original gate");
        U best=INF;for(U s=0;s<2;++s)join(best,q,q,0,0,s);
        for(U z=0;z<pqv::P;++z){const auto n=a_.nets[z];if(n.to==pqv::BAD||n.dx)continue;
            pqv::need(n.dy&&!a_.source[z]&&a_.source[n.to],"One2 reference all vertical raw roles");
            for(U side=0;side<2;++side){Query core;U net=0,edge=INF;if(!moved(q,z,side==0,core,net,edge))continue;
                for(U s=0;s<2;++s)join(best,q,core,net,edge,s);
            }
        }
        return best;
    }
};
}
