#pragma once
// Runtime-only C++17 decoder of certified research/R143/asset.hpp::FinalAsset.
// No offline graph, full fields, exact solver, or query-dependent state.
#include "pango_graph.hpp"
#include "p32_identity.hpp"
#include "p43_clock.hpp"
#include "sha256.hpp"
#include "c100_mandatory_cut_identity.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#ifndef C100_CUT_ENDPOINT_MAJOR
#define C100_CUT_ENDPOINT_MAJOR 0
#endif
#if C100_CUT_ENDPOINT_MAJOR != 0 && C100_CUT_ENDPOINT_MAJOR != 1
#error "C100_CUT_ENDPOINT_MAJOR must be 0 or 1"
#endif
#ifndef C100_CUT_DEFERRED_VALUES
#define C100_CUT_DEFERRED_VALUES 0
#endif
#if C100_CUT_DEFERRED_VALUES != 0 && C100_CUT_DEFERRED_VALUES != 1
#error "C100_CUT_DEFERRED_VALUES must be 0 or 1"
#endif
#if C100_CUT_DEFERRED_VALUES && !C100_CUT_ENDPOINT_MAJOR
#error "deferred cut values require the existing endpoint-major layout"
#endif

namespace pango {
class C100MandatoryCut {
    static constexpr unsigned width=120, height=550, ports=496, cells=3500;
    static constexpr unsigned clipping=30000, movement=12;
    static constexpr std::size_t role_offset=128+4*24;
    static constexpr std::size_t map_offset=role_offset+ports;
    static constexpr std::size_t value_offset=map_offset+width*height*2;
    static constexpr std::size_t value_count=4U*2U*cells*ports;
    struct Block { unsigned left,right,lower,upper,a,b; };
    std::array<Block,4> blocks_{};
    // Original file is validated in full before any optional value transpose.
    // Endpoint-major keeps the same metadata prefix and uint16 owner/extent.
    // Reading through char* is permitted; no uint16 alias/lifetime cast is used.
    std::vector<std::uint16_t> image_;
    bool loaded_=false;

    static void need(bool ok,const char* message) {
        if(!ok)throw std::runtime_error(message);
    }
    static std::uint32_t get32(const unsigned char* p) {
        return std::uint32_t(p[0])|(std::uint32_t(p[1])<<8U)|
               (std::uint32_t(p[2])<<16U)|(std::uint32_t(p[3])<<24U);
    }
    static std::uint64_t get64(const unsigned char* p) {
        return get32(p)|(std::uint64_t(get32(p+4))<<32U);
    }
    const unsigned char* bytes()const {
        return reinterpret_cast<const unsigned char*>(image_.data());
    }
    const std::uint16_t* map()const { return image_.data()+map_offset/2; }
    const std::uint16_t* values()const { return image_.data()+value_offset/2; }
    static bool same(const Block& a,const Block& b) {
        return a.left==b.left && a.right==b.right && a.lower==b.lower &&
               a.upper==b.upper && a.a==b.a && a.b==b.b;
    }
    static std::string digest_hex(const unsigned char* p) {
        Sha256Digest d{};
        std::copy(p,p+d.size(),d.begin());
        return sha256_hex(d);
    }
    static void check_architecture(const Architecture& a) {
        using namespace c100mandatoryidentity;
        need(a.width()==width && a.height()==height && a.port_count()==ports &&
             a.search_state_port_count()==208 && a.geometry_net_active(),
             "R146 architecture dimensions/geometry");
        // P32Kernel already SHA-checked these five files. Bind that exact list
        // to R143's canonical JSON digest without re-reading architecture files.
        std::string bundle="{";
        for(const auto& entry:p32identity::arch_files) {
            if(bundle.size()>1)bundle+=',';
            bundle+='"';bundle+=entry.first;bundle+="\":\"";
            bundle+=entry.second;bundle+='"';
        }
        bundle+='}';
        need(sha256_hex(sha256_bytes(bundle.data(),bundle.size()))==architecture_bundle_sha256,
             "R146 architecture identity binding");
        std::string names;
        names.reserve(8192);
        unsigned maximum_dy=0;
        for(unsigned p=0;p<ports;++p) {
            const auto name=a.describe_node(a.node_from(0,static_cast<std::uint16_t>(p)));
            const std::string expected=std::string("SRB_0_0/")+p32identity::ports[p];
            need(name==expected,"R146 actual raw port order");
            names+=p32identity::ports[p];names+='\0';
            need(names.size()<=8192,"R146 bounded port metadata");
            if(const auto* n=a.net_from(static_cast<std::uint16_t>(p)))
                maximum_dy=std::max(maximum_dy,unsigned(std::abs(int(n->delta_y))));
        }
        need(sha256_hex(sha256_bytes(names.data(),names.size()))==ports_sha256,
             "R146 raw port name digest");
        need(maximum_dy==movement,"R146 certified endpoint movement");
    }

