#pragma once
#include "pango_graph.hpp"
#include "p40_port_key.hpp"
#include <array>
#include <string_view>
#include <vector>
#ifdef P46_ENDPOINT_SSE
#include <emmintrin.h>
#endif
#if defined(C100_CORE) && !defined(C100_ENDPOINT_VECTOR)
#if defined(__SSE2__) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define C100_ENDPOINT_VECTOR 1   // C100 builds: vector parse of canonical endpoints of padded rows
#else
#define C100_ENDPOINT_VECTOR 0
#endif
#endif
#if defined(C100_ENDPOINT_VECTOR) && C100_ENDPOINT_VECTOR
#include <cstring>
#include <emmintrin.h>
#include <immintrin.h>
#endif

#ifndef P43_PORT_HASH_BITS
#define P43_PORT_HASH_BITS 13
#endif

namespace pango::p43 {
// Collision-free for all 496 architecture port names, not a query cache.
// The one-probe mapping is verified at startup against the loaded architecture.
// Exact packed keys include the byte length; every miss uses the original
// parser, preserving invalid-input diagnostics and noncanonical syntax.
class EndpointParser {
    const Architecture& a_;
    // Searched: one to one on all 496 names without their lengths, and the 336 names legal in a request
    // fall in 36 cache lines of the table, so parsing keeps little of the first-level cache.
    static constexpr unsigned hash_bits_=12;
    static constexpr std::uint64_t multiplier_=0x4092001100800811ULL;
    static constexpr std::uint64_t name_bytes_=0x00ffffffffffffffULL;
    std::array<std::uint16_t,1U<<hash_bits_> ports_{};
    std::vector<std::uint64_t> keys_;
    // Cell-existence bitset (60,200 cells -> 7.5 KB, stays in L1); same
    // answers as Architecture::cell_exists, which uses one byte per cell.
    std::vector<std::uint64_t> exists_bits_;
#if defined(__SSSE3__) && defined(__SSE4_1__)
    // pshufb controls: lanes 0..2 = x digits right-aligned, lanes 4..6 = y digits
    // right-aligned, for the first '_' at 5..7 and 1..3 y digits.
    alignas(16) std::uint8_t digit_shuffle_[16][16];
#endif
    bool exists(std::size_t cell)const{return (exists_bits_[cell>>6U]>>(cell&63U))&1U;}
    bool ready_=true;
    unsigned width_,height_,port_count_;
    static unsigned port_index(std::uint64_t key) {
        return static_cast<unsigned>(((key&name_bytes_)*multiplier_)>>(64U-hash_bits_));
    }
    std::uint16_t lookup_port(std::string_view name)const {
        if(name.size()>7)return 0xffffU;
        const auto key=p40::short_key(name);
        const auto port=ports_[port_index(key)];
        return port!=0xffffU&&keys_[port]==key?port:0xffffU;
    }
  public:
    explicit EndpointParser(const Architecture& a):a_(a),width_(static_cast<unsigned>(a.width())),height_(static_cast<unsigned>(a.height())),port_count_(static_cast<unsigned>(a.port_count())) {
        ports_.fill(0xffffU);
        keys_.resize(port_count_);
        exists_bits_.assign((std::size_t(width_)*height_+63U)/64U,0);
#if defined(__SSSE3__) && defined(__SSE4_1__)
        std::memset(digit_shuffle_,0x80,sizeof(digit_shuffle_));
        for(unsigned u=5;u<=7;++u)
            for(unsigned ny=1;ny<=3;++ny){
                std::uint8_t* c=digit_shuffle_[(u-5)*3+ny-1];
                const unsigned nx=u-4;
                for(unsigned i=0;i<nx;++i)c[3-nx+i]=static_cast<std::uint8_t>(4+i);
                for(unsigned i=0;i<ny;++i)c[7-ny+i]=static_cast<std::uint8_t>(u+1+i);
            }
#endif
        for(std::size_t cell=0;cell<std::size_t(width_)*height_;++cell)
            if(a.cell_exists(cell))exists_bits_[cell>>6U]|=std::uint64_t(1)<<(cell&63U);
        std::size_t c=0;while(c<a.width()*a.height()&&!a.cell_exists(c))++c;
        if(c==a.width()*a.height()){ready_=false;return;}
        for(unsigned p=0;p<a.port_count();++p){
            const auto name=a.describe_node(a.node_from(c,static_cast<std::uint16_t>(p)));
            const auto slash=name.find('/');
            if(slash==std::string::npos){ready_=false;break;}
            const auto port_name=std::string_view(name).substr(slash+1);
            if(port_name.size()>7){ready_=false;break;}
            const auto key=p40::short_key(port_name);
            const auto code=port_index(key);
            if(ports_[code]!=0xffffU){ready_=false;break;}
            ports_[code]=static_cast<std::uint16_t>(p);
            keys_[p]=key;
        }
    }
    bool active() const{return ready_;}
#if defined(C100_ENDPOINT_VECTOR) && C100_ENDPOINT_VECTOR
    // `padded`: the caller guarantees 16 readable bytes after the end of the
    // text (rows inside the reader's block or input window).  Canonical
    // endpoints of padded texts take the vector path; everything else, and
    // every unpadded text, the P49 parser (parse_scalar).
    __attribute__((always_inline)) EndpointFacts parse(std::string_view text,bool padded=false)const {
        EndpointFacts facts;
        if(padded&&parse_padded(text,facts))return facts;
        return parse_scalar(text);
    }
#if defined(__AVX2__) && defined(__BMI2__)
    // True when decode_row may be used: the fixed device size and the short-port table are in place.
    bool decodes_rows()const {return ready_&&width_==120U&&height_==550U&&port_count_==496U;}
    // One legal row "SRB_x_y/port,SRB_x_y/port\n" from one 32-byte load and two 16-byte loads, with 64 readable bytes at d.
    // Returns the bytes up to and including the newline, 0 to leave the row to the full reader and parser.
    // Requests are legal by the contest's rules, so only what could read out of bounds or change a
    // legal row's value is checked here, and that both columns start with "SRB_", which also sends a blank
    // line to the full parser. Other malformed rows may not get their diagnostic on this path: their
    // coordinates are checked only where a table is read with them.
    // Writes each endpoint's cell as x|y<<16 and its port's word from the given table.
    __attribute__((always_inline)) unsigned decode_row(const char* d,int* source,int* source_word,int* target,int* target_word,
                                                       const int* source_words,const int* target_words,std::size_t& text)const{
        // Both separators from one load at a fixed offset, so the next row's position never waits for this row's other
        // loads, and rows can overlap in the pipeline. A legal row has its comma at 9..19 and its newline at 19..39.
        const auto w=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(d+8));
        const unsigned commas=unsigned(_mm256_movemask_epi8(_mm256_cmpeq_epi8(w,_mm256_set1_epi8(','))));
        const unsigned newlines=unsigned(_mm256_movemask_epi8(_mm256_cmpeq_epi8(w,_mm256_set1_epi8('\n'))));
        if(!newlines)return 0;
        const unsigned comma=unsigned(_tzcnt_u32(commas))+8U,row_end=unsigned(_tzcnt_u32(newlines))+8U;
        if(comma>=row_end)return 0;
        const char* const e=d+comma+1U;
        const unsigned second=row_end-comma-1U-unsigned(d[row_end-1U]=='\r');
        std::uint32_t prefix_a,prefix_b;std::memcpy(&prefix_a,d,4);std::memcpy(&prefix_b,e,4);
        if(prefix_a!=kPrefix)return 0;
        if(prefix_b!=kPrefix)return 0;
        const auto v=_mm256_inserti128_si256(_mm256_castsi128_si256(_mm_loadu_si128(reinterpret_cast<const __m128i*>(d))),
            _mm_loadu_si128(reinterpret_cast<const __m128i*>(e)),1);
        // '_' and '/' are the only bytes before the port with low nibble F, and "SRB_" is masked off.
        const unsigned marks=unsigned(_mm256_movemask_epi8(_mm256_cmpeq_epi8(_mm256_or_si256(v,_mm256_set1_epi8(0x70)),_mm256_set1_epi8(0x7f))))&0xfff0fff0U;
        const unsigned first=marks&0xffffU,other=marks>>16U;
        const unsigned ua=unsigned(_tzcnt_u32(first)),sa=unsigned(_tzcnt_u32(_blsr_u32(first)));
        const unsigned ub=unsigned(_tzcnt_u32(other)),sb=unsigned(_tzcnt_u32(_blsr_u32(other)));
        const unsigned ia=(ua-5U)*3U+(sa-ua-2U),ib=(ub-5U)*3U+(sb-ub-2U);
        if((ia|ib)>=16U)return 0;
        const auto control=_mm256_inserti128_si256(
            _mm256_castsi128_si256(_mm_load_si128(reinterpret_cast<const __m128i*>(digit_shuffle_[ia]))),
            _mm_load_si128(reinterpret_cast<const __m128i*>(digit_shuffle_[ib])),1);
        const auto digits=_mm256_shuffle_epi8(_mm256_sub_epi8(v,_mm256_set1_epi8('0')),control);
        const auto pairs=_mm256_maddubs_epi16(digits,_mm256_setr_epi8(100,10,1,0,100,10,1,0,0,0,0,0,0,0,0,0,100,10,1,0,100,10,1,0,0,0,0,0,0,0,0,0));
        const auto sums=_mm256_madd_epi16(pairs,_mm256_set1_epi16(1));
        const unsigned la=comma-sa-1U,lb=second-sb-1U;
        std::uint64_t na,nb;std::memcpy(&na,d+sa+1U,8U);std::memcpy(&nb,e+sb+1U,8U);
        const unsigned pa=ports_[(_bzhi_u64(na,la*8U)*multiplier_)>>(64U-hash_bits_)];
        const unsigned pb=ports_[(_bzhi_u64(nb,lb*8U)*multiplier_)>>(64U-hash_bits_)];
        if((pa|pb)&0x8000U)return 0;   // 0xffff marks a free slot; real ports are below 496.
        const auto cells=_mm256_packus_epi32(sums,sums);
        *source=_mm_cvtsi128_si32(_mm256_castsi256_si128(cells));*source_word=source_words[pa];
        *target=_mm_cvtsi128_si32(_mm256_extracti128_si256(cells,1));*target_word=target_words[pb];
        text=comma+1U+second;
        return row_end+1U;
    }
#endif
  private:
    static constexpr std::uint32_t kPrefix=0x5f425253U;   // "SRB_" read as a little-endian word
    // 1..3 validated digits at [begin, end): the length selects the place
    // values; bytes after the token (inside the 16-byte load) count zero.
    static unsigned decimal(const char* d,unsigned begin,unsigned end){
        static constexpr unsigned kPlaces[4][3]={{0U,0U,0U},{1U,0U,0U},{10U,1U,0U},{100U,10U,1U}};
        const unsigned* place=kPlaces[end-begin];
        return unsigned(d[begin]-'0')*place[0]+unsigned(d[begin+1]-'0')*place[1]+unsigned(d[begin+2]-'0')*place[2];
    }
    // "SRB_" x "_" y "/" port with 1..3 digits per coordinate, an existing
    // cell and a known port (1..7 bytes).  One 16-byte load validates the
    // coordinates (the P46 vector checks); the port key is one 8-byte load
    // masked to the name length.  Only bytes inside the text decide the
    // result: the slash lies inside it, every validated byte precedes the
    // slash, bytes after a digit token count zero and bytes after the name
    // are masked.  false: not taken, the caller uses parse_scalar().
    __attribute__((always_inline)) bool parse_padded(std::string_view text,EndpointFacts& facts)const{
        const std::size_t size=text.size();
        if(!ready_||size<9)return false;
        const char* const d=text.data();
        std::uint32_t prefix;std::memcpy(&prefix,d,4);
        if(prefix!=kPrefix)return false;
        const auto v=_mm_loadu_si128(reinterpret_cast<const __m128i*>(d));
        const unsigned separators=unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v,_mm_set1_epi8('_'))))&0x1f0U;
        const unsigned slashes=unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v,_mm_set1_epi8('/'))))&0x1f80U;
        if(!separators||!slashes)return false;
        const unsigned underscore=unsigned(__builtin_ctz(separators)),slash=unsigned(__builtin_ctz(slashes));
        if(underscore<5||underscore>7||slash<=underscore+1||slash>underscore+4)return false;
        if(slash+1>=size||size-slash-1>7)return false;
        const unsigned digits=unsigned(_mm_movemask_epi8(_mm_and_si128(
            _mm_cmpgt_epi8(v,_mm_set1_epi8('/')),_mm_cmpgt_epi8(_mm_set1_epi8(':'),v))));
        const unsigned wanted=((1U<<slash)-16U)&~(1U<<underscore);
        if((digits&wanted)!=wanted)return false;
