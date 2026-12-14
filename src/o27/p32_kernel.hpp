#pragma once
#include "pango_graph.hpp"
#include "sha256.hpp"
#include "p32_identity.hpp"
#ifdef P45_LOWER_BOUND
#if !defined(P39_BASIS8) || !defined(P38_FULL_DOMAIN) || !defined(P36_TAIL)
#error "P45 lower descriptor reuse requires P39 full-domain plus tail"
#endif
#include "p45_lower_bound.hpp"
#endif
#ifdef P44_NEAR_CERT
#include "p44_near_factor.hpp"
#endif
#ifdef P44_LINE_CERT
#include "p44_line_certificate.hpp"
#endif
#ifdef P39_BASIS8
#include "p39_basis_data.hpp"
#endif
#ifdef P38_FULL_DOMAIN
#include "p38_x_identity.hpp"
#endif
#ifdef P38_Q6
#include "p38_q_identity.hpp"
#endif
#include <array>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
#ifdef P36_TAIL
#include "p36_identity.hpp"
#include <cstdlib>
#include <iostream>
#endif
#if defined(P38_DEFECT_G) && !defined(P36_TAIL)
#error "P38_DEFECT_G requires the P36 two-access descriptor"
#endif
#if defined(P39_BASIS8) && (!defined(P38_FULL_DOMAIN) || !defined(P36_TAIL))
#error "P39_BASIS8 requires frozen P38 full-domain tail layout"
#endif
#if defined(P49_BASIS_NO_BLOCK_BITS) && !defined(P39_BASIS8)
#error "P49_BASIS_NO_BLOCK_BITS requires the P39 basis decoder"
#endif

