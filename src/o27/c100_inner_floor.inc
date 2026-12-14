// A floor for short rows from their winning first and last Net.
// The free tables let a path start and end with any Net. Near a device edge, a Block or a Line the winning Net may not
// exist or may pay a Line twice, and then the row costs at least the cheaper of that Net's real price and the next Net
// group. Each inner entry keeps, for both ends, the winning group and how much later the next group is, in one word with
// the inner value, so a row reads both at once. These are computed from the tables at startup and use no Gold.
#include "c100_pocket_raise.inc"
private:
    struct InnerFloorRow {unsigned sc=0,tc=0;int sx=0,sy=0,tx=0,ty=0;unsigned additive=0;bool reached=false;};
    mutable InnerFloorRow inner_floor_last_;
    bool inner_floor_ready_=false,inner_floor_built_=false;
    [[nodiscard]] const std::uint8_t* inner_floor_word_at(std::size_t row,unsigned tc)const {
        return kernel_arena_data()+c100unified::kInnerFloorOrigin+2U*(row-c100sharedtc::kMainBytes)+4U*tc;
    }
    [[nodiscard]] const std::uint8_t* inner_floor_word(unsigned sc,int dx,int dy,unsigned tc)const {
        return inner_floor_word_at(c100sharedtc::inner_offset(sc,dx,dy),tc);
    }
    // Moves the inner values into the table. Their first home goes back to the system as they leave, so the startup
    // peak does not grow. From here on they are read only from the table.
    __attribute__((target("avx2")))
    void inner_floor_take_values() {
        const auto* const source=kernel_arena_data()+c100sharedtc::kMainBytes;
        auto* const table=kernel_arena_data()+c100unified::kInnerFloorOrigin;
        const std::uintptr_t huge=std::uintptr_t(1)<<21U,page=4096U,base=reinterpret_cast<std::uintptr_t>(source);
        std::uintptr_t released=(base+page-1U)&~(page-1U);
        const auto release=[&](std::uintptr_t end) {
#if defined(__linux__)
            if(end>released) {
                (void)madvise(reinterpret_cast<void*>(released),end-released,MADV_DONTNEED);
                released=end;
            }
#else
            (void)end;
#endif
        };
        for(std::size_t row=0;row<c100sharedtc::kInnerRows;++row) {
            const auto* const in=source+row*576U;
            auto* const out=table+row*1152U;
            for(unsigned k=0;k<288U;k+=8U)
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(out+4U*k),_mm256_cvtepu16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(in+2U*k))));
            release((base+(row+1U)*576U)&~(huge-1U));
        }
        release((base+c100sharedtc::kInnerBytes)&~(page-1U));
        std::memset(table+2U*c100sharedtc::kInnerBytes,0,64U);
        inner_floor_ready_=true;
    }
    // A region that found no free huge page at its first touch stays on small pages, usually because a full page cache had
    // broken memory up, and without huge pages the query costs 30% more. Linux 6.1 and later can replace such a region now.
    // On older kernels the call fails at once and nothing changes. A region already huge returns at once. Every region here
    // has been written in full, so the resident size does not grow. The old inner values, already released, are left out.
    void collapse_arena_regions() {
#if defined(__linux__)
#ifndef MADV_COLLAPSE
#define MADV_COLLAPSE 25
#endif
        if(std::getenv("R212_NO_COLLAPSE"))return;
        const std::uintptr_t huge=std::uintptr_t(1)<<21U,base=reinterpret_cast<std::uintptr_t>(kernel_arena_data());
        const std::size_t ranges[3][2]={{0U,c100sharedtc::kMainBytes},{c100unified::kFarOrigin,c100unified::kCostBytes},
                                        {c100unified::kInnerFloorOrigin,c100unified::kInnerFloorOrigin+2U*c100sharedtc::kInnerBytes}};
        unsigned tried=0,failed=0;
        for(const auto& range:ranges) {
            const std::uintptr_t end=(base+range[1])&~(huge-1U);
            for(std::uintptr_t at=(base+range[0]+huge-1U)&~(huge-1U);at<end&&failed<16U;at+=huge) {
                ++tried;
                if(madvise(reinterpret_cast<void*>(at),huge,MADV_COLLAPSE)==0)continue;
                if(errno==EINVAL) {
                    std::cerr<<"[huge-collapse] not available\n";
                    return;
                }
                ++failed;
            }
        }
        std::cerr<<"[huge-collapse] regions="<<tried<<" failed="<<failed<<'\n';
#endif
    }
    // Gaps below 12 are left out: they are most of the entries and little of the gain.
    static constexpr std::array<std::uint16_t,16> kInnerFloorLevels{0,8,11,14,17,20,24,28,33,39,46,55,65,78,95,120};
    static constexpr std::array<std::int8_t,16> kInnerFloorDx{1,2,4,10,-1,-2,-4,-10,0,0,0,0,0,0,0,0};
    static constexpr std::array<std::int8_t,16> kInnerFloorDy{0,0,0,0,0,0,0,0,1,2,4,12,-1,-2,-4,-12};
    // Groups: x+ 0..3, x- 4..7, y+ 8..11, y- 12..15, by Net length.
    static unsigned inner_floor_group(int dx,int dy) {
        const int size=std::abs(dx)+std::abs(dy);
        const unsigned rank=size==1?0U:size==2?1U:size==4?2U:3U;
        return (dx?(dx>0?0U:4U):(dy>0?8U:12U))+rank;
    }
    static std::pair<int,int> inner_floor_delta(unsigned group) {
        static constexpr std::array<int,4> kX{1,2,4,10},kY{1,2,4,12};
        const unsigned rank=group&3U;
        if(group<4U)return {kX[rank],0};
        if(group<8U)return {-kX[rank],0};
        if(group<12U)return {0,kY[rank]};
        return {0,-kY[rank]};
    }
    std::uint32_t inner_floor_line(int x,int y,int xx,int yy)const {
        return geo_vpre()[unsigned(std::max(x,xx))]-geo_vpre()[unsigned(std::min(x,xx))]+
               geo_hpre()[unsigned(std::max(y,yy))]-geo_hpre()[unsigned(std::min(y,yy))];
    }
    // All 288 values of one table row, |dx| and |dy| within the main table's domain.
    __attribute__((target("avx2,bmi2")))
    void inner_floor_row(unsigned sc,int dx,int dy,std::uint16_t* out)const {
        if(c100sharedtc::inner(dx,dy)) {
            const auto* const words=inner_floor_word(sc,dx,dy,0U);
            const auto low=_mm256_set1_epi32(65535);
            for(unsigned k=0;k<288U;k+=16U) {
                const auto a=_mm256_and_si256(low,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(words+4U*k)));
                const auto b=_mm256_and_si256(low,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(words+4U*k+32U)));
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(out+k),_mm256_permute4x64_epi64(_mm256_packus_epi32(a,b),0xd8));
            }
        } else {
            const auto* row=kernel_arena_data()+c100sharedtc::main_offset(sc,dx,dy);
            for(unsigned k=0;k<72U;++k) {
                std::uint64_t packed;
                std::memcpy(&packed,row+5U*k,8U);
                const std::uint64_t values=_pdep_u64(packed,0x03ff03ff03ff03ffULL)+0x0121012101210121ULL;
                std::memcpy(out+4U*k,&values,8U);
            }
        }
        if(!dx&&!dy)for(unsigned tc=0;tc<288U;++tc) {
            const unsigned direct=near_winner_state_.direct_arc(sc,tc);
            if(direct!=65535U&&direct<out[tc])out[tc]=std::uint16_t(direct);
        }
    }
    // Lowest over the 16 groups and the winning group, per target class, and the next lowest that can escape what the
    // winner pays. A longer Net in the winner's direction passes the same Lines and Blocks, so it pays at least as much and
    // cannot be the way out.
    __attribute__((target("avx2")))
    static void inner_floor_rank(const std::uint16_t (*by_group)[288],std::uint16_t* best,std::uint16_t* second,std::uint16_t* winner) {
        for(unsigned i=0;i<288U;i+=16U) {
            auto low=_mm256_set1_epi16(-1),win=_mm256_setzero_si256();
            for(unsigned g=0;g<16U;++g) {
                const auto v=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(by_group[g]+i));
                const auto least=_mm256_min_epu16(v,low);
                const auto takes=_mm256_andnot_si256(_mm256_cmpeq_epi16(v,low),_mm256_cmpeq_epi16(least,v));
                low=least;
                win=_mm256_blendv_epi8(win,_mm256_set1_epi16(short(g)),takes);
            }
            auto next=_mm256_set1_epi16(-1);
            // Groups are 4 per direction, shortest first.
            const auto direction=_mm256_srli_epi16(win,2);
            for(unsigned g=0;g<16U;++g) {
                const auto v=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(by_group[g]+i));
                const auto group=_mm256_set1_epi16(short(g));
                const auto longer=_mm256_and_si256(_mm256_cmpeq_epi16(_mm256_set1_epi16(short(g>>2U)),direction),_mm256_cmpgt_epi16(group,win));
                const auto out=_mm256_or_si256(longer,_mm256_cmpeq_epi16(group,win));
                next=_mm256_min_epu16(next,_mm256_or_si256(v,out));
            }
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(best+i),low);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(second+i),next);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(winner+i),win);
        }
    }
    // The nearest level, so that the stored gaps are not low on average.
    static std::array<std::uint8_t,256> inner_floor_codes() {
        std::array<std::uint8_t,256> codes{};
        for(unsigned gap=0;gap<256U;++gap) {
            unsigned code=0;
            while(code<15U&&kInnerFloorLevels[code+1U]<=gap)++code;
            if(code&&code<15U&&kInnerFloorLevels[code+1U]-gap<gap-kInnerFloorLevels[code])++code;
            codes[gap]=std::uint8_t(code);
        }
        return codes;
    }
    void prepare_inner_floor() {
        // The vector path reads its inner values from this table.
        if(!geo_fast_||!shared_tc_active_||!near_winner_state_.active()||!far_edge_coeff_record_mode_) {
            batch_prepare_.active=false;
            return;
        }
        for(unsigned i=0;i<16U;++i)batch_prepare_.floor_levels[i]=std::uint8_t(kInnerFloorLevels[i]);
        inner_floor_take_values();
    }
    // The floor's table takes about a second to build and pays when at least about one row in twenty is short. A little
    // of the input at even positions tells. The same input always gets the same answer.
    [[nodiscard]] static bool inner_floor_pays(const std::string& input,std::uint64_t& rows,std::uint64_t& short_rows) {
        std::ifstream file(input,std::ios::binary);
        if(!file)return true;
        file.seekg(0,std::ios::end);
        const auto size=std::uint64_t(file.tellg());
        constexpr unsigned kProbes=32U,kBytes=16384U;
        std::string chunk(kBytes,'\0');
        for(unsigned i=0;i<kProbes;++i) {
            file.clear();
            file.seekg(std::streamoff(size/kProbes*i));
            file.read(chunk.data(),kBytes);
            const char* p=chunk.data();
            const char* const end=p+file.gcount();
            // From the first line that starts inside this probe to the last that ends inside it.
            const char* line=static_cast<const char*>(std::memchr(p,'\n',std::size_t(end-p)));
            while(line) {
                const char* const start=line+1;
                line=static_cast<const char*>(std::memchr(start,'\n',std::size_t(end-start)));
                if(!line)break;
                int number[4];
                const char* q=start;
                bool good=true;
                for(unsigned k=0;k<4U&&good;k+=2U) {
                    good=line-q>4&&!std::memcmp(q,"SRB_",4);
                    if(!good)break;
                    q+=4;
                    for(unsigned j=0;j<2U;++j) {
                        number[k+j]=0;
                        while(q<line&&*q>='0'&&*q<='9')number[k+j]=number[k+j]*10+(*q++-'0');
                        ++q;
                    }
                    if(!k) {
                        q=static_cast<const char*>(std::memchr(q,',',std::size_t(std::max<std::ptrdiff_t>(line-q,0))));
                        good=q!=nullptr;
                        if(good)++q;
                    }
                }
                if(!good)continue;
                ++rows;
                short_rows+=std::abs(number[0]-number[2])<=16&&std::abs(number[1]-number[3])<=16;
            }
        }
        return !rows||short_rows*20U>=rows;
    }
