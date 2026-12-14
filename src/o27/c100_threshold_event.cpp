// Frozen R11 graph/search implementation extracted into portable native source.
// R10 origin SHA3cdaf552439c2cd45b522c7fdf0e0e4bd6fa366f75b5f1dd4869443e0dd8f0a9;
// only Windows timeout clock API is replaced by equivalent steady_clock guard.
#include "c100_threshold_event.hpp"
#include "sha256.hpp"
#include "p32_identity.hpp"
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <immintrin.h>

namespace pango::threshold_detail {
using U=std::uint32_t;using I=std::int64_t;
constexpr U INF=std::numeric_limits<U>::max(),NONE=INF;
constexpr unsigned P=496,S=208,T=288,H=160,K=2,A=50,L=74;
constexpr int LOW=-11,HIGH=62;
constexpr std::array<int,K> KAPPAS={125,-125};
constexpr std::size_t FULL_VALUES=std::size_t(K)*P*2*A*H;
constexpr std::size_t EXTENDED_VALUES=std::size_t(K)*H*2*L*H;
struct Domain {
    std::array<int,P> sc{},tc{},hub{};std::vector<unsigned> sp,tp,hp;
    std::array<unsigned,H> sc_of_hub{};
    explicit Domain(const pango::Architecture& a) {
        if(a.width()!=120||a.height()!=550||a.port_count()!=P)throw std::runtime_error("architecture dimensions");
        sc.fill(-1);tc.fill(-1);hub.fill(-1);
        for(unsigned p=0;p<P;++p) {
            if(a.is_search_state_port(std::uint16_t(p))){sc[p]=int(sp.size());sp.push_back(p);}else {tc[p]=int(tp.size());tp.push_back(p);}
            if(a.reverse_net_to(std::uint16_t(p))){hub[p]=int(hp.size());hp.push_back(p);}
        }
        if(sp.size()!=S||tp.size()!=T||hp.size()!=H)throw std::runtime_error("architecture partition");
        for(unsigned h=0;h<H;++h) {
            if(sc[hp[h]]<0||sp[unsigned(sc[hp[h]])]!=hp[h])throw std::runtime_error("hub original source class");
            sc_of_hub[h]=unsigned(sc[hp[h]]);
        }
    }
};
struct PortEdge {unsigned from,to;I arc;int dx,dy;};
struct Edge {unsigned hub;int dy;U cost;int offset;};
struct Graph {
    Domain d;
    std::array<std::array<I,P>,K> phi{};
    std::array<I,K> slack{};
    std::array<std::array<std::vector<Edge>,S>,K> source;
    std::array<std::int32_t,K*P> potentials{};
    std::uint64_t bf_checks=0,phi_checks=0,first_original_edges=0,contracted_edges=0;
    std::array<unsigned,4> bf_iterations{};
    U maximum_edge=0;unsigned ring=1;
    static I floor_half(I v){return v>=0?v/2:-((-v+1)/2);}
    explicit Graph(const pango::Architecture& a):d(a) {
        std::vector<PortEdge> port_edges;
        for(unsigned p=0;p<P;++p) {
            for(const auto& e:a.arcs_from(std::uint16_t(p)))port_edges.push_back({p,e.target_port,12*I(e.delay),0,0});
            if(const auto* n=a.net_from(std::uint16_t(p))) {
                if(std::abs(int(n->delta_y))>12)throw std::runtime_error("max nominal dy");
                port_edges.push_back({p,n->target_port,0,n->delta_x,n->delta_y});
            }
        }
        for(unsigned k=0;k<K;++k) {
            std::array<std::array<I,P>,2> price{};
            for(unsigned sign=0;sign<2;++sign) {
                const int lambda=sign?125:-125;bool changed=false;
                for(unsigned iteration=0;iteration<P;++iteration) {
                    changed=false;++bf_iterations[k*2+sign];
                    for(const auto& e:port_edges) {
                        const I w=e.arc-I(KAPPAS[k])*e.dx-I(lambda)*e.dy;
                        const I next=price[sign][e.from]+w;
                        if(next<price[sign][e.to]){price[sign][e.to]=next;changed=true;}
                    }
                    if(!changed)break;
                }
                if(changed)throw std::runtime_error("fixed joint price negative cycle");
                for(const auto& e:port_edges) {
                    if(e.arc-I(KAPPAS[k])*e.dx-I(lambda)*e.dy+price[sign][e.from]-price[sign][e.to]<0)
                        throw std::runtime_error("joint BF edge inequality");++bf_checks;
                }
            }
            for(unsigned p=0;p<P;++p)phi[k][p]=floor_half(price[0][p]+price[1][p]);
            for(unsigned sign=0;sign<2;++sign) {
                I low=std::numeric_limits<I>::max(),high=std::numeric_limits<I>::min();
                for(unsigned p=0;p<P;++p){const I delta=price[sign][p]-phi[k][p];low=std::min(low,delta);high=std::max(high,delta);}
                slack[k]=std::max(slack[k],high-low);
            }
            for(const auto& e:port_edges) {
                if(e.arc-I(KAPPAS[k])*e.dx+phi[k][e.from]-phi[k][e.to]<0)throw std::runtime_error("lambda0 edge inequality");++phi_checks;
            }
            for(unsigned sc=0;sc<S;++sc) {
                const auto p=d.sp[sc];std::array<U,H> best;best.fill(INF);
                if(d.hub[p]<0&&a.reverse_net_to(std::uint16_t(p)))throw std::runtime_error("logic source-only assumption");
                for(const auto& e:a.arcs_from(std::uint16_t(p)))if(const auto* n=a.net_from(e.target_port)) {
                    const int h=d.hub[n->target_port];if(h<0)throw std::runtime_error("first Net original landing hub");
                    const I arc=12*I(e.delay)+phi[k][p]-phi[k][e.target_port];
                    const I net=-I(KAPPAS[k])*n->delta_x+phi[k][e.target_port]-phi[k][n->target_port];
                    const I cost=arc+net;
                    if(arc<0||net<0||cost>=I(INF))throw std::runtime_error("contracted nonnegative/u32 costs");
                    best[unsigned(h)]=std::min(best[unsigned(h)],U(cost));++first_original_edges;
                }
                for(unsigned h=0;h<H;++h)if(best[h]!=INF) {
                    const auto* n=a.reverse_net_to(std::uint16_t(d.hp[h]));if(!n)throw std::runtime_error("original hub Net");
                    const int dy=n->delta_y;
                    source[k][sc].push_back({h,dy,best[h],dy*int(H)+int(h)});++contracted_edges;
                    if(d.hub[p]>=0)maximum_edge=std::max(maximum_edge,best[h]);
                }
                if(source[k][sc].empty())throw std::runtime_error("empty source contracted graph");
            }
            for(unsigned endpoint=0;endpoint<P;++endpoint) {
                const I value=phi[k][endpoint<S?d.sp[endpoint]:d.tp[endpoint-S]];
                if(value<std::numeric_limits<std::int32_t>::min()||value>std::numeric_limits<std::int32_t>::max())throw std::runtime_error("potential i32 range");
                potentials[k*P+endpoint]=std::int32_t(value);
            }
        }
        while(ring<=maximum_edge) {
            if(ring>std::numeric_limits<unsigned>::max()/2)throw std::runtime_error("Dial ring overflow");ring*=2;
        }
    }
};
struct SearchStats {
    std::uint64_t settled=0,discovered=0,pushed=0,relaxed=0,stale=0,growths=0;
    U last_cost=0,largest_queue=0,maximum_value=0;int min_y=0,max_y=0;
};
struct Entry {int y;unsigned hub;U cost,next;};
struct Workspace {
    std::vector<U> distance,heads;
    std::vector<Entry> pool;
    int origin=-32;unsigned rows=64;U free_head=NONE,used=0,pending=0,current=0;
    unsigned mask;std::chrono::steady_clock::time_point started=std::chrono::steady_clock::now();
    explicit Workspace(unsigned ring):distance(std::size_t(64)*H,INF),heads(ring,NONE),mask(ring-1){}
    void reset(){std::fill(distance.begin(),distance.end(),INF);std::fill(heads.begin(),heads.end(),NONE);free_head=NONE;used=pending=current=0;}
    void ensure(int y,SearchStats& s) {
        const I low=I(y)-12,high=I(y)+12;
        if(low>=origin&&high<I(origin)+rows)return;
        unsigned next_rows=rows;I next_origin=origin;
        while(low<next_origin||high>=next_origin+next_rows) {
            if(next_rows>unsigned(std::numeric_limits<int>::max())/2)throw std::runtime_error("dense grid coordinate/allocation guard");
            next_origin-=next_rows/2;next_rows*=2;
        }
        if(next_origin<std::numeric_limits<int>::min()||next_origin+next_rows>std::numeric_limits<int>::max())throw std::runtime_error("dense signed-Y origin overflow");
        std::vector<U> grown(std::size_t(next_rows)*H,INF);
        std::copy(distance.begin(),distance.end(),grown.begin()+std::size_t(I(origin)-next_origin)*H);
        distance.swap(grown);origin=int(next_origin);rows=next_rows;++s.growths;
    }
    std::size_t index(int y,unsigned h)const {
        if(h>=H||I(y)<origin||I(y)>=I(origin)+rows)throw std::runtime_error("dense grid coordinate");
        return std::size_t(I(y)-origin)*H+h;
    }
    void push(int y,unsigned h,U cost,SearchStats& s) {
        if(pending>=2000000)throw std::runtime_error("pending entry guard: incomplete result");
        U at;
        if(free_head!=NONE){at=free_head;free_head=pool[at].next;}
        else {
            if(used>=2000000)throw std::runtime_error("entry allocation guard");at=used++;
            if(at==pool.size())pool.emplace_back();
        }
        const unsigned bucket=cost&mask;pool[at]={y,h,cost,heads[bucket]};heads[bucket]=at;
        ++pending;++s.pushed;s.largest_queue=std::max(s.largest_queue,pending);
    }
    Entry pop() {
        if(!pending)throw std::runtime_error("missing signed threshold targets");
        while(heads[current&mask]==NONE) {
            if(current==INF-1)throw std::runtime_error("unclipped Dial distance overflow");++current;
        }
        const U at=heads[current&mask];const auto result=pool[at];heads[current&mask]=result.next;
        pool[at].next=free_head;free_head=at;--pending;
        if(result.cost!=current)throw std::runtime_error("Dial ring future/current collision");return result;
    }
    SearchStats solve(const Graph& g,unsigned k,unsigned root,std::uint16_t* result) {
        reset();SearchStats s;std::array<std::array<unsigned,H>,2> completed{};
        distance[index(0,root)]=0;s.discovered=1;push(0,root,0,s);std::uint64_t remaining=2*L*H;
        while(remaining) {
            const auto item=pop();if(distance[index(item.y,item.hub)]!=item.cost){++s.stale;continue;}
            const I abs_y=item.y<0?-I(item.y):I(item.y);
            if(125*abs_y>I(item.cost)+g.slack[k])throw std::runtime_error("finite signed-Y cost-ball certificate");
            ++s.settled;s.last_cost=item.cost;s.min_y=std::min(s.min_y,item.y);s.max_y=std::max(s.max_y,item.y);
            // BOTH directions must be tested, including y=0 and negative a.
            for(unsigned side=0;side<2;++side) {
                auto& cursor=completed[side][item.hub];const I qualifying=side?I(item.y):-I(item.y);
                while(cursor<L&&I(LOW)+cursor<=qualifying) {
                    if(item.cost>=65535)throw std::runtime_error("extended target does not fit exact finite u16");
                    auto& v=result[(std::size_t(side)*L+cursor)*H+item.hub];
                    if(v!=65535)throw std::runtime_error("signed target assigned twice");v=std::uint16_t(item.cost);
                    s.maximum_value=std::max(s.maximum_value,item.cost);++cursor;--remaining;
                }
            }
            if(!remaining)break;
            ensure(item.y,s);const I base=(I(item.y)-origin)*H;
            for(const auto& e:g.source[k][g.d.sc_of_hub[item.hub]]) {
                ++s.relaxed;const std::uint64_t cost=std::uint64_t(item.cost)+e.cost;
                if(cost>=INF)throw std::runtime_error("u32 exploration arithmetic overflow");
                const I location=base+e.offset;
                auto& v=distance[std::size_t(location)];
                if(cost<v) {
                    if(v==INF){if(s.discovered>=500000)throw std::runtime_error("500k discovered guard: incomplete result");++s.discovered;}
                    v=U(cost);push(item.y+e.dy,e.hub,U(cost),s);
                }
            }
            if((s.settled&4095)==0&&std::chrono::steady_clock::now()-started>std::chrono::seconds(600))throw std::runtime_error("600s component timeout");
        }
        for(unsigned side=0;side<2;++side)for(int a=LOW;a<=0;++a)
            if(result[(std::size_t(side)*L+unsigned(a-LOW))*H+root]!=0)throw std::runtime_error("empty path qualifies only reached root");
        for(unsigned side=0;side<2;++side)for(unsigned h=0;h<H;++h) {
            std::uint16_t previous=0;
            for(unsigned a=0;a<L;++a){const auto v=result[(std::size_t(side)*L+a)*H+h];if(v==65535||v<previous)throw std::runtime_error("complete signed-threshold monotonicity");previous=v;}
        }
        return s;
    }
};

} // namespace pango::threshold_detail

