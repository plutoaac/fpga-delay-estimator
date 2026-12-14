#pragma once
// Public-architecture monotone column family. No request/gold/model payload.
#include "../../CutHeadQ4/vendor/PhysicalQuotientValue/common.hpp"
#include <functional>
#include <optional>
#include <utility>
#include <cstdlib>

namespace column_transfer {
using namespace pqv;
using Byte = std::uint8_t;
constexpr U COST_INF = std::numeric_limits<U>::max();
constexpr Byte PRED_START = 254, PRED_NONE = 255;
constexpr const char* BASELINE_COMMIT = "1f8d6fb521c92ae528d040c36c57faa88ee1c35f";

inline U finite_add(U a, U b) {
    need(a != COST_INF && b != COST_INF, "INF is not a finite cost");
    const D z = add(D(a), D(b));
    need(z < COST_INF, "finite u32 cost overflow");
    return U(z);
}
inline U checked_cost(D z) { need(z < COST_INF, "finite u32 cost overflow"); return U(z); }
using Geometry = std::function<Landing(U, int, int)>;

struct NormalizedQuery {
    Node raw_s{}, raw_t{};
    Normal n;
    bool valid = false, gate = false;
    U cut_count = 0, direction = 0, m = 0;
    int left = int(W), right = -1;
    std::string status;
};

// Inherited normalization is called only after ordinary unavailable mandatory
// Nets have been classified. The inherited single-Block `selected` is ignored.
inline NormalizedQuery normalize_query(const Arch& a, Node s, Node t) {
    NormalizedQuery q; q.raw_s = s; q.raw_t = t; q.n.s = s; q.n.t = t;
    Node after_s = s;
    if (!same(s, t) && !a.source[s.port]) {
        const auto net = a.nets[s.port];
        if (net.to == BAD) { q.status = "MANDATORY_SOURCE_UNAVAILABLE"; return q; }
        const auto land = land_check(a, s.cell, net.dx, net.dy);
        if (!land.legal) { q.status = "MANDATORY_SOURCE_UNAVAILABLE"; return q; }
        after_s = {land.cell, net.to};
    }
    if (!same(s, t) && !same(after_s, t) && a.source[t.port]) {
        const auto net = a.reverse[t.port];
        if (net.to == BAD) { q.status = "MANDATORY_TARGET_UNAVAILABLE"; return q; }
        const auto back = land_check(a, t.cell, -net.dx, -net.dy);
        if (!back.legal) { q.status = "MANDATORY_TARGET_UNAVAILABLE"; return q; }
        const auto fwd = land_check(a, back.cell, net.dx, net.dy);
        if (!fwd.legal || fwd.cell != t.cell || fwd.fee != back.fee) {
            q.status = "MANDATORY_TARGET_UNAVAILABLE"; return q;
        }
    }
    q.n = normalize(a, s, t); q.valid = true;
    if (q.n.resolved) { q.status = "RESOLVED_OUTSIDE_FAMILY"; return q; }
    need(a.source[q.n.s.port] && !a.source[q.n.t.port], "normalized roles");
    need(q.n.fee == add(q.n.source_fee, q.n.target_fee), "mandatory F once");
    const int sx = int(q.n.s.cell % W), tx = int(q.n.t.cell % W);
    const int sy = int(q.n.s.cell / W), ty = int(q.n.t.cell / W);
    q.direction = ty > sy ? 0 : 1; q.m = U(std::abs(ty - sy));
    for (const auto& b : a.blocks) {
        if (!b.vertical && b.horizontal && b.lo > 0 && b.hi < int(H)-1 &&
            sx >= b.l && sx <= b.r && tx >= b.l && tx <= b.r &&
            std::min(sy,ty) < b.lo && std::max(sy,ty) > b.hi) {
            ++q.cut_count; q.left = std::min(q.left,b.l); q.right = std::max(q.right,b.r);
        }
    }
    q.gate = sx >= 76 && sx <= 89 && tx >= 76 && tx <= 89 && q.cut_count > 0;
    q.status = q.gate ? "IN_SCOPE" : "OUTSIDE_SCOPE";
    return q;
}

struct Connector {
    Node middle{}; U raw_out = 0, raw_in = 0, arc_fee = 0, net_fee = 0, fee = 0;
    U table_index = 0; int dx = 0, side = -1;
};
struct Choice { bool present = false; U value = 0, first = 0, last = 0, middle_arc = 0, line = 0; };
struct Features {
    NormalizedQuery query;
    std::vector<Connector> first, last;
    Choice side, left, right, upper;
    U all_pairs = 0, same_side_pairs = 0, finite_pairs = 0, same_column_pairs = 0;
    std::string status;
};
struct ColumnCertificate {
    bool passed = true; U missing_cells = 0, geometry_checks = 0, failed_checks = 0;
    int first_bad_y = -1, first_bad_dy = 0;
};
struct Witness { std::vector<Node> nodes; U cost = 0, arc_edges = 0, net_edges = 0; };

class ColumnTransfer {
    const Arch& a_;
    Geometry forward_, reverse_;
    std::vector<U> A_, B_;
    std::array<std::vector<U>,2> V_, Z_;
    std::array<int,P> a_index_{}, b_index_{};
    std::array<std::vector<U>,P> arc_cost_;
    std::vector<U> d_, k_;
    std::vector<Byte> pred_, last_v_;
    std::array<std::array<U,H>,W> prefix_{};
    std::array<ColumnCertificate,W> columns_{};
    U na_ = 0, nb_ = 0, nv_ = 0;
    bool built_ = false;
    std::size_t di(U dir, U ai, U m, U v) const { return (((std::size_t(dir)*na_+ai)*H+m)*nv_+v); }
    std::size_t ki(U dir, U ai, U m, U bi) const { return (((std::size_t(dir)*na_+ai)*H+m)*nb_+bi); }
    U arc(U from, U to) const { return arc_cost_[from][to]; }
    static int side(U x,const NormalizedQuery& q) { return int(x)<q.left ? 0 : int(x)>q.right ? 1 : -1; }
    void take(Choice& c,U value,U fi,U li,U middle,U line) const {
        // Connectors are sorted by raw public output/input IDs. First equal wins.
        if (!c.present || value < c.value) c = {true,value,fi,li,middle,line};
    }
    void derive_ports() {
        a_index_.fill(-1); b_index_.fill(-1);
        for (auto& row : arc_cost_) row.assign(P,COST_INF);
        for (U p=0;p<P;++p) for (const auto& e:a_.arcs[p]) arc_cost_[p][e.to]=e.w;
        for (U z=0;z<P;++z) {
            const auto n=a_.nets[z]; if(n.to==BAD)continue;
            if(n.dx) { need(!n.dy,"horizontal axis"); A_.push_back(n.to); B_.push_back(z); }
            else { need(n.dy!=0,"positive vertical displacement"); U dir=n.dy>0?0:1; V_[dir].push_back(n.to); }
        }
        std::sort(A_.begin(),A_.end()); std::sort(B_.begin(),B_.end());
        need(std::adjacent_find(A_.begin(),A_.end())==A_.end(),"unique horizontal input lane");
        na_=U(A_.size()); nb_=U(B_.size());
        need(na_==80 && nb_==80,"public architecture horizontal lane counts differ from frozen specification");
        for(U i=0;i<na_;++i)a_index_[A_[i]]=int(i);
        for(U i=0;i<nb_;++i)b_index_[B_[i]]=int(i);
        for(U dir=0;dir<2;++dir) {
            std::sort(V_[dir].begin(),V_[dir].end());
            need(V_[dir].size()==40 && std::adjacent_find(V_[dir].begin(),V_[dir].end())==V_[dir].end(),"public architecture vertical lane count");
            for(U v:V_[dir]) { auto n=a_.reverse[v]; need(n.to!=BAD && n.dx==0 && (n.dy>0)==(dir==0),"paired vertical raw Net"); Z_[dir].push_back(n.to); }
        }
        nv_=U(V_[0].size()); need(nv_<PRED_START,"predecessor byte capacity");
    }
    void build_dp() {
        const std::size_t dn=std::size_t(2)*na_*H*nv_,kn=std::size_t(2)*na_*H*nb_;
        d_.assign(dn,COST_INF); pred_.assign(dn,PRED_NONE); k_.assign(kn,COST_INF); last_v_.assign(kn,PRED_NONE);
        for(U dir=0;dir<2;++dir) for(U ai=0;ai<na_;++ai) {
            tick();
            for(U bi=0;bi<nb_;++bi) k_[ki(dir,ai,0,bi)]=arc(A_[ai],B_[bi]);
            for(U m=1;m<H;++m) {
                for(U v=0;v<nv_;++v) {
                    U span=U(std::abs(a_.nets[Z_[dir][v]].dy)); if(span>m)continue;
                    const auto idx=di(dir,ai,m,v); U best=COST_INF, tie=BAD; Byte p=PRED_NONE;
                    if(m==span && arc(A_[ai],Z_[dir][v])!=COST_INF) {
                        best=arc(A_[ai],Z_[dir][v]); tie=A_[ai]; p=PRED_START;
                    }
                    if(m>span) for(U u=0;u<nv_;++u) {
                        U before=d_[di(dir,ai,m-span,u)],edge=arc(V_[dir][u],Z_[dir][v]);
                        if(before==COST_INF || edge==COST_INF)continue;
                        U value=finite_add(before,edge);
                        if(value<best || (value==best && V_[dir][u]<tie)) {best=value;tie=V_[dir][u];p=Byte(u);}
                    }
                    d_[idx]=best; pred_[idx]=p;
                }
                for(U bi=0;bi<nb_;++bi) {
                    U best=COST_INF; Byte winner=PRED_NONE;
                    for(U v=0;v<nv_;++v) {
                        U before=d_[di(dir,ai,m,v)],edge=arc(V_[dir][v],B_[bi]);
                        if(before==COST_INF || edge==COST_INF)continue;
                        U value=finite_add(before,edge);
                        if(value<best) {best=value;winner=Byte(v);}
                    }
                    k_[ki(dir,ai,m,bi)]=best;last_v_[ki(dir,ai,m,bi)]=winner;
                }
            }
        }
    }
    void certify_columns() {
        std::map<int,std::vector<U>> groups;
        for(U dir=0;dir<2;++dir)for(U z:Z_[dir])groups[a_.nets[z].dy].push_back(z);
        std::set<int> displacements;for(const auto& group:groups)displacements.insert(group.first);
        need(displacements==std::set<int>{-12,-4,-2,-1,1,2,4,12},"complete public vertical movement groups");
        // Geometry API is exactly (cell, dx, dy). Validate ALL raw members are
        // identical in movement, never use one lane's endpoint for another lane.
        for(const auto& group:groups)for(U z:group.second) {
            auto n=a_.nets[z]; need(n.dx==0 && n.dy==group.first && a_.source[n.to] && a_.reverse[n.to].to==z,"all raw Nets in movement group");
        }
        for(U x=0;x<W;++x) {
            tick();auto& c=columns_[x];
            for(U y=0;y<H;++y) {
                if(!a_.cells[y*W+x]) {++c.missing_cells;c.passed=false;if(c.first_bad_y<0)c.first_bad_y=int(y);}
                D fee=0;for(auto line:a_.lines)if(!line.vertical && line.site<int(y))fee=add(fee,line.fee);
                prefix_[x][y]=checked_cost(fee);
            }
            for(const auto& group:groups)for(int y=0;y<int(H);++y) {
                const int ty=y+group.first;if(ty<0 || ty>=int(H))continue;
                if(!a_.cells[U(y)*W+x])continue;
                ++c.geometry_checks;auto f=forward_(U(y)*W+x,0,group.first);
                U fee=line_fee(x,U(y),U(ty));
                if(!f.legal || f.cell!=U(ty)*W+x || f.fee!=fee) {
                    c.passed=false;++c.failed_checks;if(c.first_bad_y<0){c.first_bad_y=y;c.first_bad_dy=group.first;}
                }
            }
        }
    }
public:
    explicit ColumnTransfer(const Arch& a):a_(a) {}
    void build(Geometry forward, Geometry reverse) {
        need(!built_,"ColumnTransfer.build exactly once");forward_=std::move(forward);reverse_=std::move(reverse);
        derive_ports();build_dp();certify_columns();built_=true;
    }
    U line_fee(U x,U y,U ty) const { need(x<W&&y<H&&ty<H,"Line extent");return y<ty?prefix_[x][ty]-prefix_[x][y]:prefix_[x][y]-prefix_[x][ty]; }
    Features features(const NormalizedQuery& q) const {
        need(built_,"features requires build");Features f;f.query=q;f.status=q.status;if(!q.gate)return f;
        for(const auto& e:a_.arcs[q.n.s.port]) {
            const auto net=a_.nets[e.to];if(net.to==BAD || !net.dx)continue;
            const auto land=forward_(q.n.s.cell,net.dx,0);if(!land.legal)continue;
            need(land.cell/W==q.n.s.cell/W && a_index_[net.to]>=0,"first connector exact row/lane");
            f.first.push_back({{land.cell,net.to},e.to,net.to,e.w,land.fee,finite_add(e.w,land.fee),U(a_index_[net.to]),net.dx,side(land.cell%W,q)});
        }
        for(U z:B_) {
            auto net=a_.nets[z];U edge=arc(net.to,q.n.t.port);if(edge==COST_INF)continue;
            auto back=reverse_(q.n.t.cell,net.dx,0);if(!back.legal)continue;
            auto check=forward_(back.cell,net.dx,0);
            if(!check.legal || check.cell!=q.n.t.cell || check.fee!=back.fee)continue;
            need(back.cell/W==q.n.t.cell/W,"last connector exact row");
            f.last.push_back({{back.cell,z},z,net.to,edge,check.fee,finite_add(edge,check.fee),U(b_index_[z]),net.dx,side(back.cell%W,q)});
        }
        // No pruning, top-K or fixed-capacity truncation: every public connector.
        for(U fi=0;fi<f.first.size();++fi)for(U li=0;li<f.last.size();++li) {
            ++f.all_pairs;const auto& first=f.first[fi];const auto& last=f.last[li];
            if(first.side<0 || first.side!=last.side)continue;++f.same_side_pairs;
            U middle=k_[ki(q.direction,first.table_index,q.m,last.table_index)];if(middle==COST_INF)continue;
            ++f.finite_pairs;U line=line_fee(first.middle.cell%W,first.middle.cell/W,last.middle.cell/W);
            U value=finite_add(finite_add(first.fee,middle),finite_add(line,last.fee));
            take(f.side,value,fi,li,middle,line);take(first.side?f.right:f.left,value,fi,li,middle,line);
            if(first.middle.cell%W==last.middle.cell%W && columns_[first.middle.cell%W].passed) {
                ++f.same_column_pairs;take(f.upper,finite_add(checked_cost(q.n.fee),value),fi,li,middle,line);
            }
        }
        f.status=f.upper.present?"U_WITNESS_READY":"NO_CERTIFIED_COLUMN_PATH";return f;
    }
    Witness witness(const Features& f) const {
        need(f.upper.present && f.query.gate,"witness requires selected certified U");
        const auto& q=f.query;const auto& first=f.first[f.upper.first];const auto& last=f.last[f.upper.last];
        need(first.middle.cell%W==last.middle.cell%W && columns_[first.middle.cell%W].passed,"selected same physical certified column");
        Witness w;w.nodes.push_back(q.raw_s);
        auto append_arc=[&](U port){Node cur=w.nodes.back();U fee=arc(cur.port,port);need(fee!=COST_INF,"witness original Arc exists");w.cost=finite_add(w.cost,fee);w.nodes.push_back({cur.cell,port});++w.arc_edges;};
        auto append_net=[&](){Node cur=w.nodes.back();auto net=a_.nets[cur.port];need(net.to!=BAD,"witness original Net exists");auto land=forward_(cur.cell,net.dx,net.dy);need(land.legal,"certified witness Net unavailable is an implementation error");w.cost=finite_add(w.cost,land.fee);w.nodes.push_back({land.cell,net.to});++w.net_edges;};
        if(!same(q.raw_s,q.n.s))append_net();need(same(w.nodes.back(),q.n.s),"mandatory source witness binding");
        append_arc(first.raw_out);append_net();need(same(w.nodes.back(),first.middle),"first connector binding");
        U m=q.m;const U dir=q.direction,ai=first.table_index,bi=last.table_index;
        if(m>0) {
            Byte v=last_v_[ki(dir,ai,m,bi)];need(v<nv_,"K complete last-state witness");
            std::vector<U> outputs;
            while(true) {
                U z=Z_[dir][v],span=U(std::abs(a_.nets[z].dy));need(span>0&&span<=m,"strict predecessor displacement");
                outputs.push_back(z);Byte p=pred_[di(dir,ai,m,v)];m-=span;
                if(p==PRED_START) {need(m==0,"first DP Arc must start at horizontal input a");break;}
                need(p<nv_ && m>0,"complete positive predecessor chain");v=p;
            }
            std::reverse(outputs.begin(),outputs.end());
            for(U z:outputs){append_arc(z);append_net();}
        }
        append_arc(last.raw_out);need(same(w.nodes.back(),last.middle),"K final Arc/real y endpoint binding");
        append_net();append_arc(q.n.t.port);need(same(w.nodes.back(),q.n.t),"last connector binding");
        if(!same(q.n.t,q.raw_t))append_net();need(same(w.nodes.back(),q.raw_t),"mandatory target witness binding");
        need(w.cost==f.upper.value,"full physical path sum equals U with F exactly once");
        std::set<std::pair<U,U>> seen;
        for(Node n:w.nodes)need(n.cell<PC&&n.port<P&&a_.cells[n.cell]&&seen.emplace(n.cell,n.port).second,"complete valid nonrepeating witness");
        return w;
    }
    const std::array<ColumnCertificate,W>& certificates() const {return columns_;}
    std::array<D,4> table_bytes() const {return {D(d_.size()*sizeof(U)),D(k_.size()*sizeof(U)),D(pred_.size()),D(last_v_.size())};}
    std::array<D,4> table_capacity_bytes() const {return {D(d_.capacity()*sizeof(U)),D(k_.capacity()*sizeof(U)),D(pred_.capacity()),D(last_v_.capacity())};}
    U horizontal_inputs() const{return na_;} U horizontal_outputs() const{return nb_;} U vertical_inputs() const{return nv_;}
};
} // namespace column_transfer