  public:
    static_assert(value_offset+value_count*2==c100mandatoryidentity::model_bytes,
                  "R146 exact certified file layout");
    static_assert(value_offset%2==0 && map_offset%2==0,"R146 uint16 alignment");
    static_assert(c100mandatoryidentity::load_scratch_bound<=4U*1024U*1024U,
                  "R146 load temporary budget");
    std::size_t retained_bytes()const { return sizeof(*this)+image_.capacity()*sizeof(std::uint16_t); }

#if C100_BATCH_CORRECTION_PLAN
    // Startup-only geometry metadata. No field values or query labels copied.
    unsigned row_cut_signature(unsigned y)const {
        need(loaded_ && y<height,"R188 loaded row cut signature");
        unsigned below=0,above=0;
        for(unsigned i=0;i<blocks_.size();++i) {
            below|=unsigned(y<blocks_[i].lower)<<i;
            above|=unsigned(y>blocks_[i].upper)<<i;
        }
        return below|(above<<4U);
    }
#endif

    static const char* required_path() {
        const char* path=std::getenv("C100_MANDATORY_CUT_ASSET");
        need(path && *path,"R146 C100_MANDATORY_CUT_ASSET is required");
        need(std::filesystem::file_size(path)==c100mandatoryidentity::model_bytes,"R146 exact asset extent");
        return path;
    }

