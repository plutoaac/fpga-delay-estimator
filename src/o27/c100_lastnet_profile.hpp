#pragma once
// Frozen architecture-only final-Net profile. No request identities.
#include "pango_graph.hpp"
#include "p32_identity.hpp"
#include "c100_model_identity.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <vector>

namespace pango {
class C100LastNetProfile {
    std::vector<std::uint16_t> vectors_,signs_,cells_,direct_;
    std::vector<std::uint8_t> bytes_;
  public:
    static constexpr unsigned none=65535U;
    void load(const Architecture& a,const std::filesystem::path& path) {
        c100identity::verify_model_file(path,1046550,
            "8147660971ea179295f3fb2162456ba834ca8582432d5839393068a55a25c44d","last-Net");
        std::ifstream f(path,std::ios::binary);char magic[8];std::uint32_t fields[6];Sha256Digest binding{};
        f.read(magic,8);f.read(reinterpret_cast<char*>(fields),sizeof(fields));f.read(reinterpret_cast<char*>(binding.data()),32);
        if(!f||std::memcmp(magic,"C100LNP1",8)||fields[0]!=1||fields[1]!=1507||fields[2]!=2773||fields[3]!=66000||fields[4]!=9||fields[5]!=160)
            throw std::runtime_error("C100 last-Net asset layout");
        // The kernel already verified the actual five architecture files. Bind
        // this asset to those exact frozen expectations, including file names.
        std::vector<std::pair<std::string,std::string>> names;
        for(const auto& item:p32identity::arch_files)names.emplace_back(item.first,item.second);
        std::sort(names.begin(),names.end());std::vector<std::uint8_t> payload;
        const auto hex=[](char c)->unsigned {if(c>='0'&&c<='9')return unsigned(c-'0');if(c>='a'&&c<='f')return unsigned(c-'a'+10);throw std::runtime_error("architecture identity hex");};
        for(const auto& item:names) {
            payload.insert(payload.end(),item.first.begin(),item.first.end());payload.push_back(0);
            if(item.second.size()!=64)throw std::runtime_error("architecture identity size");
            for(unsigned i=0;i<64;i+=2)payload.push_back(std::uint8_t((hex(item.second[i])<<4)|hex(item.second[i+1])));
        }
        if(sha256_bytes(payload.data(),payload.size())!=binding)throw std::runtime_error("C100 last-Net architecture binding");
        vectors_.resize(2773U*160U);signs_.resize(1507U*9U);cells_.resize(66000U);
        const auto read=[&](auto& v){f.read(reinterpret_cast<char*>(v.data()),std::streamsize(v.size()*sizeof(v[0])));};
        read(vectors_);read(signs_);read(cells_);if(!f||f.peek()!=std::char_traits<char>::eof())throw std::runtime_error("C100 last-Net payload length");
        for(auto id:signs_)if(id>=2773)throw std::runtime_error("C100 last-Net vector index");
        for(unsigned c=0;c<cells_.size();++c) {
            auto id=cells_[c];if((id!=none&&id>=1507)||a.cell_exists(c)!=(id!=none))throw std::runtime_error("C100 last-Net cell index");
        }
        bytes_.resize(vectors_.size());
        for(size_t i=0;i<vectors_.size();++i) {
            auto v=vectors_[i];if(v!=none&&v>1023)throw std::runtime_error("C100 last-Net penalty range");
            bytes_[i]=std::uint8_t(std::min<unsigned>(v,255));
        }
        std::array<int,496> sc{},tc{};sc.fill(-1);tc.fill(-1);unsigned ns=0,nt=0,logic_arcs=0,max_logic=0;
        for(unsigned p=0;p<496;++p)if(a.is_search_state_port(p))sc[p]=int(ns++);else tc[p]=int(nt++);
        if(ns!=208||nt!=288)throw std::runtime_error("C100 last-Net source partition");
        direct_.assign(208U*288U,none);
        for(unsigned p=0;p<496;++p)if(sc[p]>=0)for(auto e:a.arcs_from(p)) {
            auto& v=direct_[unsigned(sc[p])*288U+unsigned(tc[e.target_port])];v=std::min(v,e.delay);
            if(!a.reverse_net_to(p)){++logic_arcs;max_logic=std::max(max_logic,unsigned(e.delay));}
        }
        // This makes non-resolved same-cell plain<=pen exact: logic direct
        // Arcs are all handled by the existing <=144 short-Arc certificate.
        if(logic_arcs!=2368||max_logic!=123)throw std::runtime_error("C100 last-Net logic direct certificate contract");
        std::cerr<<"[c100-lastnet] vectors=2773 profiles=1507 loaded_bytes="
                 <<2*(vectors_.size()+signs_.size()+cells_.size()+direct_.size())+bytes_.size()
                 <<" logic_arcs="<<logic_arcs<<" max_logic_arc="<<max_logic<<'\n';
    }
    unsigned id(int tx,int ty,int dx,int dy)const {
        if(unsigned(tx)>=120||unsigned(ty)>=550)return none;
        unsigned p=cells_[unsigned(ty)*120U+unsigned(tx)];if(p==none)return none;
        unsigned sign=unsigned(((dx>0)-(dx<0)+1)*3+(dy>0)-(dy<0)+1);
        return signs_[p*9U+sign];
    }
    unsigned direct(unsigned sc,unsigned tc)const{return direct_[sc*288U+tc];}
    const std::uint16_t* row16(unsigned id)const{return vectors_.data()+id*160U;}
    const std::uint8_t* row8(unsigned id)const{return bytes_.data()+id*160U;}
};
}
