#pragma once
#include "sha256.hpp"
#include "p45_lower_identity.hpp"
#ifndef P45_NEAR_DIRECT
#define P45_NEAR_DIRECT 0
#endif
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
#if defined(P45_RANK_INDEX) && P45_RANK_INDEX
#include <string>
#include <unordered_map>
#include <utility>
#endif
namespace pango {
// Lower-bound atlas of a fixed architecture quotient graph, NOT request answers.
// A nonzero byte raises nominal+monotone-Line by <= the graph lower bound.
// Zero carries no lower-bound claim. Mandatory endpoint Nets are added by caller.
class P45LowerBound {
#if defined(P45_RANK_INDEX_TEST) && P45_RANK_INDEX_TEST
    friend struct P45RankIndexTestAccess;
#endif
    static constexpr size_t K=1097216, PAIRS=59904, CODES=256+(PAIRS+1)*4, DELTAS=CODES+K*2;
#ifdef P45_LOWER_DICT
    static constexpr size_t PROFILES=221076, DICTIONARY=DELTAS+K*3, BYTES=DICTIONARY+PROFILES*120, VERSION=3;
#else
    static constexpr size_t BYTES=DELTAS+K*120, VERSION=2;
#endif
    std::vector<uint8_t> bytes_;
#ifdef P45_LOWER_NOMINAL
    std::vector<uint8_t> nominal_;
#endif
#if defined(P45_RANK_INDEX) && P45_RANK_INDEX
    // Exact code-set shapes, not query answers. Every 8-byte pair descriptor
    // selects a shared 4096-byte code->rank map; 255 is an absent code.
    static constexpr size_t RANK_CODES=4096, RANK_SHAPES_MAX=512;
    struct alignas(8) PairRank {uint32_t base,shape_offset;};
    static_assert(sizeof(PairRank)==8);
    static_assert(RANK_SHAPES_MAX*RANK_CODES<=0xffffffffU);
    std::vector<PairRank> pair_rank_;
    std::vector<uint8_t> rank_table_;
#endif
    static uint32_t u32(const uint8_t*p){uint32_t v;std::memcpy(&v,p,4);return v;}
    static uint16_t u16(const uint8_t*p){uint16_t v;std::memcpy(&v,p,2);return v;}
    uint32_t offset(unsigned pair)const{return u32(bytes_.data()+256+pair*4);}
#if P45_NEAR_DIRECT
    // Rows whose raw endpoints are within one cell reach only nine keys per class pair,
    // once the source class fixes the first Net. Those keys get one record each, in place
    // of a chain of random reads that costs such a row several page walks and misses.
    struct NearRecord {uint32_t id,nominal;};
    std::vector<NearRecord> near_;
    int8_t near_dx_[208]{},near_dy_[208]{};
#endif
#if defined(P45_RANK_INDEX) && P45_RANK_INDEX
    void build_rank_index(){
        std::vector<PairRank> pairs(PAIRS);
        std::vector<uint8_t> ranks;
        // Bound retained rank storage and avoid transient reallocations. The
        // map of byte-string keys is loader-local and discarded afterwards.
        ranks.reserve(RANK_SHAPES_MAX*RANK_CODES);
        std::unordered_map<std::string,uint32_t> shapes;
        shapes.reserve(RANK_SHAPES_MAX);
        for(unsigned pair=0;pair<PAIRS;++pair){
            const auto begin=offset(pair),end=offset(pair+1),count=end-begin;
            if(count>=255U)throw std::runtime_error("P45 rank pair key count");
            // std::string owns the full original little-endian code bytes,
            // including embedded zeros; equality never depends on hash alone.
            std::string key(reinterpret_cast<const char*>(bytes_.data()+CODES+size_t(begin)*2),size_t(count)*2);
            const auto found=shapes.find(key);
            uint32_t shape_offset;
            if(found==shapes.end()){
                if(shapes.size()>=RANK_SHAPES_MAX)throw std::runtime_error("P45 rank shape limit");
                shape_offset=static_cast<uint32_t>(ranks.size());
                ranks.insert(ranks.end(),RANK_CODES,uint8_t(255));
                for(auto k=begin;k<end;++k){
                    const auto code=u16(bytes_.data()+CODES+size_t(k)*2);
                    ranks[shape_offset+code]=static_cast<uint8_t>(k-begin);
                }
                // Exhaust all 4096 codes once per unique shape, validating
                // both present ranks and every missing-key sentinel against
                // the original sorted code sequence.
                auto next=begin;
                for(unsigned code=0;code<RANK_CODES;++code){
                    const bool present=next<end&&u16(bytes_.data()+CODES+size_t(next)*2)==code;
                    const unsigned expected=present?next++-begin:255U;
                    if(ranks[shape_offset+code]!=expected)throw std::runtime_error("P45 rank shape mapping");
                }
                if(next!=end)throw std::runtime_error("P45 rank shape coverage");
                shapes.emplace(std::move(key),shape_offset);
            }else{
                shape_offset=found->second;
            }
            pairs[pair]={begin,shape_offset};
            // Verify every pair's actual rank and resulting lo, including all
            // reused shapes. Missing ranks are already verified for the exact
            // same byte-string code set above.
            for(auto k=begin;k<end;++k){
                const auto code=u16(bytes_.data()+CODES+size_t(k)*2);
                const auto rank=ranks[shape_offset+code];
                if(rank==255U||rank!=k-begin||pairs[pair].base+rank!=k)
                    throw std::runtime_error("P45 rank pair mapping");
            }
        }
        pair_rank_.swap(pairs);
        rank_table_.swap(ranks);
    }
#endif
  public:
    void load(){
        const char*path=std::getenv("P45_LOWER_ASSET");if(!path)throw std::runtime_error("P45_LOWER_ASSET missing");
        std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f||f.tellg()!=std::streamoff(BYTES))throw std::runtime_error("P45 lower asset size");
        bytes_.resize(BYTES);f.seekg(0);f.read(reinterpret_cast<char*>(bytes_.data()),BYTES);
        if(!f||sha256_hex(sha256_bytes(bytes_.data(),BYTES))!=p45loweridentity::sha)throw std::runtime_error("P45 lower asset identity");
        const uint32_t header[]={0x5034354c,VERSION,208,288,K,64,768,120};
        for(unsigned i=0;i<8;++i)if(u32(bytes_.data()+4*i)!=header[i])throw std::runtime_error("P45 lower header");
#ifdef P45_LOWER_DICT
        if(u32(bytes_.data()+32)!=PROFILES)throw std::runtime_error("P45 profile count");
        for(unsigned i=36;i<256;++i)if(bytes_[i])throw std::runtime_error("P45 lower padding");
        for(size_t i=0;i<K;++i)if((u32(bytes_.data()+DELTAS+3*i)&0xffffffU)>=PROFILES)throw std::runtime_error("P45 profile id");
        for(unsigned x=0;x<120;++x)if(bytes_[DICTIONARY+x])throw std::runtime_error("P45 zero profile");
#else
        for(unsigned i=32;i<256;++i)if(bytes_[i])throw std::runtime_error("P45 lower padding");
#endif
        if(offset(0)!=0||offset(PAIRS)!=K)throw std::runtime_error("P45 lower offsets");
        for(unsigned p=0;p<PAIRS;++p){auto begin=offset(p),end=offset(p+1);if(begin>end||end>K)throw std::runtime_error("P45 lower offset order");
            for(auto k=begin;k<end;++k){auto code=u16(bytes_.data()+CODES+2*k);if(code>=4096||(k>begin&&code<=u16(bytes_.data()+CODES+2*(k-1))))throw std::runtime_error("P45 lower code order");}}
#ifdef P45_LOWER_NOMINAL
        const char*np=std::getenv("P45_NEAR_NOMINAL_ASSET");if(!np)throw std::runtime_error("P45_NEAR_NOMINAL_ASSET missing");
        std::ifstream n(np,std::ios::binary|std::ios::ate);if(!n||n.tellg()!=std::streamoff(256+2*K))throw std::runtime_error("P45 near nominal size");
        nominal_.resize(256+2*K);n.seekg(0);n.read(reinterpret_cast<char*>(nominal_.data()),nominal_.size());
        if(!n||sha256_hex(sha256_bytes(nominal_.data(),nominal_.size()))!="3ca90895d43ebf36b6d8164575727184db356176b3c0814938833fd3a64a7165")throw std::runtime_error("P45 near nominal identity");
        const uint32_t nh[]={0x5034354e,1,208,288,K};
        for(unsigned i=0;i<5;++i)if(u32(nominal_.data()+4*i)!=nh[i])throw std::runtime_error("P45 near nominal header");
        for(unsigned i=20;i<256;++i)if(nominal_[i])throw std::runtime_error("P45 near nominal padding");
#endif
#if defined(P45_RANK_INDEX) && P45_RANK_INDEX
        build_rank_index();
#endif
    }
    unsigned correction(unsigned sc,unsigned tc,int sx,int dx,int dy
#ifdef P45_LOWER_NOMINAL
        ,unsigned& nominal
#endif
        )const{
#ifdef P45_LOWER_NOMINAL
        nominal=0xffffffffU;
#endif
        if(unsigned(dx+32)>=64||unsigned(dy+32)>=64)return 0;
        const unsigned pair=sc*288+tc,code=unsigned(dy+32)*64+unsigned(dx+32);
#if defined(P45_RANK_INDEX) && P45_RANK_INDEX
        const auto descriptor=pair_rank_[pair];
        const auto rank=rank_table_[descriptor.shape_offset+code];
        if(rank==255U)return 0;
        const unsigned lo=descriptor.base+rank;
#else
        unsigned lo=offset(pair),hi=offset(pair+1),end=hi;
        while(lo<hi){unsigned m=(lo+hi)/2;if(u16(bytes_.data()+CODES+2*m)<code)lo=m+1;else hi=m;}
        if(lo==end||u16(bytes_.data()+CODES+2*lo)!=code)return 0;
#endif
#ifdef P45_LOWER_NOMINAL
        nominal=u16(nominal_.data()+256+size_t(lo)*2);
#endif
#ifdef P45_LOWER_DICT
        const auto id=u32(bytes_.data()+DELTAS+size_t(lo)*3)&0xffffffU;
        return id?bytes_[DICTIONARY+size_t(id)*120+unsigned(sx)]:0U;
#else
        return bytes_[DELTAS+size_t(lo)*120+unsigned(sx)];
#endif
    }
#if P45_NEAR_DIRECT
    // first_net(source class,dx,dy) gives the Net that lands on that class, or zeros.
    template<class FirstNet>
    void build_near(FirstNet first_net){
        near_.assign(size_t(PAIRS)*9,NearRecord{0,0xffffffffU});
        for(unsigned sc=0;sc<208;++sc){
            int dx=0,dy=0;first_net(sc,dx,dy);
            near_dx_[sc]=static_cast<int8_t>(-dx-1);near_dy_[sc]=static_cast<int8_t>(-dy-1);
            for(unsigned tc=0;tc<288;++tc)for(unsigned cy=0;cy<3;++cy)for(unsigned cx=0;cx<3;++cx){
                const int kx=near_dx_[sc]+int(cx),ky=near_dy_[sc]+int(cy);
                if(unsigned(kx+32)>=64||unsigned(ky+32)>=64)continue;
                const unsigned pair=sc*288+tc,code=unsigned(ky+32)*64+unsigned(kx+32);
                const auto descriptor=pair_rank_[pair];
                const auto rank=rank_table_[descriptor.shape_offset+code];
                if(rank==255U)continue;
                const unsigned lo=descriptor.base+rank;
                near_[size_t(pair)*9+cy*3+cx]={u32(bytes_.data()+DELTAS+size_t(lo)*3)&0xffffffU,
                                               unsigned(u16(nominal_.data()+256+size_t(lo)*2))};
            }
        }
    }
    static constexpr uint32_t kNotNear=0xffffffffU;
    // The record of this key, or kNotNear outside the nine cells.
    uint32_t near_index(unsigned sc,unsigned tc,int dx,int dy)const{
        const unsigned cx=unsigned(dx-int(near_dx_[sc])),cy=unsigned(dy-int(near_dy_[sc]));
        if(cx>=3U||cy>=3U)return kNotNear;
        return uint32_t((size_t(sc)*288+tc)*9+cy*3+cx);
    }
    void prefetch_near(uint32_t index)const{__builtin_prefetch(near_.data()+index,0,1);}
    void prefetch_near_profile(uint32_t index,int sx)const{
        if(const auto id=near_[index].id)__builtin_prefetch(bytes_.data()+DICTIONARY+size_t(id)*120+unsigned(sx),0,1);
    }
    // The floor correction() gives this key and column; zero when nothing lifts.
    uint32_t near_floor(uint32_t index,int sx)const{
        const auto& record=near_[index];
        if(!record.id)return 0;
        const unsigned delta=bytes_[DICTIONARY+size_t(record.id)*120+unsigned(sx)];
        return delta?uint16_t(record.nominal+delta):0U;
    }
#endif
};
}