namespace pango::threshold_detail {
constexpr std::size_t SEED_RAW=std::size_t(S)*2*A*H*2,SEED_HEADER=128;
constexpr const char* SEED_SHA="f656666ea349e05f3710303541859df4271540d629198e149850d0374324d880";
constexpr const char* DECODED_SHA="db2d206aa500996af6c946a2577010bcd5a46403a80a166db1b3014fee44490f";
constexpr const char* ARCH_SHA="34e0eb333372150116424342da836330ac9692132e371c90a1042bd6adc3a32d";
U u32(const std::uint8_t* p){return U(p[0])|(U(p[1])<<8)|(U(p[2])<<16)|(U(p[3])<<24);}
void verify_architecture(const Architecture& a,const std::filesystem::path& path) {
    std::vector<std::uint8_t> binding;
    for(const auto& item:p32identity::arch_files) {
        const auto hash=sha256_file(path/item.first);
        if(sha256_hex(hash)!=item.second)throw std::runtime_error("threshold original architecture SHA mismatch");
        binding.insert(binding.end(),item.first.begin(),item.first.end());binding.push_back(0);binding.insert(binding.end(),hash.begin(),hash.end());
    }
    if(sha256_hex(sha256_bytes(binding.data(),binding.size()))!=ARCH_SHA)throw std::runtime_error("threshold architecture binding");
    unsigned sc=0;
    for(unsigned p=0;p<P;++p) {
        const bool persistent=a.is_search_state_port(std::uint16_t(p));
        if(persistent&&(!a.reverse_arcs_from(std::uint16_t(p)).empty()||a.net_from(std::uint16_t(p))))throw std::runtime_error("threshold source partition");
        if(!persistent&&(!a.arcs_from(std::uint16_t(p)).empty()||a.reverse_net_to(std::uint16_t(p))))throw std::runtime_error("threshold terminal partition");
        if(persistent&&(sc>=S||p!=p32identity::canonical[sc++]))throw std::runtime_error("threshold source order");
        if(const auto* n=a.net_from(std::uint16_t(p));n&&(!a.is_search_state_port(n->target_port)||persistent))throw std::runtime_error("threshold Net endpoint");
        for(const auto& e:a.arcs_from(std::uint16_t(p)))if(!persistent||a.is_search_state_port(e.target_port))throw std::runtime_error("threshold Arc endpoint");
    }
    if(sc!=S)throw std::runtime_error("threshold source count");
}
void decode_seed(const std::filesystem::path& path,std::uint16_t* output) {
    if(std::filesystem::file_size(path)!=SEED_HEADER+SEED_RAW)throw std::runtime_error("threshold seed length");
    std::vector<std::uint8_t> encoded(SEED_HEADER+SEED_RAW);std::ifstream in(path,std::ios::binary);
    in.read(reinterpret_cast<char*>(encoded.data()),std::streamsize(encoded.size()));if(!in)throw std::runtime_error("threshold seed IO");
    if(sha256_hex(sha256_bytes(encoded.data(),encoded.size()))!=SEED_SHA)throw std::runtime_error("threshold encoded seed SHA");
    const auto* h=encoded.data();
    if(std::memcmp(h,"C1TSEED1",8)||u32(h+8)!=1||u32(h+12)!=125||u32(h+16)!=S||u32(h+20)!=2||u32(h+24)!=A||u32(h+28)!=H||u32(h+32)!=12||u32(h+36)!=SEED_RAW)
        throw std::runtime_error("threshold seed header");
    for(unsigned i=104;i<SEED_HEADER;++i)if(h[i])throw std::runtime_error("threshold seed padding");
    Sha256Digest binding{},decoded{};std::copy_n(h+40,32,binding.begin());std::copy_n(h+72,32,decoded.begin());
    if(sha256_hex(binding)!=ARCH_SHA||sha256_hex(decoded)!=DECODED_SHA)throw std::runtime_error("threshold seed header SHA binding");
    const auto* lo=h+SEED_HEADER;const auto* hi=lo+SEED_RAW/2;
    for(unsigned sc=0;sc<S;++sc)for(unsigned side=0;side<2;++side) {
        std::array<U,H> accumulator{};
        for(unsigned b=0;b<A;++b)for(unsigned hub=0;hub<H;++hub) {
            const auto at=(((std::size_t(sc)*2+side)*A+b)*H+hub);accumulator[hub]+=U(lo[at])|(U(hi[at])<<8);
            if(accumulator[hub]>=65535)throw std::runtime_error("threshold finite decoded value");output[at]=std::uint16_t(accumulator[hub]);
        }
    }
    if(sha256_bytes(output,SEED_RAW)!=decoded)throw std::runtime_error("threshold decoded seed SHA");
}
std::size_t row(unsigned k,unsigned endpoint,unsigned side,unsigned b){return(((std::size_t(k)*P+endpoint)*2+side)*A+b);}
std::size_t extended(unsigned root,unsigned side,int a) {
    if(a<LOW||a>HIGH)throw std::runtime_error("threshold first-Net signed shift");return((std::size_t(root)*2+side)*L+unsigned(a-LOW))*H;
}
struct TerminalEdge {std::uint16_t hub,cost;};
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((noinline,optimize("no-tree-vectorize")))
#endif
U sum_scalar(const std::uint16_t* f,const std::uint16_t* g) {
    U best=65535;for(unsigned h=0;h<H;++h)best=std::min(best,U(f[h])+g[h]);return best;
}
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((target("avx2"),noinline))
U sum_avx2(const std::uint16_t* f,const std::uint16_t* g) {
    __m256i best=_mm256_set1_epi16(-1);
    for(unsigned h=0;h<H;h+=16)best=_mm256_min_epu16(best,_mm256_add_epi16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f+h)),_mm256_loadu_si256(reinterpret_cast<const __m256i*>(g+h))));
    alignas(32) std::array<std::uint16_t,16> result{};_mm256_store_si256(reinterpret_cast<__m256i*>(result.data()),best);
    return *std::min_element(result.begin(),result.end());
}
// Frozen R09 sparse arithmetic; explicit target isolates it from generic code.
__attribute__((target("avx2"),noinline))
void sparse_avx2(const std::uint16_t* transposed,const std::vector<TerminalEdge>& incoming,std::uint16_t* output) {
    std::array<__m256i,10> best;
    for(auto& value:best)value=_mm256_set1_epi16(-1);
    for(const auto& e:incoming) {
        const auto weight=_mm256_set1_epi16(short(e.cost));const auto* f=transposed+std::size_t(e.hub)*H;
        for(unsigned block=0;block<10;++block){const auto fv=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f+block*16));best[block]=_mm256_min_epu16(best[block],_mm256_adds_epu16(fv,weight));}
    }
    for(unsigned block=0;block<10;++block)_mm256_storeu_si256(reinterpret_cast<__m256i*>(output+block*16),best[block]);
}
#endif
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
__attribute__((noinline,optimize("no-tree-vectorize")))
#endif
void sparse_scalar(const std::uint16_t* matrix,const std::vector<TerminalEdge>& incoming,std::uint16_t* out) {
    std::fill_n(out,H,std::uint16_t(65535));
    for(const auto& e:incoming)for(unsigned h=0;h<H;++h)out[h]=std::uint16_t(std::min(U(out[h]),U(matrix[std::size_t(e.hub)*H+h])+e.cost));
}
void meta_row(const std::uint16_t* values,C100ThresholdEvent::RowMeta& m) {
    m={65535,0,0};for(unsigned h=0;h<H;++h){if(values[h]==65535)throw std::runtime_error("threshold missing finite table value");if(values[h]<m.minimum){m.minimum=values[h];m.argmin=std::uint8_t(h);}}
}
void verify_core_graph(const Graph& g,const c100::CoreGraph& core) {
    if(core.n_src!=S||core.n_tgt!=T||core.n_hub!=H||core.src_of_hub.size()!=H||core.hub_of_src.size()!=S||core.edge_begin.size()!=S+1)throw std::runtime_error("threshold existing CoreGraph dimensions");
    for(unsigned h=0;h<H;++h)if(core.src_of_hub[h]!=g.d.sc_of_hub[h])throw std::runtime_error("threshold CoreGraph original hub mapping");
    for(unsigned sc=0;sc<S;++sc) {
        const int h=g.d.hub[g.d.sp[sc]];
        if(core.hub_of_src[sc]!=(h<0?65535:unsigned(h)))throw std::runtime_error("threshold CoreGraph source mapping");
        if(core.edge_begin[sc+1]-core.edge_begin[sc]!=g.source[0][sc].size())throw std::runtime_error("threshold CoreGraph contraction count");
        for(unsigned k=0;k<K;++k)for(unsigned i=0;i<g.source[k][sc].size();++i) {
            const auto& e=core.edges.at(core.edge_begin[sc]+i);const auto& expected=g.source[k][sc][i];
            if(e.hub!=expected.hub||e.dy!=expected.dy||12*I(e.w)-I(KAPPAS[k])*e.dx+g.phi[k][g.d.sp[sc]]-g.phi[k][g.d.hp[e.hub]]!=expected.cost)
                throw std::runtime_error("threshold CoreGraph exact contracted edge");
        }
    }
}
template<class V>void dump(const std::filesystem::path& path,const V* values,std::size_t count) {
    std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(values),std::streamsize(count*sizeof(V)));out.close();if(!out)throw std::runtime_error("threshold diagnostic write");
}
} // namespace pango::threshold_detail

