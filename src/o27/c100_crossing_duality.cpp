// Exact R15 producer for unchanged R12 query arrays. No reference/query input.
#include "c100_crossing_transfer.hpp"
#if C100_CROSSING_DUALITY
#include "c100_crossing_transfer_detail.hpp"
#include "c100_crossing_duality_detail.hpp"
#include <chrono>
#include <iostream>
#include <map>
#include <immintrin.h>

namespace pango::threshold_detail {
void verify_architecture(const Architecture&,const std::filesystem::path&);
void decode_seed(const std::filesystem::path&,std::uint16_t*);
}
namespace pango::crossing_native {
double process_cpu();
std::uint16_t finite16(std::uint32_t);
std::int32_t signed32(std::int64_t);
C100ThresholdEvent::RowMeta metadata(const std::uint16_t*);
}
namespace pango::crossing_duality_detail {
constexpr unsigned S=208,T=288,P=496,N=40,A=50;
constexpr std::uint16_t I16=65535;
std::size_t row(unsigned k,unsigned e,unsigned side,unsigned a,unsigned count){return(((std::size_t(k)*count+e)*2+side)*A+a);}
std::size_t ext(unsigned root,unsigned side,int a){if(root>=40||side>=2||a<-11||a>62)throw std::runtime_error("duality signed field key");return((std::size_t(root)*2+side)*74+unsigned(a+11))*160;}
struct First {unsigned hub;int dy;U cost;};
struct Last {unsigned hub;U cost;};
void check_core(const crossing_detail::Model& m,const c100::CoreGraph& g) {
    if(g.n_src!=208||g.n_tgt!=288||g.n_hub!=160||g.src_of_hub.size()!=160||g.hub_of_src.size()!=208||g.edge_begin.size()!=209)throw std::runtime_error("duality CoreGraph dimensions");
    for(unsigned h=0;h<160;++h)if(g.src_of_hub[h]!=unsigned(m.sc[m.hp[h]]))throw std::runtime_error("duality original hub/source map");
    for(unsigned s=0;s<208;++s){if(g.hub_of_src[s]!=(m.hub[m.sp[s]]<0?65535:unsigned(m.hub[m.sp[s]])))throw std::runtime_error("duality CoreGraph hub map");
        std::map<std::tuple<unsigned,int,int>,unsigned> best;
        for(const auto& e:m.a.arcs_from(std::uint16_t(m.sp[s])))if(const auto* n=m.a.net_from(e.target_port)){const auto key=std::make_tuple(unsigned(m.hub[n->target_port]),int(n->delta_x),int(n->delta_y));auto i=best.find(key);if(i==best.end()||e.delay<i->second)best[key]=e.delay;}
        if(g.edge_begin[s+1]-g.edge_begin[s]!=best.size())throw std::runtime_error("duality CoreGraph edge count");unsigned i=g.edge_begin[s];
        for(const auto& [key,w]:best){const auto& e=g.edges.at(i++);if(e.hub!=std::get<0>(key)||e.dx!=std::get<1>(key)||e.dy!=std::get<2>(key)||e.w!=w)throw std::runtime_error("duality CoreGraph exact edge");}
    }
}
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((noinline,optimize("no-tree-vectorize")))
#endif
void suffix_scalar(const std::uint16_t* matrix,const std::vector<Last>& incoming,std::uint16_t* out){std::fill_n(out,40,I16);for(const auto& e:incoming)for(unsigned h=0;h<40;++h)out[h]=std::uint16_t(std::min(U(out[h]),U(matrix[e.hub*48+h])+e.cost));}
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((target("avx2"),noinline))
void suffix_avx2(const std::uint16_t* matrix,const std::vector<Last>& incoming,std::uint16_t* out) {
    __m256i b0=_mm256_set1_epi16(-1),b1=b0,b2=b0;
    for(const auto& e:incoming){const auto w=_mm256_set1_epi16(short(e.cost));const auto* f=matrix+std::size_t(e.hub)*48;b0=_mm256_min_epu16(b0,_mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f)),w));b1=_mm256_min_epu16(b1,_mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f+16)),w));b2=_mm256_min_epu16(b2,_mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f+32)),w));}
    alignas(32) std::uint16_t result[48];_mm256_store_si256(reinterpret_cast<__m256i*>(result),b0);_mm256_store_si256(reinterpret_cast<__m256i*>(result+16),b1);_mm256_store_si256(reinterpret_cast<__m256i*>(result+32),b2);std::copy_n(result,40,out);
    for(unsigned h=40;h<48;++h)if(result[h]!=I16)throw std::runtime_error("duality suffix dummy lane");
}
__attribute__((target("avx2"),noinline))
void compose_avx2(const std::uint16_t* f,const std::array<std::array<std::uint16_t,48>,40>& weights,std::uint16_t* out) {
    __m256i b0=_mm256_set1_epi16(-1),b1=b0,b2=b0;
    for(unsigned h=0;h<40;++h){const auto v=_mm256_set1_epi16(short(f[h]));const auto* w=weights[h].data();b0=_mm256_min_epu16(b0,_mm256_adds_epu16(v,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(w))));b1=_mm256_min_epu16(b1,_mm256_adds_epu16(v,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(w+16))));b2=_mm256_min_epu16(b2,_mm256_adds_epu16(v,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(w+32))));}
    alignas(32) std::array<std::uint16_t,48> original;std::copy_n(f,40,original.data());std::fill(original.begin()+40,original.end(),I16);
    _mm256_store_si256(reinterpret_cast<__m256i*>(out),_mm256_max_epu16(b0,_mm256_load_si256(reinterpret_cast<const __m256i*>(original.data()))));_mm256_store_si256(reinterpret_cast<__m256i*>(out+16),_mm256_max_epu16(b1,_mm256_load_si256(reinterpret_cast<const __m256i*>(original.data()+16))));_mm256_store_si256(reinterpret_cast<__m256i*>(out+32),_mm256_max_epu16(b2,_mm256_load_si256(reinterpret_cast<const __m256i*>(original.data()+32))));
}
#endif
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((noinline,optimize("no-tree-vectorize")))
#endif
void compose_scalar(const std::uint16_t* f,const std::array<std::array<std::uint16_t,48>,40>& weights,std::uint16_t* out){for(unsigned j=0;j<40;++j){U best=I16;for(unsigned h=0;h<40;++h)best=std::min(best,U(f[h])+weights[h][j]);out[j]=crossing_native::finite16(std::max(best,U(f[j])));}std::fill_n(out+40,8,I16);}
} // namespace pango::crossing_duality_detail