namespace pango {
// Approximate nominal surface plus real endpoint/monotone-Line fees.
// No claim of a legal path bound or full-graph exactness.
class P32Kernel {
#if defined(P38_FULL_DOMAIN) && defined(P38_Q6)
#error "X keeps the original 3/5 encoding; Q is a different rejected capacity"
#endif
#ifdef P38_FULL_DOMAIN
    static constexpr std::size_t kPairBytes=21760,kAssetBytes=1303511169;
    static constexpr unsigned kInnerBits=5,kTailMarker=6,kBlockCols=30,kBlockCount=720,kXOrigin=120;
#elif defined(P38_Q6)
    static constexpr std::size_t kPairBytes=18528,kAssetBytes=1109901441;
    static constexpr unsigned kInnerBits=6,kTailMarker=7;
    static constexpr unsigned kBlockCols=24,kBlockCount=576,kXOrigin=96;
#else
    static constexpr std::size_t kPairBytes=17728,kAssetBytes=1061978241;
    static constexpr unsigned kInnerBits=5,kTailMarker=6;
    static constexpr unsigned kBlockCols=24,kBlockCount=576,kXOrigin=96;
#endif
#ifdef P49_BASIS_NO_BLOCK_BITS
    static_assert(kTailMarker==6,"P49 zero bits must remain an ordinary P39 tag");
#endif
    std::vector<std::uint8_t> bytes_;
#ifdef P39_BASIS8
    P39Basis8Data basis8_;
#endif
    std::array<std::int16_t,496> target_{};
    std::array<std::uint16_t,208> source_{};
#if defined(P43_FUSED_ENDPOINTS) || defined(P43_DUAL_GEOMETRY)
    std::array<std::int16_t,496> source_class_by_port_{};
#endif
#ifdef P43_DUAL_GEOMETRY
    std::array<std::int16_t,496> peeled_target_class_{};
    std::array<std::uint16_t,496> final_source_port_{};
#endif
    struct TailBounds {int minx=32767,maxx=-32767,miny=32767,maxy=-32767;};
    std::array<TailBounds,496> tail_bounds_{};
    std::array<std::uint16_t,kBlockCount> block_offset_{};
    std::array<std::uint8_t,kBlockCount> block_bits_{};
#ifdef P38_DEFECT_G
    struct DefectBlockBand {std::int16_t lower=0,upper=-1;};
    std::array<DefectBlockBand,6> defect_block_bands_{};
    // Prefix[y] is the real horizontal-Line delay from y=0 to coordinate y.
    std::array<std::uint16_t,550> defect_yline_prefix_{};
#ifdef P49_DEFECT_ROW_COST
    // Fixed geometry only: upper half is one-based Block-band ID, lower half
    // is the cheapest same-row bypass charge. No port or request keys.
    std::array<std::uint32_t,550> defect_row_cost_{};
#endif
    unsigned defect_yline(int a,int b) const {
        const unsigned first=defect_yline_prefix_[static_cast<unsigned>(a)];
        const unsigned second=defect_yline_prefix_[static_cast<unsigned>(b)];
        return first<second?second-first:first-second;
    }
#ifdef P49_DEFECT_ROW_COST
    unsigned reference_defect_detour(int sy,int ty)const {
        const DefectBlockBand* selected=nullptr;
        for(const auto& block:defect_block_bands_)
            if(block.lower<=sy&&sy<=block.upper&&block.lower<=ty&&ty<=block.upper){selected=&block;break;}
        if(!selected)return kInfiniteDelay;
        unsigned detour=kInfiniteDelay;
        const unsigned direct_line=defect_yline(sy,ty);
        for(const int bypass_y:{int(selected->lower)-1,int(selected->upper)+1}){
            if(bypass_y<0||bypass_y>=550)continue;
            const int extra=std::abs(sy-bypass_y)+std::abs(ty-bypass_y)-std::abs(ty-sy);
            const unsigned routed_line=defect_yline(sy,bypass_y)+defect_yline(bypass_y,ty);
            if(extra<0||routed_line<direct_line)throw std::runtime_error("P49 reference detour contract");
            detour=std::min(detour,(125U*static_cast<unsigned>(extra)+6U)/12U+routed_line-direct_line);
        }
        if(detour==kInfiniteDelay)throw std::runtime_error("P49 reference bypass domain");
        return detour;
    }
    unsigned row_defect_detour(int sy,int ty)const {
        const auto first=defect_row_cost_[unsigned(sy)],second=defect_row_cost_[unsigned(ty)];
        if(!(first>>16)||((first^second)>>16))return kInfiniteDelay;
        return std::min(first&65535U,second&65535U);
    }
    void build_defect_row_cost(){
        for(unsigned y=0;y<550;++y){
            unsigned band=0;
            for(unsigned i=0;i<defect_block_bands_.size();++i){
                const auto& block=defect_block_bands_[i];
                if(block.lower<=int(y)&&int(y)<=block.upper){
                    if(band)throw std::runtime_error("P49 overlapping defect bands");
                    band=i+1;
                }
            }
            if(band){
                const auto detour=reference_defect_detour(int(y),int(y));
                if(detour>=65536U)throw std::runtime_error("P49 row detour width");
                defect_row_cost_[y]=(band<<16)|detour;
            }
        }
        // Exhaustively validate both successful and absent same-band cases.
        // Full original architecture/model SHA checks remain mandatory below.
        for(int sy=0;sy<550;++sy)for(int ty=0;ty<550;++ty)
            if(row_defect_detour(sy,ty)!=reference_defect_detour(sy,ty))
                throw std::runtime_error("P49 row detour exhaustive equivalence");
    }
#endif
#endif
    std::vector<std::uint64_t> incoming_net_bits_;
#ifdef P36_COMPACT_INCOMING
    std::array<std::uint16_t,496> incoming_slot_{};
#endif
    std::vector<std::uint8_t> short_arc_certificate_;
#ifdef P45_LOWER_BOUND
    P45LowerBound lower_bound_;
#endif
#ifdef P44_NEAR_CERT
    P44NearCertificate near_certificate_;
#endif
#ifdef P44_LINE_CERT
    P44LineCertificate line_certificate_;
#endif
    static unsigned u16(const std::uint8_t* p) {return unsigned(p[0])|(unsigned(p[1])<<8);}
#ifdef P36_TAIL
    std::vector<std::uint8_t> tail_bytes_;
    std::array<std::uint32_t,208> palette_offset_{},palette_count_{};
    std::array<std::int16_t,208> palette_base_{};
    std::array<std::uint8_t,208> palette_stride_{};
    static std::uint32_t u32(const std::uint8_t* p) {return u16(p)|(std::uint32_t(u16(p+2))<<16);}
    int original_core(std::uint32_t off,unsigned bit,unsigned bits,unsigned local) const {
#ifdef P39_BASIS8
        (void)bits;(void)local;return static_cast<int>(basis8_.evaluate(off,bit));
#else
        const auto* b=bytes_.data()+off;
        const unsigned code=(u16(b+4+(bit>>3))>>(bit&7))&((1U<<bits)-1U);
        const std::uint32_t h=u32(b);
        return std::max(48,int(h&4095)-512+(int((h>>12)&63)-32)*int(local&7)+
            (int((h>>18)&63)-32)*int(local>>3)+int(code*(h>>24)));
#endif
    }
    void load_tail() {
        const char* file=std::getenv("P36_TAIL_ASSET");
        if(!file)throw std::runtime_error("P36_TAIL_ASSET missing");
        std::ifstream f(file,std::ios::binary|std::ios::ate);
        if(!f)throw std::runtime_error("P36 tail path");
        const auto size=f.tellg();
        if(size<400879617LL||size>500000000LL)throw std::runtime_error("P36 tail size/budget");
        tail_bytes_.resize(static_cast<std::size_t>(size));f.seekg(0);f.read(reinterpret_cast<char*>(tail_bytes_.data()),size);
        if(!f||sha256_hex(sha256_bytes(tail_bytes_.data(),tail_bytes_.size()))!=p36identity::asset_sha)
            throw std::runtime_error("P36 tail SHA mismatch");
        const auto* h=tail_bytes_.data();
        if(std::memcmp(h,"P36YTV2\0",8)||u32(h+8)!=2||u32(h+12)!=2048||u32(h+16)!=208||u32(h+20)!=288||
            u32(h+24)!=std::uint32_t(-119)||u32(h+28)!=239||u32(h+32)!=12||u32(h+36)!=240||u32(h+40)!=6||
            u32(h+44)!=14||u32(h+52)!=0||u32(h+56)!=28634112||u32(h+60)!=0)
            throw std::runtime_error("P36 tail format/mapping dimensions");
        for(unsigned k=0;k<5;++k) {
            Sha256Digest digest{};std::copy_n(h+96+32*k,32,digest.begin());
            if(sha256_hex(digest)!=p32identity::arch_files[k].second)throw std::runtime_error("P36 tail architecture mismatch");
        }
        std::uint64_t next=400879617ULL,total=0;
        for(unsigned sc=0;sc<208;++sc) {
            palette_offset_[sc]=u32(h+256+8*sc);const auto encoded=u32(h+260+8*sc);
            palette_count_[sc]=encoded&65535;const unsigned base=encoded>>16;
            palette_base_[sc]=static_cast<std::int16_t>(int(base)-(base&32768?65536:0));
            if(!palette_count_[sc]||palette_count_[sc]>65535||palette_offset_[sc]!=next)
                throw std::runtime_error("P36 palette map");
            const std::uint64_t end=sc<207?u32(h+256+8*(sc+1)):tail_bytes_.size();
            if(end<next||(end-next)%palette_count_[sc])throw std::runtime_error("P36 palette stride");
            const auto stride=(end-next)/palette_count_[sc];
            if((stride!=6&&stride!=12&&stride!=24)||(stride==24&&palette_base_[sc]!=0))throw std::runtime_error("P36 palette encoding");
            palette_stride_[sc]=static_cast<std::uint8_t>(stride);next=end;total+=palette_count_[sc];
        }
        if(next!=tail_bytes_.size()||total!=u32(h+48)||h[400879616]!=0)throw std::runtime_error("P36 palette size/sentinel");
        std::cerr<<"[p36-tail] loaded=1 bytes="<<tail_bytes_.size()<<" patterns="<<total<<'\n';
    }
#endif
 public:
    struct PreparedAccess {
        std::uint32_t offset=0xffffffffU;
        std::uint32_t additive_or_value=0;
        std::uint16_t bit=0;
        std::uint8_t bits=0;
        std::uint8_t local_index=0;
#ifdef P38_DEFECT_G
        std::uint32_t defect_detour=kInfiniteDelay;
#endif
#ifdef P36_TAIL
        std::uint32_t second_offset=0xffffffffU;
        std::uint16_t second_bit=0;
        std::uint8_t second_bits=0,second_local_index=0;
#endif
    };
#if defined(P36_TAIL) && defined(P38_DEFECT_G)
    static_assert(sizeof(PreparedAccess)==24,"P38 bounded defect two-access descriptor");
#elif defined(P36_TAIL)
    static_assert(sizeof(PreparedAccess)==20,"P36 bounded two-access descriptor");
#else
    static_assert(sizeof(PreparedAccess)==12,"P32 bounded prepared access layout");
#endif
    P32Kernel(const Architecture& a,const std::filesystem::path& arch,const char* file) {
        if(a.port_count()!=496||a.search_state_port_count()!=208)throw std::runtime_error("P32 architecture dimensions");
#ifdef P36_TAIL
        if(a.width()!=120||a.height()!=550)throw std::runtime_error("P36 normalized displacement bound");
#endif
#ifdef P38_DEFECT_G
        unsigned defect_blocks=0;
        for(const auto& block:a.block_gaps()) {
            if(!block.horizontal_crossable)continue;
            if(defect_blocks>=defect_block_bands_.size()||block.left!=76||block.right!=89||
               block.horizontal_cross_delay!=292||block.vertical_crossable)
                throw std::runtime_error("P38 defect Block contract");
            defect_block_bands_[defect_blocks++]={block.lower,block.upper};
        }
        if(defect_blocks!=defect_block_bands_.size()||
           a.line_crossing_delay(76,0,90,0)!=0)
            throw std::runtime_error("P38 defect corridor contract");
        for(unsigned y=0;y<defect_yline_prefix_.size();++y) {
            const auto value=a.line_crossing_delay(100,0,100,static_cast<int>(y));
            if(value>std::numeric_limits<std::uint16_t>::max()||
               (y&&value<defect_yline_prefix_[y-1]))
                throw std::runtime_error("P38 horizontal Line prefix contract");
            defect_yline_prefix_[y]=static_cast<std::uint16_t>(value);
            if(y&&value-defect_yline_prefix_[y-1]!=
                    a.line_crossing_delay(100,static_cast<int>(y-1),100,static_cast<int>(y)))
                throw std::runtime_error("P38 horizontal Line prefix verification");
        }
#ifdef P49_DEFECT_ROW_COST
        build_defect_row_cost();
#endif
#endif
        for(const auto& item:p32identity::arch_files)
            if(sha256_hex(sha256_file(arch/item.first))!=item.second)throw std::runtime_error("P32 architecture SHA mismatch");
#ifdef P38_FULL_DOMAIN
        for(unsigned p=0;p<496;++p) {
            const bool persistent=a.is_search_state_port(p);
            if(persistent&&(!a.reverse_arcs_from(p).empty()||a.net_from(p)!=nullptr))
                throw std::runtime_error("X canonical partition contract");
            if(!persistent&&(!a.arcs_from(p).empty()||a.reverse_net_to(p)!=nullptr))
                throw std::runtime_error("X terminal partition contract");
            if(const auto* n=a.net_from(p);n&&(!a.is_search_state_port(n->target_port)||persistent))
                throw std::runtime_error("X Net endpoint contract");
            for(const auto& edge:a.arcs_from(p))if(!persistent||a.is_search_state_port(edge.target_port))
                throw std::runtime_error("X Arc endpoint contract");
        }
#endif
        target_.fill(-1);unsigned s=0,t=0;
        for(unsigned p=0;p<496;++p) {
            // Full official Port JSON SHA above binds names and their order.
            if(a.is_search_state_port(p)) {
                if(s>=208||p!=p32identity::canonical[s])throw std::runtime_error("P32 source order mismatch");
                source_[s++]=p;
#ifdef P36_COMPACT_INCOMING
                const auto slot=a.search_state_index(a.node_from(0,p));
                if(slot==kInvalidNode||slot>=208)throw std::runtime_error("P36 incoming state map");
                incoming_slot_[p]=static_cast<std::uint16_t>(slot);
#endif
            } else {
                if(!a.arcs_from(p).empty())throw std::runtime_error("P32 nonpersistent source semantics");
                target_[p]=t++;
            }
        }
        if(s!=208||t!=288)throw std::runtime_error("P32 endpoint map count");
        unsigned min_arc=65535;
        for(unsigned p=0;p<496;++p)for(const auto& edge:a.arcs_from(p))min_arc=std::min(min_arc,unsigned(edge.delay));
        if(min_arc!=48)throw std::runtime_error("P32 trend core Arc lower bound mismatch");
        unsigned direct_arc_limit=2*min_arc;
#if defined(P44_CERT3) && defined(P38_FULL_DOMAIN)
        // Canonical same-cell non-direct routes need at least two nonzero Nets
        // and three Arcs. Architecture loading and the full-domain constructor
        // above enforce that bipartition and nonzero Net displacement.
        direct_arc_limit=3*min_arc;
        if(direct_arc_limit>255U)throw std::runtime_error("P44 direct Arc certificate width");
#endif
        short_arc_certificate_.assign(208*288,0);
        for(unsigned sc=0;sc<208;++sc) {
            if(a.net_from(source_[sc]))continue;
            for(const auto& edge:a.arcs_from(source_[sc])) {
                const int tc=target_[edge.target_port];
                if(tc<0||a.reverse_net_to(edge.target_port)!=nullptr||edge.delay>direct_arc_limit)continue;
                auto& best=short_arc_certificate_[sc*288+unsigned(tc)];
                if(!best||edge.delay<best)best=static_cast<std::uint8_t>(edge.delay);
            }
        }
        // Necessary-condition ranges from every actual reverse-Net instance.
        // These include true Block redirections and boundaries, never nominal
        // span guesses. An excluded interval cannot contain an in-table core.
#ifdef P36_COMPACT_INCOMING
        incoming_net_bits_.assign((a.total_search_state_slots()+63)/64,0);
#else
        incoming_net_bits_.assign((a.total_node_slots()+63)/64,0);
#endif
        for(unsigned p=0;p<496;++p) {
            if(target_[p]>=0||!a.reverse_arcs_from(p).empty())continue;
            const auto* last=a.reverse_net_to(p);if(!last)continue;
            auto& bound=tail_bounds_[p];
            for(std::size_t cell=0;cell<a.width()*a.height();++cell) {
                if(!a.cell_exists(cell))continue;
                const auto reverse=a.reverse_net_facts(cell,last->slot);if(!reverse.reachable)continue;
                const auto source_cell=static_cast<std::size_t>(reverse.y)*a.width()+static_cast<unsigned>(reverse.x);
                const auto target=a.node_from(cell,p);
                if(a.net_destination(source_cell,last->slot)!=target||a.net_delay(source_cell,last->slot)!=reverse.delay)
                    throw std::runtime_error("P38 static reverse Net mismatch");
                const auto target_node=
#ifdef P36_COMPACT_INCOMING
                    cell*a.search_state_port_count()+incoming_slot_[p];
#else
                    a.node_from(cell,p);
#endif
                incoming_net_bits_[target_node>>6]|=std::uint64_t{1}<<(target_node&63);
                const int dx=reverse.x-int(cell%a.width()),dy=reverse.y-int(cell/a.width());
                bound.minx=std::min(bound.minx,dx);bound.maxx=std::max(bound.maxx,dx);
                bound.miny=std::min(bound.miny,dy);bound.maxy=std::max(bound.maxy,dy);
            }
        }
        unsigned offset=0;
        for(unsigned by=0;by<24;++by)for(unsigned bx=0;bx<kBlockCols;++bx){
            const unsigned index=by*kBlockCols+bx;
            const unsigned inner_x=(kXOrigin-40)/8;
            const unsigned bits=(by>=7&&by<17&&bx>=inner_x&&bx<inner_x+10)?kInnerBits:3;
            block_offset_[index]=offset;block_bits_[index]=bits;offset+=4+8*bits;
        }
        if(offset!=kPairBytes)throw std::runtime_error("P32 wide layout");
#ifdef P39_BASIS8
        basis8_.load(file);
#else
        std::ifstream f(file,std::ios::binary|std::ios::ate);
        if(!f||f.tellg()!=static_cast<std::streamoff>(kAssetBytes))throw std::runtime_error("P32 wide asset size/path");
        bytes_.resize(kAssetBytes);f.seekg(0);f.read(reinterpret_cast<char*>(bytes_.data()),bytes_.size());
        // Identity header must be regenerated from the actual wide asset before build.
#ifdef P38_FULL_DOMAIN
        if(!f||std::memcmp(bytes_.data(),"P38X35V1",8)!=0||sha256_hex(sha256_bytes(bytes_.data(),bytes_.size()))!=p38xidentity::asset_sha)
#elif defined(P38_Q6)
        if(!f||std::memcmp(bytes_.data(),"P38Q36V1",8)!=0||sha256_hex(sha256_bytes(bytes_.data(),bytes_.size()))!=p38qidentity::asset_sha)
#else
        if(!f||std::memcmp(bytes_.data(),"P32T53V1",8)!=0||sha256_hex(sha256_bytes(bytes_.data(),bytes_.size()))!=p32identity::asset_sha)
#endif
            throw std::runtime_error("P32 asset SHA/format mismatch");
#endif
#ifdef P36_TAIL
        load_tail();
#endif
#ifdef P44_LINE_CERT
        line_certificate_.load(a);
#endif
#ifdef P44_NEAR_CERT
        near_certificate_.load(a);
#endif
#ifdef P45_LOWER_BOUND
        lower_bound_.load();
#endif
    }
#if defined(P43_FUSED_ENDPOINTS) || defined(P43_DUAL_GEOMETRY)
    // The immutable port/Net mapping is already bound by the constructor's
    // architecture SHA checks. No request/result memoization is involved.
    void initialize_fused_ports(const Architecture& a) {
        source_class_by_port_.fill(-1);
        for(unsigned c=0;c<source_.size();++c)source_class_by_port_[source_[c]]=static_cast<std::int16_t>(c);
        for(unsigned p=0;p<496;++p)if(const auto* n=a.net_from(static_cast<std::uint16_t>(p)))
            source_class_by_port_[p]=source_class_by_port_[n->target_port];
#ifdef P43_DUAL_GEOMETRY
        peeled_target_class_.fill(-1);final_source_port_.fill(0xffffU);
        for(unsigned p=0;p<496;++p)if(const auto* n=a.reverse_net_to(static_cast<std::uint16_t>(p))) {
            peeled_target_class_[p]=target_[n->source_port];
            final_source_port_[p]=n->source_port;
        }
#endif
    }
    bool prepare_endpoints(const Architecture& a,const EndpointFacts& s,const EndpointFacts& t,PreparedAccess& access)const {
        PreparedQuery q;
        q.source=s.node;q.target=t.node;q.source_port=s.port;q.target_port=t.port;
        q.source_x=static_cast<std::int16_t>(s.x);q.source_y=static_cast<std::int16_t>(s.y);
        q.target_x=static_cast<std::int16_t>(t.x);q.target_y=static_cast<std::int16_t>(t.y);
        if(!a.is_search_state_port(s.port)){
            const auto net=a.first_endpoint_net_facts(s);
            q.source_net_reachable=net.reachable;
            if(net.reachable){q.source_x=static_cast<std::int16_t>(net.x);q.source_y=static_cast<std::int16_t>(net.y);q.initial_delay=net.delay;}
        }
        q.dx=q.target_x-q.source_x;q.dy=q.target_y-q.source_y;
        q.minplus_source_class=source_class_by_port_[s.port];
        // I targets are peeled in prepare(), which computes the final core
        // Line fee. The initial fee would be overwritten; do not compute it.
        if(q.source_net_reachable && s.node!=t.node && target_[t.port]>=0)
            q.line_delay=a.line_crossing_delay(q.source_x,q.source_y,q.target_x,q.target_y);
        return prepare(a,q,access);
    }
#endif
#ifdef P43_DUAL_GEOMETRY
#if !defined(P38_FULL_DOMAIN) || !defined(P42_GEOMETRY_FACTS) || !defined(P36_TAIL)
#error "P43_DUAL_GEOMETRY requires the certified full-domain geometry kernel"
#endif
    // Dedicated full-domain endpoint preparation: preserve the original node
    // identities, normalize both mandatory Nets, then compute the Line fee once.
    // No PreparedQuery is materialized, and no model/answer data are cached.
    bool prepare_geometry_endpoints(const Architecture& a,const EndpointFacts& s,
                                   const EndpointFacts& t,PreparedAccess& access)const {
#if defined(P45_RAW_NEAR_GATE) && P45_RAW_NEAR_GATE
        const bool raw_near=std::abs(s.x-t.x)<=1&&std::abs(s.y-t.y)<=1;
#endif
        access=PreparedAccess{};
        const auto resolved=[&](std::uint32_t value){access.additive_or_value=value;return true;};
        if(s.node==t.node)return resolved(0);
        const auto words=a.endpoint_geometry_words(s,t);
        const bool initial_net=target_[s.port]>=0;
        int sx=s.x,sy=s.y;
        unsigned additive=0;
        if(initial_net) {
            if(words.first==kInvalidNode)return resolved(kInfiniteDelay);
            sx=static_cast<int>(words.first&127U);
            sy=static_cast<int>((words.first>>7U)&1023U);
            additive=words.first>>17U;
        }
        const int mapped_source=source_class_by_port_[s.port];
        if(mapped_source<0||mapped_source>=208)return false;
        const unsigned sc=static_cast<unsigned>(mapped_source);
        // A real first Net may be the entire path. Test this before peeling
        // the target, including cases where its original incoming cell differs.
        if(initial_net&&sx==t.x&&sy==t.y&&source_[sc]==t.port)return resolved(additive);
        int tx=t.x,ty=t.y,tc=target_[t.port];
        if(tc<0) {
            if(words.last==kInvalidNode)return resolved(kInfiniteDelay);
            tx=static_cast<int>(words.last&127U);
            ty=static_cast<int>((words.last>>7U)&1023U);
            const unsigned fee=words.last>>17U;
            // The raw source identity is retained: a mandatory last Net with
            // empty prefix must not pay the source Net twice.
            if(tx==s.x&&ty==s.y&&final_source_port_[t.port]==s.port)return resolved(fee);
            tc=peeled_target_class_[t.port];
            if(tc<0)return false;
            additive+=fee;
        }
        const unsigned line=a.line_crossing_delay(sx,sy,tx,ty);
        return prepare_core(sc,tc,sx,sy,tx,ty,tx-sx,ty-sy,additive,line,access
#if defined(P45_RAW_NEAR_GATE) && P45_RAW_NEAR_GATE
            ,raw_near
#endif
            );
    }
#endif
    bool prepare(const Architecture& a,const PreparedQuery& q,PreparedAccess& access)const {
        access=PreparedAccess{};
        const auto resolved=[&](std::uint32_t value){access.additive_or_value=value;return true;};
        if(q.source==q.target)return resolved(0);
        // A nonpersistent port has no outgoing Arc (constructor verified).
        // No valid forced Net therefore proves no outgoing path, not a missing certificate.
        if(!q.source_net_reachable)return resolved(kInfiniteDelay);
        if(q.minplus_source_class<0||q.minplus_source_class>=208)return false;
        const unsigned sc=q.minplus_source_class;
        if(!a.is_search_state_port(q.source_port)&&q.source_x==q.target_x&&q.source_y==q.target_y&&source_[sc]==q.target_port)return resolved(q.initial_delay);
        // PreparedQuery contains the actual first-Net landing and fee.
        int tx=q.target_x,ty=q.target_y,dx=q.dx,dy=q.dy;
        unsigned additive=q.initial_delay,line=q.line_delay;
        int tc=target_[q.target_port];
        if(tc<0) {
            if(!a.reverse_arcs_from(q.target_port).empty())return false;
            // Check actual endpoint connectivity before the displacement gate.
            // A missing sole incoming Net is disconnected even outside the table.
            std::size_t cell=0;
#if defined(P42_SINGLE_FINAL_FACTS) && defined(P42_NODE_NET_FACTS) && defined(P36_TAIL) && defined(P38_FULL_DOMAIN)
            // The constructor builds/validates the legacy bitmap from these
            // exact real reverse facts. In the full-domain EF representation,
            // querying it again only repeats reachability and node division.
            if(!a.node_net_facts_active())
#endif
            {
                cell=a.cell_from_node(q.target);
            const auto incoming_index=
#ifdef P36_COMPACT_INCOMING
                cell*a.search_state_port_count()+incoming_slot_[q.target_port];
#else
                q.target;
#endif
            if((incoming_net_bits_[incoming_index>>6]&(std::uint64_t{1}<<(incoming_index&63)))==0)return resolved(kInfiniteDelay);
            const auto& b=tail_bounds_[q.target_port];
            if(b.minx>b.maxx)return resolved(kInfiniteDelay);
#ifndef P36_TAIL
            if(dx+b.maxx < -96||dx+b.minx > 95||dy+b.maxy < -96||dy+b.miny > 95)return false;
#endif
            }
#ifdef P42_NODE_NET_FACTS
#ifdef P42_GEOMETRY_FACTS
            const auto reverse=a.final_endpoint_net_facts(q.target,q.target_port,q.target_x,q.target_y);
#else
            const auto reverse=a.final_endpoint_net_facts(q.target,q.target_port);
#endif
            if(!reverse.reachable)return resolved(kInfiniteDelay);
            const auto last_source_port=reverse.port;
#else
            const auto* last=a.reverse_net_to(q.target_port);if(!last)return resolved(kInfiniteDelay);
            const auto reverse=a.reverse_net_facts(cell,last->slot);if(!reverse.reachable)return resolved(kInfiniteDelay);
            const auto last_source_port=last->source_port;
#endif
            const auto pc=static_cast<std::size_t>(reverse.y)*a.width()+static_cast<unsigned>(reverse.x);
            const auto pre=a.node_from(pc,last_source_port);const unsigned fee=reverse.delay;
            // Unique mandatory final edge, with empty prefix; never double charge.
            if(pre==q.source)return resolved(fee);
            tc=target_[last_source_port];if(tc<0)return false;
            tx=reverse.x;ty=reverse.y;
            dx=tx-q.source_x;dy=ty-q.source_y;additive+=fee;
            line=a.line_crossing_delay(q.source_x,q.source_y,tx,ty);
        }
#if defined(P45_RAW_NEAR_GATE) && P45_RAW_NEAR_GATE
        // PreparedQuery coordinates may already be first-Net normalized.
        // Gate only on the original endpoint identities retained in q.
        const auto raw_source=a.coordinates(q.source),raw_target=a.coordinates(q.target);
        const bool raw_near=std::abs(raw_source.first-raw_target.first)<=1&&
                            std::abs(raw_source.second-raw_target.second)<=1;
#endif
        return prepare_core(sc,tc,q.source_x,q.source_y,tx,ty,dx,dy,additive,line,access
#if defined(P45_RAW_NEAR_GATE) && P45_RAW_NEAR_GATE
            ,raw_near
#endif
            );
    }
  private:
    // Unchanged numerical descriptor construction, shared by both endpoint
    // routes so tail, short-Arc and defect handling cannot diverge.
    bool prepare_core(unsigned sc,int tc,int source_x,int source_y,int tx,int ty,
                      int dx,int dy,unsigned additive,unsigned line,PreparedAccess& access
#if defined(P45_RAW_NEAR_GATE) && P45_RAW_NEAR_GATE
                      ,bool raw_near
#endif
                      )const {
        const auto resolved=[&](std::uint32_t value){access.additive_or_value=value;return true;};
        if(dx < -int(kXOrigin)||dx>=int(kXOrigin)||dy < -96||dy>=96) {
#ifdef P36_TAIL
            const int ay=std::abs(dy),phase=ay%12;
            if(dx < -119||dx>119||ay<96||ay>549)return false;
#ifndef P38_FULL_DOMAIN
            if(ay<240&&(dx < -96||dx>95))return false;
#endif
            const auto row=((std::size_t(sc)*288+unsigned(tc))*239+unsigned(dx+119))*2+unsigned(dy>0);
            access.offset=static_cast<std::uint32_t>(2048+14*row);
            access.additive_or_value=additive+line;access.bits=kTailMarker;
            access.bit=static_cast<std::uint16_t>((sc<<4)|unsigned(phase));
            if(ay<240) {
                access.local_index=static_cast<std::uint8_t>((ay-84-phase)/12);
                const int by=(dy>0?1:-1)*(84+phase);
#ifndef P49_BASIS_NO_BLOCK_BITS
                const unsigned ix=unsigned(dx+int(kXOrigin)),iy=unsigned(by+96),block=(iy>>3)*kBlockCols+(ix>>3);
                access.second_bits=block_bits_[block];
                access.second_local_index=static_cast<std::uint8_t>((iy&7)*8+(ix&7));
#endif
#ifdef P39_BASIS8
                P39Basis8Data::address(sc,unsigned(tc),dx,by,access.second_offset,access.second_bit);
#else
                access.second_bit=static_cast<std::uint16_t>(access.second_bits*access.second_local_index);
                access.second_offset=static_cast<std::uint32_t>(128+(std::size_t(sc)*288+unsigned(tc))*kPairBytes+block_offset_[block]);
#endif
            } else access.local_index=static_cast<std::uint8_t>(16+(ay-240-phase)/12);
            return true;
#else
            return false;
#endif
        }
        // With no initial core Net, 0 Arcs cannot reach this distinct terminal;
        // one Arc is direct and any >=2-Arc path costs at least2*min_arc.
        if(dx==0&&dy==0) {
            const unsigned cert=short_arc_certificate_[sc*288+unsigned(tc)];
            if(cert)return resolved(additive+cert);
        }
#ifdef P44_NEAR_CERT
        unsigned exact_near_core=0;
        if(near_certificate_.predict(sc,unsigned(tc),source_x,source_y,dx,dy,exact_near_core))
            return resolved(additive+line+exact_near_core);
#endif
#ifdef P44_LINE_CERT
        std::uint32_t exact_line_core=0;
        if(line_certificate_.predict(sc,unsigned(tc),source_x,source_y,dx,dy,line,exact_line_core))
            return resolved(additive+exact_line_core);
#endif
        // tc is a terminal (Arc-output) class, disjoint from the persistent
        // source class. A peeled last Net may make raw target_port==source;
        // that is not a zero-length core and must remain a table hit.
#ifndef P49_BASIS_NO_BLOCK_BITS
        const unsigned ix=unsigned(dx+int(kXOrigin)),iy=unsigned(dy+96),index=(iy>>3)*kBlockCols+(ix>>3);
        const unsigned bits=block_bits_[index];
        const unsigned bit=bits*((iy&7)*8+(ix&7));
#endif
#ifdef P39_BASIS8
        P39Basis8Data::address(sc,unsigned(tc),dx,dy,access.offset,access.bit);
#else
        access.offset=static_cast<std::uint32_t>(128+(std::size_t(sc)*288+unsigned(tc))*kPairBytes+block_offset_[index]);
#endif
        access.additive_or_value=additive+line;
#ifndef P39_BASIS8
        access.bit=static_cast<std::uint16_t>(bit);
#elif !defined(P49_BASIS_NO_BLOCK_BITS)
        (void)bit;
#endif
#ifdef P49_BASIS_NO_BLOCK_BITS
        // P39 original_core ignores legacy block precision/local metadata.
        // Only primary bits==6 dispatches to tail; zero means ordinary basis.
        access.bits=0;
#else
        access.bits=static_cast<std::uint8_t>(bits);
#endif
#ifdef P45_LOWER_BOUND
        // P39's original_core ignores local_index in the ordinary branch.
        // Tail returned earlier and retains its original local_index semantics.
#ifdef P45_LOWER_NOMINAL
        unsigned near_nominal=0xffffffffU;
#endif
#if defined(P45_RAW_NEAR_GATE) && P45_RAW_NEAR_GATE
        access.local_index=0;
        if(raw_near)
#endif
        access.local_index=static_cast<std::uint8_t>(lower_bound_.correction(sc,unsigned(tc),source_x,dx,dy
#ifdef P45_LOWER_NOMINAL
            ,near_nominal
#endif
            ));
#elif !defined(P49_BASIS_NO_BLOCK_BITS)
        access.local_index=static_cast<std::uint8_t>((iy&7)*8+(ix&7));
#endif
#ifdef P38_DEFECT_G
        // Frozen G domain: the normalized core endpoints are on opposite sides
        // of x=76..89 and both y coordinates lie in the same real crossable
        // Block. Keep the original lookup and contract only the cross branch.
        if(dx>=-96&&dx<=95&&((source_x<76&&tx>89)||(tx<76&&source_x>89))) {
#ifdef P49_DEFECT_ROW_COST
            const unsigned detour=row_defect_detour(source_y,ty);
            if(detour!=kInfiniteDelay) {
#else
            const DefectBlockBand* defect_block=nullptr;
            for(const auto& block:defect_block_bands_) {
                if(block.lower<=source_y&&source_y<=block.upper&&
                   block.lower<=ty&&ty<=block.upper) {
                    defect_block=&block;break;
                }
            }
            if(defect_block!=nullptr) {
                unsigned detour=kInfiniteDelay;
                const int bypass_rows[2]={defect_block->lower-1,defect_block->upper+1};
                const unsigned direct_line=defect_yline(source_y,ty);
                for(const int bypass_y:bypass_rows) {
                    if(bypass_y<0||bypass_y>=550)continue;
                    const int extra=std::abs(source_y-bypass_y)+std::abs(ty-bypass_y)-std::abs(dy);
                    const unsigned routed_line=defect_yline(source_y,bypass_y)+defect_yline(bypass_y,ty);
                    if(extra<0||routed_line<direct_line)
                        throw std::runtime_error("P38 defect detour contract");
                    const unsigned candidate=(125U*static_cast<unsigned>(extra)+6U)/12U+
                                             routed_line-direct_line;
                    detour=std::min(detour,candidate);
                }
                if(detour==kInfiniteDelay)throw std::runtime_error("P38 defect bypass domain");
#endif
                const int contracted_dx=dx-(dx>0?14:-14);
#ifndef P49_BASIS_NO_BLOCK_BITS
                const unsigned second_ix=unsigned(contracted_dx+int(kXOrigin)),second_iy=unsigned(dy+96);
                const unsigned second_index=(second_iy>>3)*kBlockCols+(second_ix>>3);
                access.second_bits=block_bits_[second_index];
                access.second_local_index=static_cast<std::uint8_t>((second_iy&7)*8+(second_ix&7));
#endif
#ifdef P39_BASIS8
                P39Basis8Data::address(sc,unsigned(tc),contracted_dx,dy,
                                       access.second_offset,access.second_bit);
#else
                access.second_bit=static_cast<std::uint16_t>(access.second_bits*access.second_local_index);
                access.second_offset=static_cast<std::uint32_t>(128+(std::size_t(sc)*288+unsigned(tc))*kPairBytes+
                                                                 block_offset_[second_index]);
#endif
                access.defect_detour=detour;
            }
        }
#endif
#ifdef P45_LOWER_NOMINAL
        // Fixed-architecture nominal values, exactly equal to P39 SSE2/scalar.
        // No endpoint-pair cache: only (port classes, relative displacement).
        // Defect keeps the original two-model branch; its baseline is distinct.
        if(near_nominal!=0xffffffffU&&access.defect_detour==kInfiniteDelay){
            access.additive_or_value=additive+line+near_nominal+access.local_index;
            access.offset=0xffffffffU;return true;
        }
#endif
        // No large-model value is read here. Both addresses are within the bound
        // asset, including its final one-byte sentinel for the last code.
        return true;
    }
  public:
    // Issue the exact model-data prefetches only in the existing bounded
    // consume window. prepare() remains address-only and does not read model
    // values; evaluate() and its numerical contract are unchanged.
    void prefetch(const PreparedAccess& access)const {
#if defined(__GNUC__) || defined(__clang__)
        if(access.offset==0xffffffffU)return;
#ifdef P36_TAIL
        if(access.bits==kTailMarker) {
            const auto* tail=tail_bytes_.data()+access.offset;
            __builtin_prefetch(tail,0,1);
            __builtin_prefetch(tail+13,0,1);
            if(access.second_offset!=0xffffffffU) {
#ifdef P39_BASIS8
                basis8_.prefetch(access.second_offset,access.second_bit);
#else
                const auto* second=bytes_.data()+access.second_offset;
                __builtin_prefetch(second,0,1);
                __builtin_prefetch(second+4+(access.second_bit>>3)+1,0,1);
#endif
            }
            return;
        }
#endif
#ifdef P39_BASIS8
        basis8_.prefetch(access.offset,access.bit);
#else
        const auto* primary=bytes_.data()+access.offset;
        __builtin_prefetch(primary,0,1);
        __builtin_prefetch(primary+4+(access.bit>>3)+1,0,1);
#endif
#ifdef P38_DEFECT_G
        if(access.defect_detour!=kInfiniteDelay) {
#ifdef P39_BASIS8
            basis8_.prefetch(access.second_offset,access.second_bit);
#else
            const auto* second=bytes_.data()+access.second_offset;
            __builtin_prefetch(second,0,1);
            __builtin_prefetch(second+4+(access.second_bit>>3)+1,0,1);
#endif
        }
#endif
#else
        (void)access;
#endif
    }
    // Call only after prepare() returned true. The sentinel carries a complete
    // structural value (including INF), not an additive term or a fallback.
    std::uint32_t evaluate(const PreparedAccess& access)const {
        if(access.offset==0xffffffffU)return access.additive_or_value;
#ifdef P36_TAIL
        if(access.bits==kTailMarker) {
            const auto* b=tail_bytes_.data()+access.offset;
            const unsigned phase=access.bit&15,sc=access.bit>>4,bit=phase*6;
            const unsigned code=(u16(b+5+(bit>>3))>>(bit&7))&63;
            const int anchor=int(u16(b))+int(code*b[2]);int core=0;
            if(access.local_index<16) {
                const int low=original_core(access.second_offset,access.second_bit,access.second_bits,access.second_local_index);
                const int k=access.local_index;core=((13-k)*low+k*anchor+6)/13;
            } else {
                const unsigned pid=u16(b+3);
                if(pid>=palette_count_[sc])throw std::runtime_error("P36 dictionary index");
                const unsigned stride=palette_stride_[sc];const auto* pattern=tail_bytes_.data()+palette_offset_[sc]+stride*pid;
                int growth=palette_base_[sc];
                if(stride==6)growth+=(pattern[phase>>1]>>(4*(phase&1)))&15;
                else if(stride==12)growth+=pattern[phase];
                else {const unsigned word=u16(pattern+2*phase);growth=int(word)-(word&32768?65536:0);}
                core=anchor+int(access.local_index-16)*growth;
            }
            if(core<0)throw std::runtime_error("P36 negative core prediction");
            return static_cast<std::uint32_t>(core)+access.additive_or_value;
        }
#endif
#ifdef P36_TAIL
        const std::uint32_t predicted=static_cast<std::uint32_t>(
            original_core(access.offset,access.bit,access.bits,access.local_index));
#else
        const auto* b=bytes_.data()+access.offset;
        const unsigned code=(u16(b+4+(access.bit>>3))>>(access.bit&7))&((1U<<access.bits)-1U);
        const std::uint32_t header=std::uint32_t(b[0])|(std::uint32_t(b[1])<<8)|
                                   (std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);
        const int base=static_cast<int>(header&4095)-512;
        const int slope_x=static_cast<int>((header>>12)&63)-32;
        const int slope_y=static_cast<int>((header>>18)&63)-32;
        const int raw=base+slope_x*(access.local_index&7)+slope_y*(access.local_index>>3)+
                      static_cast<int>(code*(header>>24));
        const std::uint32_t predicted=static_cast<std::uint32_t>(std::max(48,raw));
#endif
#ifdef P38_DEFECT_G
        if(access.defect_detour!=kInfiniteDelay) {
            const std::uint32_t contracted=static_cast<std::uint32_t>(
                original_core(access.second_offset,access.second_bit,
                              access.second_bits,access.second_local_index));
            const std::uint32_t cross=contracted+292U;
            const std::uint32_t detour=predicted+access.defect_detour;
#ifdef P45_LOWER_BOUND
            // Positive delta reconstructs a valid lower bound from NOMINAL,
            // never by adding the delta to GF4's distinct numerical prediction.
            const auto lower=access.local_index?predicted+access.local_index:0U;
            return std::max(std::min(cross,detour),lower)+access.additive_or_value;
#else
            return std::min(cross,detour)+access.additive_or_value;
#endif
        }
#endif
        return predicted+access.additive_or_value
#ifdef P45_LOWER_BOUND
            +access.local_index
#endif
            ;
    }
    bool predict(const Architecture& a,const PreparedQuery& q,std::uint32_t& result)const {
        PreparedAccess access;
        if(!prepare(a,q,access))return false;
        result=evaluate(access);
        return true;
    }
};
}
