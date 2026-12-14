#pragma once
// A proposal order only. Every queried proposal is a real incoming-list member.
// No numerical cost table, request cache, external model inspection, or new solve.
#include <cstdint>
#include <cstddef>
#include <ctime>
#include <vector>

namespace pango {
class C100LocalProposalOrder {
public:
    static constexpr unsigned kSources=208,kTargets=288,kX=10,kY=12,kHintStride=32,kNone=255;
    static constexpr std::size_t kEntries=std::size_t(kSources)*(2*kY+1)*(2*kX+1)*kTargets;
private:
    std::vector<std::uint8_t> slots_;
    std::vector<std::uint16_t> scratch_;
    std::uint64_t captured_=0,valid_=0,missing_=0,scratch_peak_=0;
    std::clock_t started_=0;
    double constructor_cpu_=0;
    bool ready_=false;
    static std::size_t index(unsigned sc,int dx,int dy,unsigned tc){
        return ((std::size_t(sc)*(2*kY+1)+unsigned(dy+int(kY)))*(2*kX+1)+unsigned(dx+int(kX)))*kTargets+tc;
    }
public:
    void initialize(){
        started_=std::clock();
        slots_.assign(kEntries,std::uint8_t(kNone));
        scratch_.assign(std::size_t(kTargets)*kHintStride,std::uint16_t(kNone));
        scratch_peak_=scratch_.capacity()*sizeof(std::uint16_t);
    }
    bool captures(int dy)const{return !slots_.empty() && dy>=-int(kY) && dy<=int(kY);}
    std::uint16_t* scratch(){return scratch_.data();}
    template<class Incoming>
    void capture(unsigned sc,int dy,const Incoming* incoming){
        if(!captures(dy) || sc>=kSources)return;
        for(unsigned tc=0;tc<kTargets;++tc)for(int dx=-int(kX);dx<=int(kX);++dx){
            if(dx>=-2 && dx<=2 && dy>=-2 && dy<=2)continue; // Independent old radius2 table.
            const unsigned proposed=scratch_[std::size_t(tc)*kHintStride+unsigned(dx+16)];
            const auto& list=incoming[tc];
            const bool member=proposed<list.count && list.delay[proposed]!=65535U;
            slots_[index(sc,dx,dy,tc)]=std::uint8_t(member?proposed:kNone);
            ++captured_;valid_+=member;missing_+=!member;
        }
    }
    void finish(){
        if(slots_.empty())return;
        std::vector<std::uint16_t>().swap(scratch_);
        ready_=true;constructor_cpu_=double(std::clock()-started_)/CLOCKS_PER_SEC;
    }
    unsigned proposal(unsigned sc,int dx,int dy,unsigned tc)const {
        if(!ready_ || sc>=kSources || tc>=kTargets || dx<-int(kX) || dx>int(kX) || dy<-int(kY) || dy>int(kY) ||
           (dx>=-2 && dx<=2 && dy>=-2 && dy<=2))return kNone;
        return slots_[index(sc,dx,dy,tc)]; // recompose validates the member once.
    }
    std::uint64_t table_bytes()const{return slots_.size();}
    std::uint64_t table_capacity_bytes()const{return slots_.capacity();}
    std::uint64_t captured_slots()const{return captured_;}
    std::uint64_t valid_slots()const{return valid_;}
    std::uint64_t missing_slots()const{return missing_;}
    std::uint64_t scratch_peak_bytes()const{return scratch_peak_;}
    double constructor_cpu_seconds()const{return constructor_cpu_;}
};
static_assert(C100LocalProposalOrder::kEntries==31449600U,"independent local proposal rectangle");
} // namespace pango