namespace pango {
#if C100_CROSSING_DUALITY == 1
void C100CrossingTransfer::load_duality(const Architecture& a,const c100::CoreGraph& core,const std::filesystem::path& arch,const std::filesystem::path& seed,bool permit_avx2) {
    using namespace crossing_duality_detail;using crossing_native::finite16;using crossing_native::signed32;using crossing_native::metadata;
    if(prefix_||suffix_)throw std::runtime_error("crossing duality duplicate load");const auto start=std::chrono::steady_clock::now();const double cpu_start=crossing_native::process_cpu();double field_cpu=0;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    __builtin_cpu_init();avx2_=permit_avx2&&__builtin_cpu_supports("avx2");
#else
    (void)permit_avx2;
#endif
    {
        threshold_detail::verify_architecture(a,arch);std::vector<std::uint16_t> plus(std::size_t(208)*2*50*160);threshold_detail::decode_seed(seed,plus.data());
        crossing_detail::Model graph(a);check_core(graph,core);crossing_detail::Corridor corridor(graph);
        if(corridor.solves!=80||corridor.finite!=3200||corridor.absent)throw std::runtime_error("duality unchanged complete K");
        Adjacency forward,reverse;std::array<std::vector<First>,208> first;std::array<std::array<std::vector<Last>,288>,2> last;
        std::array<I,2> slack{};std::array<U,2> kmax{},fmax{},gmax{},starmax{};U max_edge=0;unsigned transpose_checks=0;
        for(unsigned k=0;k<2;++k){for(unsigned sign=0;sign<2;++sign){I low=INT64_MAX,high=INT64_MIN;for(unsigned p=0;p<496;++p){const I d=graph.phi[k][sign][p]-graph.phi0[k][p];low=std::min(low,d);high=std::max(high,d);}slack[k]=std::max(slack[k],high-low);}if(slack[k]!=1500)throw std::runtime_error("duality frozen radius");
            for(unsigned u=0;u<160;++u)for(const auto& e:graph.edges[u]){const U cost=graph.reduced(k,u,e);max_edge=std::max(max_edge,cost);if(k==1){forward[u].push_back({e.to,e.dy,cost,e.dy*160+int(e.to)});reverse[e.to].push_back({u,-e.dy,cost,-e.dy*160+int(u)});}}
            for(unsigned h=0;h<40;++h){small_.map[k][h]=std::uint8_t(graph.horizontal[k][h]);small_.k[k][h].fill(I16);for(unsigned j=0;j<40;++j){const U w=corridor.values[k][h][j];small_.k[k][h][j]=finite16(w);kmax[k]=std::max(kmax[k],w);}}
            for(unsigned e=0;e<496;++e){const auto p=e<208?graph.sp[e]:graph.tp[e-208];small_.phi[k][e]=signed32(graph.phi0[k][p]);for(unsigned sign=0;sign<2;++sign)small_.joint[k][sign][e]=signed32(graph.phi[k][sign][p]);}small_.top[k]=signed32(graph.top_constant[k]);small_.bottom[k]=signed32(graph.bottom_constant[k]);
            for(unsigned t=0;t<288;++t)for(const auto& e:graph.terminal[t]){const I w=12*I(e.w)+graph.phi0[k][graph.hp[e.h]]-graph.phi0[k][graph.tp[t]];if(w<0||w>=I16)throw std::runtime_error("duality final Arc range");last[k][t].push_back({e.h,U(w)});}
        }
        if(max_edge!=2870)throw std::runtime_error("duality frozen max edge/ring");
        for(unsigned u=0;u<160;++u)for(const auto& e:forward[u]){unsigned matches=0;for(const auto& r:reverse[e.hub])matches+=r.hub==u&&r.dy==-e.dy&&r.cost==e.cost;if(matches!=1)throw std::runtime_error("duality transpose cost/dy");++transpose_checks;}
        if(transpose_checks!=2752)throw std::runtime_error("duality transpose count");
        for(unsigned s=0;s<208;++s){small_.first[s]=finite16(graph.first_min[s]);if(graph.hub[graph.sp[s]]<0)for(const auto& e:a.arcs_from(std::uint16_t(graph.sp[s])))if(const auto* n=a.net_from(e.target_port)){const int u=graph.hub[n->target_port];const I w=12*I(e.delay)-I(crossing_detail::KAPPAS[1])*n->delta_x+graph.phi0[1][graph.sp[s]]-graph.phi0[1][n->target_port];if(u<0||w<0||w>=INF)throw std::runtime_error("duality first Arc+Net range");first[s].push_back({unsigned(u),n->delta_y,U(w)});}}
        for(unsigned t=0;t<288;++t)small_.last[t]=finite16(graph.last_min[t]);small_.middle=finite16(graph.middle_min);
        std::vector<std::uint16_t> fh(prefix_rows*40,I16),gh(suffix_rows*40,I16),rfield(40*2*74*160,I16),ffield(rfield.size(),I16);
        prefix_.reset(static_cast<std::uint16_t*>(::operator new[](prefix_rows*48*2,std::align_val_t(64))));suffix_.reset(static_cast<std::uint16_t*>(::operator new[](suffix_rows*48*2,std::align_val_t(64))));prefix_meta_.resize(prefix_rows);suffix_meta_.resize(suffix_rows);
        Workspace workspace(4096);
        for(unsigned root=0;root<40;++root)workspace.solve({reverse,slack[1]},graph.horizontal[1][root],rfield.data()+ext(root,0,-11));
        for(unsigned root=0;root<40;++root)workspace.solve({forward,slack[1]},graph.horizontal[1][root],ffield.data()+ext(root,0,-11));
        for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0)for(unsigned h=0;h<40;++h)fh[row(0,s,side,a0,208)*40+h]=plus[row(0,s,side,a0,208)*160+graph.horizontal[0][h]];
        for(unsigned h=0;h<40;++h)for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){const int source=graph.hub[graph.sp[s]];U best=INF;if(source>=0)best=rfield[ext(h,1-side,int(a0+1))+unsigned(source)];else for(const auto& e:first[s]){const int shifted=int(a0+1)+(side?-e.dy:e.dy);const U tail=rfield[ext(h,1-side,shifted)+e.hub];if(tail==I16)throw std::runtime_error("duality reverse target");best=std::min(best,crossing_detail::add(e.cost,tail));}fh[row(1,s,side,a0,208)*40+h]=finite16(best);}
        std::vector<std::uint16_t> matrix(160*48,I16);
        for(unsigned k=0;k<2;++k)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){U inputs_max=0,weights_max=0;for(unsigned h=0;h<40;++h){const auto* f=k==0?plus.data()+row(0,unsigned(graph.sc[graph.hp[graph.horizontal[0][h]]]),1-side,a0,208)*160:ffield.data()+ext(h,1-side,int(a0+1));for(unsigned j=0;j<160;++j){if(f[j]==I16)throw std::runtime_error("duality forward last hub");matrix[j*48+h]=f[j];inputs_max=std::max(inputs_max,U(f[j]));}}
            for(unsigned t=0;t<288;++t){for(const auto& e:last[k][t])weights_max=std::max(weights_max,e.cost);if(inputs_max+weights_max>=I16)throw std::runtime_error("duality suffix finite sum");auto* dst=gh.data()+row(k,t,side,a0,288)*40;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
                if(avx2_)suffix_avx2(matrix.data(),last[k][t],dst);else
#endif
                suffix_scalar(matrix.data(),last[k][t],dst);
            }
        }
        for(unsigned k=0;k<2;++k){for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0)for(unsigned h=0;h<40;++h)fmax[k]=std::max(fmax[k],U(fh[row(k,s,side,a0,208)*40+h]));for(unsigned t=0;t<288;++t)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0)for(unsigned h=0;h<40;++h)gmax[k]=std::max(gmax[k],U(gh[row(k,t,side,a0,288)*40+h]));if(fmax[k]+kmax[k]>=I16)throw std::runtime_error("duality F_H+K finite sum");}
        field_cpu=crossing_native::process_cpu()-cpu_start;
        for(unsigned k=0;k<2;++k)for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){const auto at=row(k,s,side,a0,208);auto* dst=prefix_.get()+at*48;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
            if(avx2_)compose_avx2(fh.data()+at*40,small_.k[k],dst);else
#endif
            compose_scalar(fh.data()+at*40,small_.k[k],dst);
            prefix_meta_[at]=metadata(dst);for(unsigned h=0;h<40;++h)starmax[k]=std::max(starmax[k],U(dst[h]));
        }
        for(unsigned k=0;k<2;++k)for(unsigned t=0;t<288;++t)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){const auto at=row(k,t,side,a0,288);auto* dst=suffix_.get()+at*48;std::copy_n(gh.data()+at*40,40,dst);std::fill_n(dst+40,8,I16);suffix_meta_[at]=metadata(dst);}
        for(unsigned k=0;k<2;++k)if(starmax[k]+gmax[k]>=I16)throw std::runtime_error("duality Fstar+G finite sum");
        unsigned count=0;for(const auto& b:a.block_gaps())if(b.horizontal_crossable){if(count>=6)throw std::runtime_error("duality G band count");bands_[count]={b.lower,b.upper};for(int y=b.lower;y<=b.upper;++y){if(band_of_y_[unsigned(y)])throw std::runtime_error("duality band overlap");band_of_y_[unsigned(y)]=std::uint8_t(count+1);}++count;}if(count!=6)throw std::runtime_error("duality G bands");
        for(unsigned y=0;y<550;++y){const auto v=a.line_crossing_delay(100,0,100,int(y));if(v>=65536||(y&&v<yline_[y-1]))throw std::runtime_error("duality Y Line prefix");yline_[y]=std::uint16_t(v);}
    } // Every graph/search/seed/compact workspace is freed before startup stop.
    startup_cpu_=crossing_native::process_cpu()-cpu_start;startup_wall_=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cerr<<"[c100-crossing-duality] retained_bytes="<<retained_bytes()<<" full_original_table_bytes=0 compact_workspaces_released=1 compact_FG_cpu_seconds="<<field_cpu<<" startup_cpu_seconds="<<startup_cpu_<<" startup_seconds="<<startup_wall_<<" path="<<(avx2_?"avx2":"scalar")<<" reverse_roots=40 forward_roots=40\n";
}
#endif
#if C100_CROSSING_DUALITY == 2
void C100CrossingTransfer::load_seedfree(const Architecture& a,const c100::CoreGraph& core,const std::filesystem::path& arch,bool permit_avx2) {
    using namespace crossing_duality_detail;using crossing_native::finite16;using crossing_native::signed32;using crossing_native::metadata;
    if(prefix_||suffix_)throw std::runtime_error("crossing duality duplicate load");const auto start=std::chrono::steady_clock::now();const double cpu_start=crossing_native::process_cpu();double field_cpu=0;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    __builtin_cpu_init();avx2_=permit_avx2&&__builtin_cpu_supports("avx2");
#else
    (void)permit_avx2;
#endif
    {
        threshold_detail::verify_architecture(a,arch);
        crossing_detail::Model graph(a);check_core(graph,core);crossing_detail::Corridor corridor(graph);
        if(corridor.solves!=80||corridor.finite!=3200||corridor.absent)throw std::runtime_error("duality unchanged complete K");
        std::array<Adjacency,2> forward,reverse;std::array<std::array<std::vector<First>,208>,2> first;std::array<std::array<std::vector<Last>,288>,2> last;
        std::array<I,2> slack{};std::array<U,2> kmax{},fmax{},gmax{},starmax{};U max_edge=0;unsigned transpose_checks=0;
        for(unsigned k=0;k<2;++k){for(unsigned sign=0;sign<2;++sign){I low=INT64_MAX,high=INT64_MIN;for(unsigned p=0;p<496;++p){const I d=graph.phi[k][sign][p]-graph.phi0[k][p];low=std::min(low,d);high=std::max(high,d);}slack[k]=std::max(slack[k],high-low);}if(slack[k]!=1500)throw std::runtime_error("duality frozen radius");
            for(unsigned u=0;u<160;++u)for(const auto& e:graph.edges[u]){const U cost=graph.reduced(k,u,e);max_edge=std::max(max_edge,cost);forward[k][u].push_back({e.to,e.dy,cost,e.dy*160+int(e.to)});reverse[k][e.to].push_back({u,-e.dy,cost,-e.dy*160+int(u)});}
            for(unsigned h=0;h<40;++h){small_.map[k][h]=std::uint8_t(graph.horizontal[k][h]);small_.k[k][h].fill(I16);for(unsigned j=0;j<40;++j){const U w=corridor.values[k][h][j];small_.k[k][h][j]=finite16(w);kmax[k]=std::max(kmax[k],w);}}
            for(unsigned e=0;e<496;++e){const auto p=e<208?graph.sp[e]:graph.tp[e-208];small_.phi[k][e]=signed32(graph.phi0[k][p]);for(unsigned sign=0;sign<2;++sign)small_.joint[k][sign][e]=signed32(graph.phi[k][sign][p]);}small_.top[k]=signed32(graph.top_constant[k]);small_.bottom[k]=signed32(graph.bottom_constant[k]);
            for(unsigned t=0;t<288;++t)for(const auto& e:graph.terminal[t]){const I w=12*I(e.w)+graph.phi0[k][graph.hp[e.h]]-graph.phi0[k][graph.tp[t]];if(w<0||w>=I16)throw std::runtime_error("duality final Arc range");last[k][t].push_back({e.h,U(w)});}
        }
        if(max_edge!=2870)throw std::runtime_error("duality frozen max edge/ring");
        for(unsigned k=0;k<2;++k)for(unsigned u=0;u<160;++u)for(const auto& e:forward[k][u]){unsigned matches=0;for(const auto& r:reverse[k][e.hub])matches+=r.hub==u&&r.dy==-e.dy&&r.cost==e.cost;if(matches!=1)throw std::runtime_error("duality transpose cost/dy");++transpose_checks;}
        if(transpose_checks!=5504)throw std::runtime_error("duality transpose count");
        for(unsigned s=0;s<208;++s){small_.first[s]=finite16(graph.first_min[s]);if(graph.hub[graph.sp[s]]<0)for(unsigned k=0;k<2;++k)for(const auto& e:a.arcs_from(std::uint16_t(graph.sp[s])))if(const auto* n=a.net_from(e.target_port)){const int u=graph.hub[n->target_port];const I w=12*I(e.delay)-I(crossing_detail::KAPPAS[k])*n->delta_x+graph.phi0[k][graph.sp[s]]-graph.phi0[k][n->target_port];if(u<0||w<0||w>=INF)throw std::runtime_error("duality first Arc+Net range");first[k][s].push_back({unsigned(u),n->delta_y,U(w)});}}
        for(unsigned t=0;t<288;++t)small_.last[t]=finite16(graph.last_min[t]);small_.middle=finite16(graph.middle_min);
        std::vector<std::uint16_t> fh(prefix_rows*40,I16),gh(suffix_rows*40,I16),rfield(2*40*2*74*160,I16),ffield(rfield.size(),I16);
        prefix_.reset(static_cast<std::uint16_t*>(::operator new[](prefix_rows*48*2,std::align_val_t(64))));suffix_.reset(static_cast<std::uint16_t*>(::operator new[](suffix_rows*48*2,std::align_val_t(64))));prefix_meta_.resize(prefix_rows);suffix_meta_.resize(suffix_rows);
        Workspace workspace(4096);
        constexpr std::size_t family=40*2*74*160;
        for(unsigned k=0;k<2;++k) {
            for(unsigned root=0;root<40;++root)workspace.solve({reverse[k],slack[k]},graph.horizontal[k][root],rfield.data()+k*family+ext(root,0,-11));
            for(unsigned root=0;root<40;++root)workspace.solve({forward[k],slack[k]},graph.horizontal[k][root],ffield.data()+k*family+ext(root,0,-11));
        }
        for(unsigned k=0;k<2;++k)for(unsigned h=0;h<40;++h)for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){const int source=graph.hub[graph.sp[s]];U best=INF;if(source>=0)best=rfield[k*family+ext(h,1-side,int(a0+1))+unsigned(source)];else for(const auto& e:first[k][s]){const int shifted=int(a0+1)+(side?-e.dy:e.dy);const U tail=rfield[k*family+ext(h,1-side,shifted)+e.hub];if(tail==I16)throw std::runtime_error("seedfree reverse target");best=std::min(best,crossing_detail::add(e.cost,tail));}fh[row(k,s,side,a0,208)*40+h]=finite16(best);}
        std::vector<std::uint16_t> matrix(160*48,I16);
        for(unsigned k=0;k<2;++k)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){U inputs_max=0,weights_max=0;for(unsigned h=0;h<40;++h){const auto* f=ffield.data()+k*family+ext(h,1-side,int(a0+1));for(unsigned j=0;j<160;++j){if(f[j]==I16)throw std::runtime_error("duality forward last hub");matrix[j*48+h]=f[j];inputs_max=std::max(inputs_max,U(f[j]));}}
            for(unsigned t=0;t<288;++t){for(const auto& e:last[k][t])weights_max=std::max(weights_max,e.cost);if(inputs_max+weights_max>=I16)throw std::runtime_error("duality suffix finite sum");auto* dst=gh.data()+row(k,t,side,a0,288)*40;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
                if(avx2_)suffix_avx2(matrix.data(),last[k][t],dst);else
#endif
                suffix_scalar(matrix.data(),last[k][t],dst);
            }
        }
        for(unsigned k=0;k<2;++k){for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0)for(unsigned h=0;h<40;++h)fmax[k]=std::max(fmax[k],U(fh[row(k,s,side,a0,208)*40+h]));for(unsigned t=0;t<288;++t)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0)for(unsigned h=0;h<40;++h)gmax[k]=std::max(gmax[k],U(gh[row(k,t,side,a0,288)*40+h]));if(fmax[k]+kmax[k]>=I16)throw std::runtime_error("duality F_H+K finite sum");}
        field_cpu=crossing_native::process_cpu()-cpu_start;
        for(unsigned k=0;k<2;++k)for(unsigned s=0;s<208;++s)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){const auto at=row(k,s,side,a0,208);auto* dst=prefix_.get()+at*48;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
            if(avx2_)compose_avx2(fh.data()+at*40,small_.k[k],dst);else
#endif
            compose_scalar(fh.data()+at*40,small_.k[k],dst);
            prefix_meta_[at]=metadata(dst);for(unsigned h=0;h<40;++h)starmax[k]=std::max(starmax[k],U(dst[h]));
        }
        for(unsigned k=0;k<2;++k)for(unsigned t=0;t<288;++t)for(unsigned side=0;side<2;++side)for(unsigned a0=0;a0<50;++a0){const auto at=row(k,t,side,a0,288);auto* dst=suffix_.get()+at*48;std::copy_n(gh.data()+at*40,40,dst);std::fill_n(dst+40,8,I16);suffix_meta_[at]=metadata(dst);}
        for(unsigned k=0;k<2;++k)if(starmax[k]+gmax[k]>=I16)throw std::runtime_error("duality Fstar+G finite sum");
        unsigned count=0;for(const auto& b:a.block_gaps())if(b.horizontal_crossable){if(count>=6)throw std::runtime_error("duality G band count");bands_[count]={b.lower,b.upper};for(int y=b.lower;y<=b.upper;++y){if(band_of_y_[unsigned(y)])throw std::runtime_error("duality band overlap");band_of_y_[unsigned(y)]=std::uint8_t(count+1);}++count;}if(count!=6)throw std::runtime_error("duality G bands");
        for(unsigned y=0;y<550;++y){const auto v=a.line_crossing_delay(100,0,100,int(y));if(v>=65536||(y&&v<yline_[y-1]))throw std::runtime_error("duality Y Line prefix");yline_[y]=std::uint16_t(v);}
    } // Every graph/search/compact workspace is freed before startup stop.
    startup_cpu_=crossing_native::process_cpu()-cpu_start;startup_wall_=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cerr<<"[c100-crossing-seedfree] retained_bytes="<<retained_bytes()<<" full_original_table_bytes=0 compact_workspaces_released=1 compact_FG_cpu_seconds="<<field_cpu<<" startup_cpu_seconds="<<startup_cpu_<<" startup_seconds="<<startup_wall_<<" path="<<(avx2_?"avx2":"scalar")<<" reverse_roots=80 forward_roots=80 seed_asset_required=0\n";
}
#endif
} // namespace pango
#endif
