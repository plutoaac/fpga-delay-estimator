#pragma once
#include "pango_graph.hpp"
#include "p44_near_identity.hpp"
#include "sha256.hpp"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
namespace pango {
// Immutable architecture certificates; no query identities or online insertion.
class P44NearCertificate {
    static constexpr std::size_t kRecords=208ULL*288*49,kBytes=19200688;
    static constexpr std::size_t kTable=4096,kShapes=kTable+kRecords*4;
    static constexpr std::size_t kBoxes=kShapes+2698*4,kXBits=kBoxes+900*8256,kYBits=kXBits+155*16;
    std::vector<std::uint8_t> bytes_;
    static std::uint32_t u32(const std::uint8_t*p){std::uint32_t v;std::memcpy(&v,p,4);return v;}
    static std::uint64_t u64(const std::uint8_t*p){std::uint64_t v;std::memcpy(&v,p,8);return v;}
public:
    void load(const Architecture&a) {
        const char*file=std::getenv("P44_NEAR_ASSET");if(!file)throw std::runtime_error("P44_NEAR_ASSET missing");
        if(a.width()!=120||a.height()!=550)throw std::runtime_error("near geometry dimensions");
        std::ifstream f(file,std::ios::binary|std::ios::ate);
        if(!f||f.tellg()!=static_cast<std::streamoff>(kBytes))throw std::runtime_error("near asset size/path");
        bytes_.resize(kBytes);f.seekg(0);f.read(reinterpret_cast<char*>(bytes_.data()),bytes_.size());
        const auto*h=bytes_.data();
        if(!f||std::memcmp(h,"P44NCV2",8)||u32(h+8)!=2||u32(h+12)!=4096||u32(h+16)!=208||
           u32(h+20)!=288||u32(h+24)!=3||u32(h+28)!=600||u32(h+32)!=4||u32(h+36)!=kRecords||
           u32(h+40)!=292||u32(h+44)!=14||u32(h+48)!=2698||u32(h+52)!=900||u32(h+56)!=155||u32(h+60)!=163)
            throw std::runtime_error("near asset format");
        if(sha256_hex(sha256_bytes(bytes_.data(),bytes_.size()))!=p44nearidentity::asset_sha)throw std::runtime_error("near asset SHA");
    }
    bool predict(unsigned sc,unsigned tc,int sx,int sy,int dx,int dy,unsigned&cost)const {
        if(unsigned(dx+3)>6||unsigned(dy+3)>6)return false;
        const auto*b=bytes_.data();
        const auto index=((std::size_t(sc)*288+tc)*7+unsigned(dy+3))*7+unsigned(dx+3);
        const auto record=u32(b+kTable+index*4);if(!record)return false;
        const auto shape=u32(b+kShapes+(record>>10)*4);
        const unsigned box=shape&65535U,xc=(shape>>16)&255U,yc=shape>>24;
        const auto xvalid=u64(b+kXBits+xc*16+(unsigned(sx)>>6)*8);
        const auto yvalid=u64(b+kYBits+yc*72+(unsigned(sy)>>6)*8);
        if(!((xvalid>>(sx&63))&(yvalid>>(sy&63))&1U))return false;
        const unsigned cell=unsigned(sy)*120+unsigned(sx);
        const auto valid=u64(b+kBoxes+std::size_t(box)*8256+(cell>>6)*8);
        if(!((valid>>(cell&63))&1U))return false;
        cost=record&1023U;return true;
    }
};
}