    void load(const Architecture& a) {
        using namespace c100mandatoryidentity;
        need(!loaded_ && image_.empty(),"R146 asset loaded twice");
        const char* path=required_path();
        const auto wall_started=std::chrono::steady_clock::now();
        const auto cpu_started=p43::cpu_clock();
        const std::uint16_t endian=1;
        need(*reinterpret_cast<const unsigned char*>(&endian)==1 && sizeof(std::uint16_t)==2,
             "R146 requires little-endian uint16 storage");
        check_architecture(a);
        // One final allocation, one file stream, no second full payload. Hash
        // the bytes actually retained so file mutation cannot bless bad data.
        image_.resize(model_bytes/2);
        need(retained_bytes()<=retained_limit,"R146 retained capacity exceeds 32MiB");
        std::array<char,65536> stream_buffer{};
        std::ifstream input;
        input.rdbuf()->pubsetbuf(stream_buffer.data(),std::streamsize(stream_buffer.size()));
        input.open(path,std::ios::binary);
        need(bool(input),"R146 asset open");
        char* destination=reinterpret_cast<char*>(image_.data());
        for(std::size_t at=0;at<model_bytes;) {
            const auto count=std::min<std::size_t>(1U<<20U,model_bytes-at);
            input.read(destination+at,std::streamsize(count));
            need(bool(input) && input.gcount()==std::streamsize(count),"R146 complete asset read");
            at+=count;
        }
        need(input.peek()==std::char_traits<char>::eof() && !input.bad(),"R146 asset trailing bytes/read error");
        input.close();
        need(sha256_hex(sha256_bytes(image_.data(),model_bytes))==model_sha256,"R146 asset SHA mismatch");
        const auto* h=bytes();
        const std::array<unsigned char,8> magic{{'R','1','4','3','M','O','D',0}};
        need(std::equal(magic.begin(),magic.end(),h),"R146 asset magic");
        need(get32(h+8)==1 && get32(h+12)==width && get32(h+16)==height &&
             get32(h+20)==ports && get32(h+24)==4 && get32(h+28)==clipping &&
             get32(h+32)==cells && get32(h+36)==width*height &&
             get32(h+40)==movement && get32(h+44)==ports &&
             get64(h+48)==value_count && get64(h+56)==0,"R146 header shape");
        need(sha256_hex(sha256_bytes(h,128))==header_sha256 &&
             digest_hex(h+64)==architecture_bundle_sha256 && digest_hex(h+96)==ports_sha256,
             "R146 header/architecture/port identities");
        for(unsigned i=0;i<4;++i) {
            const auto* q=h+128+24*i;
            blocks_[i]={get32(q),get32(q+4),get32(q+8),get32(q+12),get32(q+16),get32(q+20)};
            const unsigned lower=(i+1)*100;
            const Block expected{76,89,lower,lower+49,lower+19,lower+30};
            need(same(blocks_[i],expected),"R146 certified Block descriptor");
        }
        std::array<bool,4> matched{};
        for(const auto& b:a.block_gaps()) {
            need(!b.vertical_crossable,"R146 vertically crossable architecture Block");
            if(!b.horizontal_crossable || b.lower==0 || b.upper==int(height)-1)continue;
            unsigned hits=0;
            for(unsigned i=0;i<4;++i) {
                const auto& expected=blocks_[i];
                if(b.left==int(expected.left) && b.right==int(expected.right) &&
                   b.lower==int(expected.lower) && b.upper==int(expected.upper)) {
                    need(!matched[i],"R146 duplicate internal Block");matched[i]=true;++hits;
                }
            }
            need(hits==1,"R146 unexpected internal Block");
        }
        need(std::all_of(matched.begin(),matched.end(),[](bool x){return x;}),"R146 missing internal Block");
        unsigned source_count=0;
        for(unsigned p=0;p<ports;++p) {
            const unsigned role=h[role_offset+p];
            need(role<=1 && role==unsigned(a.is_search_state_port(static_cast<std::uint16_t>(p))),
                 "R146 exact 208/288 role bytes");
            source_count+=role;
        }
        need(source_count==208,"R146 source/terminal role count");
        unsigned next=0,present=0;
        for(unsigned c=0;c<width*height;++c) {
            const bool exists=a.cell_exists(c);
            present+=unsigned(exists);
            if(exists && c%width>=76 && c%width<=89) {
                need(next<cells && map()[c]==next,"R146 canonical present-cell map");
                for(const auto& b:blocks_)
                    need(c/width<b.lower || c/width>b.upper,"R146 present cell inside internal Block");
                ++next;
            } else need(map()[c]==65535U,"R146 unexpected mapped cell");
        }
        need(next==cells && present==60200,"R146 complete present-cell map/count");
        for(std::size_t i=0;i<value_count;++i)
            need(values()[i]<=clipping,"R146 clipped unsigned distance range");
#if C100_CUT_ENDPOINT_MAJOR
        std::size_t transpose_temp_bound=0;
        {
            // One permutation of the already-validated values. Each endpoint
            // owns the eight original (block,left/right) uint16 values.
            std::vector<std::uint16_t> transposed(image_.size());
            transpose_temp_bound=transposed.capacity()*sizeof(std::uint16_t)+sizeof(transposed);
            std::copy_n(image_.data(),value_offset/2,transposed.data());
            const auto* old=values();auto* packed=transposed.data()+value_offset/2;
            constexpr std::size_t endpoints=std::size_t(cells)*ports;
            for(std::size_t e=0;e<endpoints;++e)for(unsigned b=0;b<4;++b) {
                packed[e*8+2*b]=old[std::size_t(2*b)*endpoints+e];
                packed[e*8+2*b+1]=old[std::size_t(2*b+1)*endpoints+e];
            }
            image_.swap(transposed);
        } // release the original plane owner before the first query
        need(retained_bytes()<=retained_limit,"R146 retained capacity exceeds 32MiB");
#endif
        loaded_=true;
        const auto cpu_finished=p43::cpu_clock();
        need(cpu_started!=std::clock_t(-1) && cpu_finished!=std::clock_t(-1),"R146 startup CPU clock");
        std::cerr<<"[c100-r146] mandatory_cut=1 active=1 retained_bytes="<<retained_bytes()
                 <<" retained_limit_bytes="<<retained_limit<<" load_scratch_bound="<<(load_scratch_bound
#if C100_CUT_ENDPOINT_MAJOR
                    +transpose_temp_bound
#endif
                    )
                 <<" model_sha256="<<model_sha256<<" model_bytes="<<model_bytes
                 <<" header_sha256="<<header_sha256<<'\n';
#if C100_CUT_ENDPOINT_MAJOR
        std::cerr<<"[c100-cut-layout] endpoint_major=1 values_per_endpoint=8 endpoint_bytes=16"
                 <<" retained_value_bytes="<<value_count*2<<" transpose_temp_bound="<<transpose_temp_bound
                 <<" original_plane_owner_released=1 original_asset_SHA_validated_before_transpose=1\n";
#endif
        std::cerr<<"[c100-r146-load] load_cpu_seconds="<<double(cpu_finished-cpu_started)/CLOCKS_PER_SEC
                 <<" load_wall_seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-wall_started).count()<<'\n';
    }