#if defined(__SSSE3__) && defined(__SSE4_1__)
        const __m128i control=_mm_load_si128(reinterpret_cast<const __m128i*>(digit_shuffle_[(underscore-5)*3+(slash-underscore-2)]));
        const __m128i digits_xy=_mm_shuffle_epi8(_mm_sub_epi8(v,_mm_set1_epi8('0')),control);
        const __m128i pairs=_mm_maddubs_epi16(digits_xy,_mm_setr_epi8(100,10,1,0,100,10,1,0,0,0,0,0,0,0,0,0));
        const __m128i sums=_mm_madd_epi16(pairs,_mm_set1_epi16(1));
        const unsigned x=unsigned(_mm_cvtsi128_si32(sums)),y=unsigned(_mm_extract_epi32(sums,1));
#else
        const unsigned x=decimal(d,4,underscore),y=decimal(d,underscore+1,slash);
#endif
        if(x>=width_||y>=height_)return false;
        const std::size_t cell=std::size_t(y)*width_+x;
        if(!exists(cell))return false;
        const std::size_t length=size-slash-1;
        std::uint64_t name;std::memcpy(&name,d+slash+1,8);
        const std::uint64_t key=(name&((std::uint64_t(1)<<(length*8U))-1U))|(std::uint64_t(length)<<56U);
        const unsigned port=ports_[port_index(key)];
        if(port==0xffffU||keys_[port]!=key)return false;
        facts={cell,static_cast<std::uint32_t>(cell*port_count_+port),int(x),int(y),static_cast<std::uint16_t>(port)};
        return true;
    }
    __attribute__((noinline)) EndpointFacts parse_scalar(std::string_view text)const {
#else
    EndpointFacts parse(std::string_view text,bool /*padded*/=false)const {
#endif
#ifdef P46_ENDPOINT_SSE
        // Only a complete in-bounds vector load is permitted. Every byte of
        // the variable coordinate tokens is validated before conversion;
        // misses retain the published parser and diagnostics below.
        if(ready_&&text.size()>=16&&text[0]=='S'&&text[1]=='R'&&text[2]=='B'&&text[3]=='_'){
            const auto v=_mm_loadu_si128(reinterpret_cast<const __m128i*>(text.data()));
            unsigned separators=unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v,_mm_set1_epi8('_'))))&0x1f0U;
            if(separators){
                const unsigned underscore=unsigned(__builtin_ctz(separators));
                const unsigned slashes=unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v,_mm_set1_epi8('/'))))&0x1f80U;
                if(underscore>=5&&underscore<=7&&slashes){
                    const unsigned slash=unsigned(__builtin_ctz(slashes));
                    if(slash>underscore+1&&slash<=underscore+4){
                        const unsigned digit_mask=unsigned(_mm_movemask_epi8(_mm_and_si128(
                            _mm_cmpgt_epi8(v,_mm_set1_epi8('/')),_mm_cmpgt_epi8(_mm_set1_epi8(':'),v))));
                        const unsigned wanted=((1U<<slash)-16U)&~(1U<<underscore);
                        if((digit_mask&wanted)==wanted){
                            // Branch-free decimal of 1..3 validated digits: the
                            // length selects place values; bytes beyond the token
                            // (inside the 16-byte span) are multiplied by zero.
                            static constexpr unsigned kPlaces[4][3]={{0U,0U,0U},{1U,0U,0U},{10U,1U,0U},{100U,10U,1U}};
                            const auto decimal=[&](unsigned begin,unsigned end){
                                const unsigned* place=kPlaces[end-begin];
                                return unsigned(text[begin]-'0')*place[0]+unsigned(text[begin+1]-'0')*place[1]+
                                       unsigned(text[begin+2]-'0')*place[2];
                            };
                            const auto x=decimal(4,underscore),y=decimal(underscore+1,slash);
                            if(x<width_&&y<height_){
                                const auto cell=std::size_t(y)*width_+x;
                                if(exists(cell)){
                                    const auto port=lookup_port(text.substr(slash+1));
                                    if(port!=0xffffU)return {cell,static_cast<std::uint32_t>(cell*port_count_+port),int(x),int(y),port};
                                }
                            }
                        }
                    }
                }
            }
        }
#endif
        if(ready_&&text.size()>=12&&text[0]=='S'&&text[1]=='R'&&text[2]=='B'&&text[3]=='_'){
            size_t pos=4;unsigned x=0,y=0,n=0;
            while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9'&&n<3){x=x*10+unsigned(text[pos++]-'0');++n;}
            if(n&&pos<text.size()&&text[pos++]=='_'){
                n=0;
                while(pos<text.size()&&text[pos]>='0'&&text[pos]<='9'&&n<3){y=y*10+unsigned(text[pos++]-'0');++n;}
                if(n&&pos<text.size()&&text[pos++]=='/'&&x<width_&&y<height_){
                    const auto cell=std::size_t(y)*width_+x;
                    if(a_.cell_exists(cell)){
                        const auto p=lookup_port(text.substr(pos));
                        if(p!=0xffffU){return {cell,static_cast<std::uint32_t>(cell*port_count_+p),int(x),int(y),p};}
                    }
                }
            }
        }
        return a_.parse_endpoint_facts(text);
    }
};
}
