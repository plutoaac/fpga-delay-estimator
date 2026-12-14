#pragma once
#include "pango_graph.hpp"
#include "sha256.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace pango {
// Architecture-relative exact certificates; no query/result cache.
class P44LineCertificate {
    static constexpr unsigned kRadius=1,kSide=3,kClasses=208,kTargets=288;
    static constexpr const char* kAssetSha="6a4ab65c99e1ee679773cec287a89ec761e9652ca9b2b2d227b45a59ff7053a8";
    std::vector<std::uint32_t> codes_,holes_;
    std::vector<std::uint64_t> shapes_;
    std::array<std::uint16_t,121> vertical_{};
    std::array<std::uint16_t,551> horizontal_{};
    std::array<std::int8_t,120> context_{};
    std::array<std::int16_t,120> selected_{};
    static unsigned u32(const std::uint8_t*p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);}
    static std::uint64_t u64(const std::uint8_t*p){return u32(p)|(std::uint64_t(u32(p+4))<<32);}
  public:
    void load(const Architecture& a) {
        if(a.width()!=120||a.height()!=550||a.port_count()!=496)throw std::runtime_error("P44 Line architecture dimensions");
        const char* path=std::getenv("P44_LINE_ASSET");if(!path)throw std::runtime_error("P44_LINE_ASSET missing");
        std::ifstream f(path,std::ios::binary|std::ios::ate);
        if(!f||f.tellg()!=12945392)throw std::runtime_error("P44 Line asset size/path");
        std::vector<std::uint8_t> bytes(12945392);f.seekg(0);f.read(reinterpret_cast<char*>(bytes.data()),bytes.size());
        if(!f||sha256_hex(sha256_bytes(bytes.data(),bytes.size()))!=kAssetSha)throw std::runtime_error("P44 Line asset SHA");
        const auto*b=bytes.data();
        if(std::memcmp(b,"P44LC178",8)||u32(b+8)!=1||u32(b+12)!=kRadius||u32(b+16)!=600||u32(b+20)!=78||u32(b+24)!=6||u32(b+28)!=kClasses||u32(b+32)!=kTargets)throw std::runtime_error("P44 Line format");
        const std::uint64_t count=6ULL*kClasses*kTargets*kSide*kSide,shape_offset=256+count*4;
        const auto shape_count=u32(b+36);
        if(u64(b+48)!=count||u64(b+56)!=shape_offset||shape_offset+std::uint64_t(shape_count)*8!=bytes.size()||shape_count>=1U<<22)throw std::runtime_error("P44 Line layout");
        for(int i=0;i<6;++i)if(static_cast<std::int8_t>(b[64+i])!=i-2)throw std::runtime_error("P44 Line context order");
        codes_.resize(count);for(std::size_t i=0;i<count;++i)codes_[i]=u32(b+256+i*4);
        shapes_.resize(shape_count);for(unsigned i=0;i<shape_count;++i)shapes_[i]=u64(b+shape_offset+i*8);
        if(shapes_.empty()||shapes_[0]!=0)throw std::runtime_error("P44 Line zero shape");
        for(auto code:codes_)if(code&&((code&1023)==0||(code&1023)>600||(code>>10)>=shape_count))throw std::runtime_error("P44 Line record contract");
        context_.fill(-1);selected_.fill(-1);
        for(const auto& line:a.line_gaps()) {
            if(line.vertical) {
                if(line.site<0||line.site>=120||vertical_[line.site+1])throw std::runtime_error("P44 Line vertical site contract");
                ++vertical_[line.site+1];
                if(line.delay==78)for(int x=std::max(0,int(line.site)-2);x<=std::min(119,int(line.site)+3);++x) {
                    if(context_[x]>=0)throw std::runtime_error("P44 Line overlapping context contract");
                    context_[x]=static_cast<std::int8_t>(x-line.site+2);selected_[x]=line.site;
                }
            } else {
                if(line.site<0||line.site>=550||horizontal_[line.site+1])throw std::runtime_error("P44 Line horizontal site contract");
                ++horizontal_[line.site+1];
            }
        }
        for(unsigned x=1;x<vertical_.size();++x)vertical_[x]+=vertical_[x-1];
        for(unsigned y=1;y<horizontal_.size();++y)horizontal_[y]+=horizontal_[y-1];
        holes_.assign(121*551,0);
        for(int y=0;y<550;++y){unsigned row=0;for(int x=0;x<120;++x){
            bool hole=!a.cell_exists(std::size_t(y)*120+x);
            for(const auto& block:a.block_gaps())if(block.left<=x&&x<=block.right&&block.lower<=y&&y<=block.upper)hole=true;
            row+=hole;holes_[std::size_t(y+1)*121+x+1]=holes_[std::size_t(y)*121+x+1]+row;
        }}
    }
    // Result includes all core Line fees, but excludes mandatory endpoint Nets.
    bool predict(unsigned sc,unsigned tc,int sx,int sy,int dx,int dy,unsigned monotone_line,std::uint32_t& result)const {
        if(unsigned(dx+int(kRadius))>=kSide||unsigned(dy+int(kRadius))>=kSide||unsigned(sx)>=120||unsigned(sy)>=550)return false;
        const int context=context_[sx];if(context<0)return false;
        const std::size_t index=(((std::size_t(context)*kClasses+sc)*kTargets+tc)*kSide+unsigned(dy+int(kRadius)))*kSide+unsigned(dx+int(kRadius));
        const auto code=codes_[index];if(!code)return false;const auto shape=shapes_[code>>10];
        const auto field=[&](unsigned k){return int((shape>>(6*k))&63)-32;};
        const int x1=sx+field(0),x2=sx+field(1),y1=sy+field(2),y2=sy+field(3);
        if(x1<0||x2>=120||y1<0||y2>=550)return false;
        const auto at=[&](int x,int y){return holes_[std::size_t(y)*121+x];};
        if(at(x2+1,y2+1)+at(x1,y1)-at(x1,y2+1)-at(x2+1,y1))return false;
        const int cut=selected_[sx],bxl=field(4),bxh=field(5),byl=field(6),byh=field(7);
        if(bxl<=bxh){const int lo=sx+bxl,hi=sx+bxh;const unsigned selected=(lo<=cut&&cut<=hi)?1U:0U;if(vertical_[hi+1]-vertical_[lo]!=selected)return false;}
        if(byl<=byh&&horizontal_[sy+byh+1]!=horizontal_[sy+byl])return false;
        const unsigned selected_monotone=(std::min(sx,sx+dx)<=cut&&cut<std::max(sx,sx+dx))?78U:0U;
        if(monotone_line<selected_monotone)throw std::runtime_error("P44 Line monotone fee contract");
        result=(code&1023)+monotone_line-selected_monotone;return true;
    }
};
} // namespace pango