    // Read-only K0 extension. Each block is an independent bound on the SAME
    // path. Take max across blocks, never their sum; mandatory F is added once.
    // The original single-Block eligible/lower and all P callers stay unchanged.
    struct MultiCutBound { unsigned block=0,direction=0;std::uint32_t left=0,right=0,core=0; };
    struct MultiCutResult {
        bool has_lower=false;
        unsigned count=0,mask=0,selected=0;
        std::uint32_t lower=0,all_cut_lower=0;
        std::array<MultiCutBound,4> cuts{};
    };
#if C100_CUT_DEFERRED_VALUES
    // Current-query transport only. A published lane holds one record returned
    // by prepare_multi_cut; unused ring lanes remain uninitialized and unread.
    struct PreparedMultiCut {std::uint32_t source,target,mandatory,mask;};
    static_assert(sizeof(PreparedMultiCut)==16,"bounded K0 endpoint/mask/F transport");
    static_assert(std::size_t(cells)*ports<0xffffffffU,"K0 endpoint index fits u32");
    PreparedMultiCut prepare_multi_cut(unsigned s,unsigned sp,unsigned t,unsigned tp,
                                       std::uint32_t mandatory)const {
        need(loaded_ && s<width*height && t<width*height && sp<ports && tp<ports &&
             mandatory<kInfiniteDelay,"K0 normalized cell/raw-port/F extent");
        PreparedMultiCut access{};
        const unsigned sx=s%width,sy=s/width,tx=t%width,ty=t/width;
        if(sx<76 || sx>89 || tx<76 || tx>89)return access;
        const unsigned lo=std::min(sy,ty),hi=std::max(sy,ty);
        for(unsigned b=0;b<blocks_.size();++b)
            if(lo<blocks_[b].lower && hi>blocks_[b].upper)access.mask|=1U<<b;
        if(!access.mask)return access;
        need(bytes()[role_offset+sp]==1 && bytes()[role_offset+tp]==0 &&
             map()[s]!=65535U && map()[t]!=65535U,"K0 normalized roles/present endpoints");
        access.source=std::uint32_t(std::size_t(map()[s])*ports+sp);
        access.target=std::uint32_t(std::size_t(map()[t])*ports+tp);
        access.mandatory=mandatory;
        for(unsigned b=0;b<blocks_.size();++b)if(access.mask&(1U<<b)) {
            const auto& block=blocks_[b];const bool up=sy<block.lower;
            need((up && ty>block.upper) || (sy>block.upper && ty<block.lower),"K0 same-cut opposite-side direction");
        }
        // No values() access before publication: only original eligibility,
        // role/map and same-cut direction validation has happened here.
        return access;
    }
    void prefetch_multi_cut(const PreparedMultiCut& access)const {
        // Called only for a nonempty record returned by prepare_multi_cut.
        // The loaded immutable owner outlives the complete nine-slot batch.
        __builtin_prefetch(values()+std::size_t(access.source)*8,0,1);
        __builtin_prefetch(values()+std::size_t(access.target)*8,0,1);
    }
    std::uint32_t consume_multi_cut(const PreparedMultiCut& access)const {
        const auto* source=values()+std::size_t(access.source)*8;
        const auto* target=values()+std::size_t(access.target)*8;
        std::uint32_t maximum=0;unsigned remaining=access.mask;
        while(remaining) {
            const unsigned b=unsigned(__builtin_ctz(remaining));remaining&=remaining-1;
            const unsigned at=2*b;
            const auto left=std::uint32_t(source[at])+std::uint32_t(target[at]);
            const auto right=std::uint32_t(source[at+1])+std::uint32_t(target[at+1]);
            maximum=std::max(maximum,std::min(left,right));
        }
        const auto full=std::uint64_t(access.mandatory)+maximum;
        need(full<kInfiniteDelay,"K0 mandatory plus maximum cut bound overflow");
        return std::uint32_t(full);
    }
#endif
    MultiCutResult multi_lower(unsigned s,unsigned sp,unsigned t,unsigned tp,
                               std::uint32_t mandatory)const {
        need(loaded_ && s<width*height && t<width*height && sp<ports && tp<ports &&
             mandatory<kInfiniteDelay,"K0 normalized cell/raw-port/F extent");
        MultiCutResult result;
        const unsigned sx=s%width,sy=s/width,tx=t%width,ty=t/width;
        if(sx<76 || sx>89 || tx<76 || tx>89)return result;
        const unsigned lo=std::min(sy,ty),hi=std::max(sy,ty);
        for(unsigned b=0;b<blocks_.size();++b)
            if(lo<blocks_[b].lower && hi>blocks_[b].upper) {
                result.cuts[result.count++].block=b;result.mask|=1U<<b;
            }
        if(!result.count)return result;
        need(bytes()[role_offset+sp]==1 && bytes()[role_offset+tp]==0 &&
             map()[s]!=65535U && map()[t]!=65535U,"K0 normalized roles/present endpoints");
        const auto source=std::size_t(map()[s])*ports+sp;
        const auto target=std::size_t(map()[t])*ports+tp;
#if C100_CUT_ENDPOINT_MAJOR
        const auto* source_values=values()+source*8;
        const auto* target_values=values()+target*8;
#endif
        std::uint32_t maximum=0;
        for(unsigned i=0;i<result.count;++i) {
            auto& c=result.cuts[i];const auto& b=blocks_[c.block];
            const bool up=sy<b.lower;
            need((up && ty>b.upper) || (sy>b.upper && ty<b.lower),"K0 same-cut opposite-side direction");
            c.direction=up?0U:1U;
            // The retained load already checked every uint16 value <= 30000.
#if C100_CUT_ENDPOINT_MAJOR
            const unsigned at=2*c.block;
            c.left=std::uint32_t(source_values[at])+std::uint32_t(target_values[at]);
            c.right=std::uint32_t(source_values[at+1])+std::uint32_t(target_values[at+1]);
#else
            const auto* left=values()+std::size_t(c.block)*2*cells*ports;
            const auto* right=left+std::size_t(cells)*ports;
            c.left=std::uint32_t(left[source])+std::uint32_t(left[target]);
            c.right=std::uint32_t(right[source])+std::uint32_t(right[target]);
#endif
            c.core=std::min(c.left,c.right);
            if(i==0 || c.core>maximum){maximum=c.core;result.selected=c.block;}
        }
        const auto full=std::uint64_t(mandatory)+maximum;
        need(full<kInfiniteDelay,"K0 mandatory plus maximum cut bound overflow");
        result.all_cut_lower=std::uint32_t(full);
        // A single cut is audit/control only; it cannot alter the original P.
        result.has_lower=result.count>=2;
        if(result.has_lower)result.lower=result.all_cut_lower;
        return result;
    }