namespace pango {
std::uint32_t C100ThresholdEvent::min_sum(const std::uint16_t* f,const std::uint16_t* g)const {
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    if(avx2_)return threshold_detail::sum_avx2(f,g);
#endif
    return threshold_detail::sum_scalar(f,g);
}
void C100ThresholdEvent::load(const Architecture& a,const c100::CoreGraph& core,const std::filesystem::path& arch,const std::filesystem::path& seed,bool permit_avx2) {
    using namespace threshold_detail;
    if(!table_.empty())throw std::runtime_error("threshold duplicate load");const auto started=std::chrono::steady_clock::now();
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
    __builtin_cpu_init();avx2_=permit_avx2&&__builtin_cpu_supports("avx2");
#else
    (void)permit_avx2;
#endif
    table_.assign(FULL_VALUES,65535);metadata_.resize(std::size_t(K)*P*2*A);
    {
        verify_architecture(a,arch);decode_seed(seed,table_.data());Graph graph(a);verify_core_graph(graph,core);potential_=graph.potentials;
        std::vector<std::uint16_t> fields(EXTENDED_VALUES/K,65535);Workspace workspace(graph.ring);
        for(unsigned root=0;root<H;++root)workspace.solve(graph,1,root,fields.data()+extended(root,0,LOW));
        for(unsigned sc=0;sc<S;++sc)for(unsigned side=0;side<2;++side)for(unsigned b=0;b<A;++b) {
            auto* values=table_.data()+row(1,sc,side,b)*H;const int h=graph.d.hub[graph.d.sp[sc]];
            if(h>=0)std::copy_n(fields.data()+extended(unsigned(h),side,int(b+1)),H,values);
            else for(const auto& e:graph.source[1][sc]) {
                const auto* base=fields.data()+extended(e.hub,side,int(b+1)+(side?-e.dy:e.dy));
                for(unsigned j=0;j<H;++j){if(base[j]==65535)throw std::runtime_error("threshold unassigned shifted H");const std::uint64_t value=std::uint64_t(base[j])+e.cost;if(value<values[j])values[j]=std::uint16_t(value);}
            }
        }
        std::array<U,K> fmax{},gmax{},wmax{};
        for(unsigned k=0;k<K;++k)for(unsigned sc=0;sc<S;++sc)for(unsigned side=0;side<2;++side)for(unsigned b=0;b<A;++b) {
            const auto* f=table_.data()+row(k,sc,side,b)*H;meta_row(f,metadata_[row(k,sc,side,b)]);for(unsigned h=0;h<H;++h)fmax[k]=std::max(fmax[k],U(f[h]));
        }
        std::array<std::array<std::vector<TerminalEdge>,T>,K> incoming;
        for(unsigned k=0;k<K;++k)for(unsigned tc=0;tc<T;++tc) {
            const auto target=graph.d.tp[tc];
            for(const auto& e:a.reverse_arcs_from(std::uint16_t(target))) {
                const int h=graph.d.hub[e.target_port];if(h<0){if(a.reverse_net_to(e.target_port))throw std::runtime_error("threshold source-only terminal seed");continue;}
                const I cost=12*I(e.delay)+graph.phi[k][e.target_port]-graph.phi[k][target];
                if(cost<0||cost>=65535)throw std::runtime_error("threshold finite final Arc");incoming[k][tc].push_back({std::uint16_t(h),std::uint16_t(cost)});wmax[k]=std::max(wmax[k],U(cost));
            }
            if(incoming[k][tc].empty())throw std::runtime_error("threshold empty terminal fold");
        }
        for(unsigned k=0;k<K;++k)if(std::uint64_t(fmax[k])+wmax[k]>=65535)throw std::runtime_error("threshold startup finite add wrap");
        std::vector<std::uint16_t> transposed(std::size_t(K)*2*A*H*H);
        for(unsigned k=0;k<K;++k)for(unsigned side=0;side<2;++side)for(unsigned b=0;b<A;++b) {
            auto* matrix=transposed.data()+((std::size_t(k)*2+side)*A+b)*H*H;
            for(unsigned h=0;h<H;++h){const auto* f=table_.data()+row(k,graph.d.sc_of_hub[h],1-side,b)*H;for(unsigned j=0;j<H;++j)matrix[std::size_t(j)*H+h]=f[j];}
        }
        for(unsigned k=0;k<K;++k)for(unsigned side=0;side<2;++side)for(unsigned b=0;b<A;++b) {
            const auto* matrix=transposed.data()+((std::size_t(k)*2+side)*A+b)*H*H;
            for(unsigned tc=0;tc<T;++tc) {
                auto* out=table_.data()+row(k,S+tc,side,b)*H;
#if defined(__GNUC__) && (defined(__x86_64__) || defined(__i386__))
                if(avx2_)sparse_avx2(matrix,incoming[k][tc],out);else
#endif
                sparse_scalar(matrix,incoming[k][tc],out);
                meta_row(out,metadata_[row(k,S+tc,side,b)]);for(unsigned h=0;h<H;++h)gmax[k]=std::max(gmax[k],U(out[h]));
            }
        }
        for(unsigned k=0;k<K;++k)if(std::uint64_t(fmax[k])+gmax[k]>=65535)throw std::runtime_error("threshold online F+G u16 wrap");
    }
    unsigned count=0;
    for(const auto& b:a.block_gaps())if(b.horizontal_crossable) {
        if(count>=bands_.size()||b.left!=76||b.right!=89||b.horizontal_cross_delay!=292||b.vertical_crossable||b.upper-b.lower>=50)throw std::runtime_error("threshold physical G bands");
        bands_[count]={b.lower,b.upper};for(int y=b.lower;y<=b.upper;++y){if(band_of_y_[unsigned(y)])throw std::runtime_error("threshold band overlap");band_of_y_[unsigned(y)]=std::uint8_t(count+1);}++count;
    }
    if(count!=bands_.size())throw std::runtime_error("threshold physical band count");
    for(unsigned y=0;y<550;++y){const auto line=a.line_crossing_delay(100,0,100,int(y));if(line>65535||(y&&line<yline_[y-1]))throw std::runtime_error("threshold Y Line prefix");yline_[y]=std::uint16_t(line);}
    std::cerr<<"[c100-threshold] retained_bytes="<<retained_bytes()<<" startup_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<" path="<<(avx2_?"avx2":"scalar")<<'\n';
}
std::string C100ThresholdEvent::canonical_sha256()const{return sha256_hex(sha256_bytes(table_.data(),table_.size()*2));}
std::string C100ThresholdEvent::potential_sha256()const{return sha256_hex(sha256_bytes(potential_.data(),sizeof(potential_)));}
std::string C100ThresholdEvent::metadata_sha256()const{return sha256_hex(sha256_bytes(metadata_.data(),metadata_.size()*4));}
void C100ThresholdEvent::write_diagnostic(const std::filesystem::path& path)const {
    if(std::filesystem::exists(path))throw std::runtime_error("threshold diagnostic requires fresh directory");std::filesystem::create_directories(path);
    threshold_detail::dump(path/"canonical_values.u16",table_.data(),table_.size());threshold_detail::dump(path/"potentials.i32",potential_.data(),potential_.size());threshold_detail::dump(path/"row_metadata.bin",metadata_.data(),metadata_.size());
}
} // namespace pango