public:
    void finish_inner_floor(const Architecture& a,const std::string& input) {
        if(!inner_floor_ready_)return;
        collapse_arena_regions();
        std::uint64_t rows=0,short_rows=0;
        if(inner_floor_pays(input,rows,short_rows))build_inner_floor(a);
        std::cerr<<"[inner-floor] sampled rows="<<rows<<" short="<<short_rows<<" built="<<unsigned(inner_floor_built_)<<'\n';
    }
private:
    __attribute__((target("avx2,bmi2")))
    void build_inner_floor(const Architecture& a) {
        const auto started=std::chrono::steady_clock::now();
        auto* const table=kernel_arena_data()+c100unified::kInnerFloorOrigin;
        // Target end: per hub, its last Net and its arc to each target class.
        struct HubEnd {unsigned terminal,group;int dx,dy;};
        std::array<HubEnd,160> hubs{};
        for(unsigned h=0;h<160U;++h) {
            const auto net=near_winner_state_.hub_net(h);
            hubs[h]={net.terminal,inner_floor_group(net.dx,net.dy),net.dx,net.dy};
        }
        std::vector<std::uint16_t> arcs(160U*288U,0xffffU);
        for(unsigned tc=0;tc<288U;++tc)for(unsigned j=0;j<in_[tc].count;++j)if(in_[tc].delay[j]!=65535U)
            arcs[std::size_t(in_[tc].hub[j])*288U+tc]=in_[tc].delay[j];
        // Source end: per source class, its first Nets.
        struct FirstNet {unsigned source,delay,group;int dx,dy;};
        std::vector<std::vector<FirstNet>> firsts(208U);
        for(unsigned sc=0;sc<208U;++sc)for(const auto& edge:a.arcs_from(source_[sc])) {
            const auto* net=a.net_from(edge.target_port);
            if(!net)continue;
            const int c=source_class_by_port_[net->target_port];
            if(c<0||c>=208)continue;
            firsts[sc].push_back({unsigned(c),edge.delay,inner_floor_group(net->delta_x,net->delta_y),net->delta_x,net->delta_y});
        }
        std::array<std::array<std::uint16_t,288>,16> group_rows;
        std::array<std::array<std::uint16_t,288>,16> by_group;
        alignas(32) std::uint16_t row[288+16],best_s[288+16],second_s[288+16],win_s[288+16],best_t[288+16],second_t[288+16],win_t[288+16],own[288+16];
        const auto codes=inner_floor_codes();
        std::uint64_t coded=0,disagree=0;
        std::size_t at=0;
        for(unsigned sc=0;sc<208U;++sc)for(int dy=-16;dy<=16;++dy)for(int dx=-16;dx<=16;++dx,at+=288U) {
            // Last Net: the hubs of one group read one table row.
            for(unsigned g=0;g<16U;++g) {
                const auto [gx,gy]=inner_floor_delta(g);
                inner_floor_row(sc,dx-gx,dy-gy,group_rows[g].data());
                by_group[g].fill(0xffffU);
            }
            for(unsigned h=0;h<160U;++h) {
                const auto& end=hubs[h];
                const auto value=_mm256_set1_epi16(short(group_rows[end.group][end.terminal]));
                for(unsigned i=0;i<288U;i+=16U) {
                    const auto cost=_mm256_adds_epu16(value,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(&arcs[std::size_t(h)*288U+i])));
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(by_group[end.group].data()+i),
                        _mm256_min_epu16(cost,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(by_group[end.group].data()+i))));
                }
            }
            inner_floor_rank(reinterpret_cast<const std::uint16_t(*)[288]>(by_group.data()),best_t,second_t,win_t);
            // First Net: each one reads the table row of its landing class.
            for(unsigned g=0;g<16U;++g)by_group[g].fill(0xffffU);
            for(const auto& net:firsts[sc]) {
                inner_floor_row(net.source,dx-net.dx,dy-net.dy,row);
                const auto delay=_mm256_set1_epi16(short(net.delay));
                auto* out=by_group[net.group].data();
                for(unsigned i=0;i<288U;i+=16U) {
                    const auto cost=_mm256_adds_epu16(delay,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(row+i)));
                    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out+i),_mm256_min_epu16(cost,_mm256_loadu_si256(reinterpret_cast<const __m256i*>(out+i))));
                }
            }
            inner_floor_rank(reinterpret_cast<const std::uint16_t(*)[288]>(by_group.data()),best_s,second_s,win_s);
            inner_floor_row(sc,dx,dy,own);
            for(unsigned tc=0;tc<288U;++tc) {
                // The groups must reproduce the table, or this entry stays without a floor.
                const unsigned code_s=best_s[tc]==own[tc]?codes[std::min(255U,unsigned(second_s[tc])-best_s[tc])]:0U;
                const unsigned code_t=best_t[tc]==own[tc]?codes[std::min(255U,unsigned(second_t[tc])-best_t[tc])]:0U;
                disagree+=best_s[tc]!=own[tc]||best_t[tc]!=own[tc];
                const std::uint16_t info=(code_s|code_t)?std::uint16_t(win_s[tc]|(unsigned(win_t[tc])<<4U)|(code_s<<8U)|(code_t<<12U)):std::uint16_t(0);
                coded+=info!=0U;
                std::memcpy(table+4U*(at+tc)+2U,&info,2U);
            }
        }
        inner_floor_built_=true;
        batch_prepare_.floor_plan_bit=1U<<14U;
        std::cerr<<"[inner-floor] entries="<<at<<" coded="<<coded<<" disagree="<<disagree
                 <<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count()<<'\n';
    }
    // What a Net with one end at (x,y) beyond the box pays over the row's own Lines: each Line beyond the box, twice.
    [[nodiscard]] unsigned inner_floor_excess(int x,int y,int lx,int hx,int ly,int hy)const {
        const int cx=std::clamp(x,lx,hx),cy=std::clamp(y,ly,hy);
        return 2U*(geo_vpre()[unsigned(std::max(x,cx))]-geo_vpre()[unsigned(std::min(x,cx))]+
                   geo_hpre()[unsigned(std::max(y,cy))]-geo_hpre()[unsigned(std::min(y,cy))]);
    }
    // True when the Net between the row's endpoint (x,y) and (nx,ny) is ordinary: a legal cell outside every Block, and
    // not along a Block's row across its columns, where it jumps or pays the Block's fee.
    [[nodiscard]] static bool inner_floor_plain(int x,int y,int nx,int ny) {
        const bool band=!((unsigned(ny)*1311U>>16U)&1U);
        const bool block=(unsigned(nx-76)<14U&&band)|(nx<16&&ny<100);
        const bool across=(ny==y)&band&(std::min(x,nx)<=89)&(std::max(x,nx)>=76);
        return (unsigned(nx)<120U)&(unsigned(ny)<550U)&!block&!across;
    }
    // What this row's winning Nets add, at most the gap to the next group on either end. An ordinary Net costs only the
    // Lines beyond the box. Any other Net pays at least the largest stored gap (a Block's fee, or it does not exist).
    [[nodiscard]] inline unsigned inner_floor_raise(unsigned info,int sx,int sy,int tx,int ty)const {
        const int lx=std::min(sx,tx),hx=std::max(sx,tx),ly=std::min(sy,ty),hy=std::max(sy,ty);
        const auto pay=[&](unsigned code,unsigned group,int sign,int x,int y) {
            const unsigned cap=kInnerFloorLevels[code];
            if(!cap)return 0U;
            const int ax=x+sign*kInnerFloorDx[group],ay=y+sign*kInnerFloorDy[group];
            return inner_floor_plain(x,y,ax,ay)?std::min(cap,inner_floor_excess(ax,ay,lx,hx,ly,hy)):cap;
        };
        return std::max(pay((info>>8U)&15U,info&15U,1,sx,sy),pay(info>>12U,(info>>4U)&15U,-1,tx,ty));
    }
    // The floor of one tile's inner lanes, as above, with no branch on the lanes. facts is the high half of the lane's
    // table word.
    __attribute__((target("avx2"),always_inline))
    inline __m256i inner_floor8(__m256i lanes,__m256i ns,__m256i d,__m256i facts,__m256i core,__m256i additive)const {
        const auto zero=_mm256_setzero_si256(),all=_mm256_set1_epi32(-1),low16=_mm256_set1_epi32(65535);
        const auto info=_mm256_and_si256(lanes,facts);
        const auto nibble=_mm256_set1_epi32(15);
        const auto gs=_mm256_and_si256(info,nibble),gt=_mm256_and_si256(_mm256_srli_epi32(info,4),nibble);
        const auto code_s=_mm256_and_si256(_mm256_srli_epi32(info,8),nibble),code_t=_mm256_srli_epi32(info,12);
        // A Net group as x in the low half and y in the high half.
        static constexpr std::array<int,8> kHorizontal alignas(32)={1&65535,2,4,10,-1&65535,-2&65535,-4&65535,-10&65535};
        static constexpr std::array<int,8> kVertical alignas(32)={1<<16,2<<16,4<<16,12<<16,int(0xffff0000U),int(0xfffe0000U),int(0xfffc0000U),int(0xfff40000U)};
        const auto horizontal=_mm256_load_si256(reinterpret_cast<const __m256i*>(kHorizontal.data()));
        const auto vertical=_mm256_load_si256(reinterpret_cast<const __m256i*>(kVertical.data()));
        const auto group_delta=[&](__m256i g){
            return _mm256_castps_si256(_mm256_blendv_ps(_mm256_castsi256_ps(_mm256_permutevar8x32_epi32(horizontal,g)),
                _mm256_castsi256_ps(_mm256_permutevar8x32_epi32(vertical,g)),_mm256_castsi256_ps(_mm256_slli_epi32(g,28))));
        };
        const auto nt=_mm256_add_epi16(ns,d);
        const auto a=_mm256_add_epi16(ns,group_delta(gs)),b=_mm256_sub_epi16(nt,group_delta(gt));
        // An ordinary Net: a legal cell outside every Block. These lanes start outside the Blocks, and a Net of at most 10
        // columns that crosses them lands in one.
        const auto plain=[&](__m256i point){
            const auto x=_mm256_and_si256(point,low16),y=_mm256_srli_epi32(point,16);
            const auto inside=_mm256_cmpeq_epi32(_mm256_cmpeq_epi16(_mm256_min_epu16(point,_mm256_set1_epi32(119|(549<<16))),point),all);
            const auto band=_mm256_cmpeq_epi32(_mm256_and_si256(_mm256_mulhi_epu16(point,_mm256_set1_epi32(1311<<16)),_mm256_set1_epi32(1<<16)),zero);
            const auto from76=_mm256_sub_epi32(x,_mm256_set1_epi32(76));
            const auto block=_mm256_or_si256(_mm256_and_si256(band,_mm256_cmpeq_epi32(_mm256_min_epu32(from76,_mm256_set1_epi32(13)),from76)),
                _mm256_and_si256(_mm256_cmpgt_epi32(_mm256_set1_epi32(16),x),_mm256_cmpgt_epi32(_mm256_set1_epi32(100),y)));
            return _mm256_andnot_si256(block,inside);
        };
        const auto table=[](const std::uint8_t* bytes){
            return _mm256_broadcastsi128_si256(_mm_load_si128(reinterpret_cast<const __m128i*>(bytes)));
        };
        const auto index_only=_mm256_set1_epi32(int(0x80808000U));
        const auto levels=table(batch_prepare_.floor_levels);
        const auto cap_s=_mm256_shuffle_epi8(levels,_mm256_or_si256(code_s,index_only));
        const auto cap_t=_mm256_shuffle_epi8(levels,_mm256_or_si256(code_t,index_only));
        // Each Line beyond the box, twice. Both Nets at once: first in the low half, last in the high half.
        const auto line_low=table(batch_prepare_.vertical_line.low),line_high=table(batch_prepare_.vertical_line.high);
        const auto line_step_at=table(batch_prepare_.vertical_line.step_at),line_step=table(batch_prepare_.vertical_line.step);
        const auto vline=[&](__m256i columns){
            const auto group=_mm256_or_si256(_mm256_srli_epi16(columns,3),_mm256_set1_epi16(short(0x8000)));
            const auto start=_mm256_or_si256(_mm256_shuffle_epi8(line_low,group),_mm256_slli_epi16(_mm256_shuffle_epi8(line_high,group),8));
            const auto within=_mm256_and_si256(columns,_mm256_set1_epi16(7));
            return _mm256_add_epi16(start,_mm256_and_si256(_mm256_shuffle_epi8(line_step,group),
                _mm256_cmpgt_epi16(_mm256_add_epi16(within,_mm256_set1_epi16(1)),_mm256_shuffle_epi8(line_step_at,group))));
        };
        const auto hline=[](__m256i rows){
            return _mm256_slli_epi16(_mm256_srli_epi16(_mm256_add_epi16(_mm256_mulhi_epu16(rows,_mm256_set1_epi16(1311)),_mm256_set1_epi16(1)),1),3);
        };
        const auto lo=_mm256_min_epi16(ns,nt),hi=_mm256_max_epi16(ns,nt);
        const auto columns=_mm256_blend_epi16(a,_mm256_slli_epi32(b,16),0xaa);
        const auto rows=_mm256_blend_epi16(_mm256_srli_epi32(a,16),b,0xaa);
        const auto near_columns=_mm256_min_epi16(_mm256_max_epi16(columns,_mm256_blend_epi16(lo,_mm256_slli_epi32(lo,16),0xaa)),_mm256_blend_epi16(hi,_mm256_slli_epi32(hi,16),0xaa));
        const auto near_rows=_mm256_min_epi16(_mm256_max_epi16(rows,_mm256_blend_epi16(_mm256_srli_epi32(lo,16),lo,0xaa)),_mm256_blend_epi16(_mm256_srli_epi32(hi,16),hi,0xaa));
        const auto excess=_mm256_slli_epi16(_mm256_add_epi16(_mm256_abs_epi16(_mm256_sub_epi16(vline(columns),vline(near_columns))),
                                                            _mm256_abs_epi16(_mm256_sub_epi16(hline(rows),hline(near_rows)))),1);
        // Any other Net pays at least the largest stored gap, so its end stops at the gap.
        const auto raise=_mm256_max_epu32(
            _mm256_min_epu32(cap_s,_mm256_or_si256(_mm256_and_si256(excess,low16),_mm256_andnot_si256(plain(a),all))),
            _mm256_min_epu32(cap_t,_mm256_or_si256(_mm256_srli_epi32(excess,16),_mm256_andnot_si256(plain(b),all))));
        // A raise of zero leaves the floor at most the uncorrected value: it must not lift a row.
        return _mm256_and_si256(_mm256_cmpgt_epi32(raise,zero),_mm256_add_epi32(_mm256_add_epi32(core,additive),raise));
    }
    // A row on the scalar route, after its value. reached says the correction body ran for it.
    [[nodiscard]] std::uint32_t inner_floor_apply(const InnerFloorRow& q,std::uint32_t value)const {
        if(!q.reached||!inner_floor_built_)return value;
        const int dx=q.tx-q.sx,dy=q.ty-q.sy;
        // A skip Net's row: its table row is for another width.
        if(std::min(q.sx,q.tx)<76&&std::max(q.sx,q.tx)>89&&q.sy/50==q.ty/50&&(q.sy/50)%2==0)return value;
        std::uint32_t word;
        std::memcpy(&word,inner_floor_word(q.sc,dx,dy,q.tc),4U);
        const unsigned info=word>>16U;
        if(!info)return value;
        const unsigned raise=inner_floor_raise(info,q.sx,q.sy,q.tx,q.ty);
        if(!raise)return value;
        const std::uint32_t floor=(word&65535U)+q.additive+inner_floor_line(q.sx,q.sy,q.tx,q.ty)+raise;
        return std::max(value,floor);
    }
    void inner_floor_prefetch(const InnerFloorRow& q)const {
        if(!q.reached||!inner_floor_built_)return;
        __builtin_prefetch(inner_floor_word(q.sc,q.tx-q.sx,q.ty-q.sy,q.tc),0,1);
    }