    // Exactly the certified single-Block strict normalized vertical domain.
    int eligible(int sx,int sy,int tx,int ty)const {
        need(loaded_,"R146 unloaded asset");
        if(unsigned(sx)>=width || unsigned(tx)>=width || unsigned(sy)>=height || unsigned(ty)>=height)
            return -1;
        if(sx<76 || sx>89 || tx<76 || tx>89)return -1;
        const unsigned lo=unsigned(std::min(sy,ty)),hi=unsigned(std::max(sy,ty));
        int selected=-1;
        for(unsigned i=0;i<4;++i)if(lo<blocks_[i].lower && hi>blocks_[i].upper) {
            if(selected>=0)return -1;
            selected=int(i);
        }
        if(selected>=0)
            need(map()[unsigned(sy)*width+unsigned(sx)]!=65535U &&
                 map()[unsigned(ty)*width+unsigned(tx)]!=65535U,"R146 gated endpoint absent");
        return selected;
    }

    std::uint32_t lower(unsigned block,unsigned s,unsigned sp,unsigned t,unsigned tp,
                        std::uint32_t mandatory)const {
        need(loaded_ && block<4 && s<width*height && t<width*height && sp<ports && tp<ports,
             "R146 lower-bound indices");
        need(eligible(int(s%width),int(s/width),int(t%width),int(t/width))==int(block) &&
             bytes()[role_offset+sp]==1 && bytes()[role_offset+tp]==0,
             "R146 same-Block normalized raw endpoint contract");
        const auto source=std::size_t(map()[s])*ports+sp;
        const auto target=std::size_t(map()[t])*ports+tp;
#if C100_CUT_ENDPOINT_MAJOR
        const auto* source_values=values()+source*8+2*block;
        const auto* target_values=values()+target*8+2*block;
        const auto core=std::min(std::uint32_t(source_values[0])+target_values[0],
                                 std::uint32_t(source_values[1])+target_values[1]);
#else
        const auto* left=values()+std::size_t(block)*2*cells*ports;
        const auto* right=left+std::size_t(cells)*ports;
        const auto core=std::min(std::uint32_t(left[source])+left[target],
                                 std::uint32_t(right[source])+right[target]);
#endif
        const auto full=std::uint64_t(mandatory)+core;
        need(full<kInfiniteDelay,"R146 mandatory plus cut bound overflow");
        return static_cast<std::uint32_t>(full);
    }
};
} // namespace pango
