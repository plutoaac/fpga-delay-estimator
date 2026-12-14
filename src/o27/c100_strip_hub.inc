// Rows with both normalized endpoints in the Block columns and a Block between them.
//
// Every path passes that Block at x<=75 or x>=90, so the delay is the minimum over long vertical
// Nets beside the Block of free(source -> driver) + free(driver -> target) + Lines. Both ends must
// agree on the column, the lane and the row of that Net; relaxing any of the three loses most of
// the accuracy, so the tables keep all three.
//
// Far from an endpoint the free distance to a lane grows by that lane's hop cost every 12 rows, so
// one table per (port, dx, direction) answers every row: 12 rows measured at kStripFarBase. An
// endpoint closer than R212_STRIP_HUB_R0 rows to its Block instead reads the rows that the Block's
// near row really allows; if both ends are close, each gives a bound and the larger one is used.
//
// Each row of a block holds 8 lanes in one byte each, after removing 10 ps per row of distance, so
// a hub's value is F'+G'+10*dy+k*(hop[lane]-120) exactly. Rows pair up in memory order: source
// rows ascend and target rows are stored reversed, doubled where a read may wrap past 12 rows.
//
// One small record per (port, direction, x) holds both ends' best values per column. Their sum
// orders the 8 columns next to the Block, and only the first R212_STRIP_HUB_COLUMNS are read. The
// stream first prefetches those records, then, two tiles later, the rows of the chosen columns.
//
// Built at startup from the exact band core. No Gold, model or per-query state.
private:
    static constexpr unsigned kStripNear=R212_STRIP_HUB_R0+10U;
    static constexpr unsigned kStripRows=24U+kStripNear;                 // Far rows twice, then near rows.
    static constexpr unsigned kStripBlockBytes=(kStripRows*8U+63U)&~63U;
    static constexpr unsigned kStripDx=35U;                              // dx in -17..17: column minus x in 76..89.
    static constexpr int kStripFarBase=36;
    static constexpr int kStripSlope=10;
    static constexpr int kStripHopBias=16;
    static constexpr int kStripMinHops=-1,kStripMaxHops=45;
    static constexpr unsigned kStripColumns=R212_STRIP_HUB_COLUMNS;
    static constexpr std::uint8_t kStripColumnX[8]={72,73,74,75,90,91,92,93};
    static_assert(kStripColumns>=1U && kStripColumns<=3U,"strip hub columns per row");
    static_assert(R212_STRIP_HUB_R0>=12 && R212_STRIP_HUB_R0<=36,"strip hub near rows");
    static_assert(kStripBlockBytes<=768U,"strip hub block size");

    // One evaluation's rows, identical for every column of the row.
    struct StripPlan {
        std::uint16_t f_off,g_off;      // Byte offset of the first row in a block.
        std::uint8_t split;             // Rows before it use the first hop count, the others the second.
        std::int8_t k_low;              // The smaller of the two hop counts, which differ by one.
        std::uint8_t first_is_next;     // The first hop count is the larger one.
        std::uint8_t near_sections;     // Bit 0: source reads near rows. Bit 1: target reads near rows.
    };
    static_assert(sizeof(StripPlan)==8,"strip hub plan record");
    struct StripHubLane {
        std::uint32_t additive;         // First Net fee plus Lines of the normalized bounding box.
        std::uint16_t source,target;    // Class*2+direction.
        std::uint16_t dy;
        std::uint8_t xs,xt;             // x-76.
        std::uint8_t rs,rt;             // Rows from each endpoint to its Block.
        std::uint8_t planned,both_near;
        StripPlan plan;
        std::uint32_t f_block[kStripColumns],g_block[kStripColumns];  // Byte offset of each chosen column's block.
        std::int16_t base[kStripColumns];                             // Both ends' bases for this plan.
        std::uint8_t column[kStripColumns];
    };

    // Both sections' best values of one end per column.
    struct alignas(32) StripEndBases {std::int16_t far[8],near[8];};
    static_assert(sizeof(StripEndBases)==32,"strip hub end record");
    struct StripHubTables {
        std::vector<std::uint8_t,C100DefaultInitAllocator<std::uint8_t>> source_owner,target_owner;
        const std::uint8_t* source=nullptr;
        const std::uint8_t* target=nullptr;
        std::vector<StripEndBases> source_bases,target_bases;
        alignas(32) std::uint8_t row_mask[13][96]{};         // Rows before the split index are all ones.
        alignas(16) std::uint16_t column_taken[8][8]{};      // One column's lane all ones.
        std::uint64_t hops[2][kStripMaxHops-kStripMinHops+1]{};       // k*(hop-minimum)+bias per lane.
        std::uint64_t hops_next[2][kStripMaxHops-kStripMinHops+1]{};  // Same, one hop above the lower count.
        std::array<int,2> hop_minimum{};
        std::array<std::array<int,8>,2> hop{};
        mutable std::uint64_t exact_columns=0;
    } strip_hub_;

    // Whole huge pages, requested before the first touch.
    static const std::uint8_t* strip_aligned(std::vector<std::uint8_t,C100DefaultInitAllocator<std::uint8_t>>& owner,std::size_t bytes) {
        constexpr std::size_t huge=std::size_t(1)<<21U;
        const auto rounded=(bytes+huge-1U)&~(huge-1U);
        owner.resize(rounded+huge);
        const auto at=(reinterpret_cast<std::uintptr_t>(owner.data())+huge-1U)&~std::uintptr_t(huge-1U);
        c100_hint_huge_pages(reinterpret_cast<void*>(at),rounded);
        return reinterpret_cast<const std::uint8_t*>(at);
    }
    int strip_core(unsigned sc,unsigned tc,int dx,int dy)const {
        const auto value=core_only(sc,tc,dx,dy);
        return value>=30000U?30000:int(value);
    }

    void initialize_strip_hub(const Architecture& a) {
        const auto started=p43::cpu_clock();
        std::array<std::array<unsigned,8>,2> lane_source{},lane_target{};
        std::array<unsigned,2> found{};
        for(unsigned p=0;p<496;++p) {
            const auto* n=a.net_from(static_cast<std::uint16_t>(p));
            if(!n||n->delta_x!=0||std::abs(int(n->delta_y))!=12)continue;
            const unsigned dir=n->delta_y>0?0U:1U;
            if(found[dir]>=8)throw std::runtime_error("strip hub lane count");
            if(source_class_by_port_[p]<0||target_[p]<0)throw std::runtime_error("strip hub lane classes");
            lane_source[dir][found[dir]]=unsigned(source_class_by_port_[p]);
            lane_target[dir][found[dir]]=unsigned(target_[p]);
            ++found[dir];
        }
        if(found[0]!=8||found[1]!=8)throw std::runtime_error("strip hub lane count");
        for(unsigned dir=0;dir<2;++dir) {
            const int sign=dir?-1:1;
            int minimum=1<<20;
            for(unsigned l=0;l<8;++l) {
                // A driver's own hop: the Net lands 12 rows on, then the lane continues.
                strip_hub_.hop[dir][l]=strip_core(lane_source[dir][l],lane_target[dir][l],0,sign*48)-
                                       strip_core(lane_source[dir][l],lane_target[dir][l],0,sign*36);
                minimum=std::min(minimum,strip_hub_.hop[dir][l]);
            }
            if(minimum<kStripSlope*12+1||minimum>kStripSlope*12+40)throw std::runtime_error("strip hub hop range");
            strip_hub_.hop_minimum[dir]=minimum;
            for(int k=kStripMinHops;k<=kStripMaxHops;++k) {
                std::uint64_t plain=0,next=0;
                for(unsigned l=0;l<8;++l) {
                    const int value=k*(strip_hub_.hop[dir][l]-minimum)+kStripHopBias;
                    plain|=std::uint64_t(std::clamp(value,0,255))<<(8U*l);
                    next|=std::uint64_t(std::clamp(value+minimum-kStripSlope*12,0,255))<<(8U*l);
                }
                strip_hub_.hops[dir][k-kStripMinHops]=plain;
                strip_hub_.hops_next[dir][k-kStripMinHops]=next;
            }
        }
        for(unsigned split=0;split<=12U;++split)
            for(unsigned row=0;row<split;++row)
                std::memset(strip_hub_.row_mask[split]+8U*row,0xff,8U);
        for(unsigned c=0;c<8U;++c)strip_hub_.column_taken[c][c]=0xffffU;
        const auto keys_source=std::size_t(208)*2U*kStripDx,keys_target=std::size_t(288)*2U*kStripDx;
        strip_hub_.source=strip_aligned(strip_hub_.source_owner,keys_source*kStripBlockBytes);
        strip_hub_.target=strip_aligned(strip_hub_.target_owner,keys_target*kStripBlockBytes);
        std::vector<std::int16_t> source_base(keys_source*2U),target_base(keys_target*2U);
        std::array<int,12U*8U> far_values{};
        std::array<int,kStripNear*8U> near_values{};
        const auto store=[&](const std::uint8_t* table,std::vector<std::int16_t>& bases,std::size_t key) {
            const int far_minimum=*std::min_element(far_values.begin(),far_values.end());
            const int near_minimum=*std::min_element(near_values.begin(),near_values.end());
            if(far_minimum<-32768||far_minimum>32767||near_minimum<-32768||near_minimum>32767)
                throw std::runtime_error("strip hub base range");
            bases[key*2U]=static_cast<std::int16_t>(far_minimum);
            bases[key*2U+1U]=static_cast<std::int16_t>(near_minimum);
            auto* out=const_cast<std::uint8_t*>(table)+key*kStripBlockBytes;
            for(unsigned i=0;i<far_values.size();++i)
                out[i]=out[i+96U]=static_cast<std::uint8_t>(std::min(far_values[i]-far_minimum,255));
            for(unsigned i=0;i<near_values.size();++i)
                out[192U+i]=static_cast<std::uint8_t>(std::min(near_values[i]-near_minimum,255));
        };
        for(unsigned dir=0;dir<2;++dir) {
            const int sign=dir?-1:1;
            for(unsigned dxi=0;dxi<kStripDx;++dxi) {
                const int dx=int(dxi)-17;
                for(unsigned sc=0;sc<208;++sc) {
                    for(unsigned l=0;l<8;++l) {
                        for(unsigned r=0;r<12U;++r) {
                            const int rows=kStripFarBase+int(r);
                            far_values[r*8U+l]=strip_core(sc,lane_target[dir][l],dx,sign*rows)-kStripSlope*rows;
                        }
                        for(unsigned r=0;r<kStripNear;++r) {
                            const int rows=int(r)-11;
                            near_values[r*8U+l]=strip_core(sc,lane_target[dir][l],dx,sign*rows)-kStripSlope*rows;
                        }
                    }
                    store(strip_hub_.source,source_base,(std::size_t(sc)*2U+dir)*kStripDx+dxi);
                }
                for(unsigned tc=0;tc<288;++tc) {
                    for(unsigned l=0;l<8;++l) {
                        // Reversed rows. The driver's Net lands 12 rows on; the core starts there.
                        for(unsigned r=0;r<12U;++r) {
                            const int rows=kStripFarBase+11-int(r);
                            far_values[r*8U+l]=strip_core(lane_source[dir][l],tc,dx,sign*(rows-12))-kStripSlope*rows;
                        }
                        for(unsigned r=0;r<kStripNear;++r) {
                            const int rows=R212_STRIP_HUB_R0+11-int(r);
                            near_values[r*8U+l]=strip_core(lane_source[dir][l],tc,dx,sign*(rows-12))-kStripSlope*rows;
                        }
                    }
                    store(strip_hub_.target,target_base,(std::size_t(tc)*2U+dir)*kStripDx+dxi);
                }
            }
        }
        // The same bases by column, reachable with one load per end.
        const auto fill=[&](std::vector<StripEndBases>& out,const std::vector<std::int16_t>& bases,std::size_t ports,bool source) {
            out.resize(ports*2U*14U);
            for(std::size_t key=0;key<ports*2U;++key)for(unsigned x=0;x<14U;++x) {
                auto& entry=out[key*14U+x];
                for(unsigned c=0;c<8U;++c) {
                    const int dx=source?int(kStripColumnX[c])-76-int(x):76+int(x)-int(kStripColumnX[c]);
                    const auto at=(key*kStripDx+unsigned(dx+17))*2U;
                    entry.far[c]=bases[at];
                    entry.near[c]=bases[at+1U];
                }
            }
        };
        fill(strip_hub_.source_bases,source_base,208U,true);
        fill(strip_hub_.target_bases,target_base,288U,false);
        const auto finished=p43::cpu_clock();
        std::cerr<<"[strip-hub-startup] columns="<<kStripColumns<<" near_rows="<<R212_STRIP_HUB_R0<<" far_base="<<kStripFarBase
                 <<" table_bytes="<<(keys_source+keys_target)*kStripBlockBytes<<" end_records_bytes="<<(strip_hub_.source_bases.size()+strip_hub_.target_bases.size())*sizeof(StripEndBases)
                 <<" build_cpu_seconds="<<double(finished-started)/CLOCKS_PER_SEC<<" hops_north=";
        for(unsigned l=0;l<8;++l)std::cerr<<strip_hub_.hop[0][l]<<(l<7?",":"");
        std::cerr<<" hops_south=";
        for(unsigned l=0;l<8;++l)std::cerr<<strip_hub_.hop[1][l]<<(l<7?",":"");
        std::cerr<<'\n';
    }
public:
    void report_strip_hub()const {
        std::cerr<<"[strip-hub-complete] exact_columns="<<strip_hub_.exact_columns<<'\n';
    }
private:

    // Mode 0: both ends use the far table. 1: source near. 2: target near. Written without
    // branches because the mode of a row is close to random.
    static StripPlan strip_plan(int dy,int rs,int rt,bool near_s,bool near_t) {
        const int two=int(near_t)&(1-int(near_s));   // Mode 2.
        const int s_mask=-int(near_s),t_mask=-two;
        const int rows=2*kStripFarBase+(s_mask&(rs-kStripFarBase-12))+(t_mask&(rt-kStripFarBase+12));
        const int x=dy-rows;
        const int c=(x+1200)%12;
        const int k=(x-c)/12;
        StripPlan p;
        p.f_off=static_cast<std::uint16_t>((s_mask&(192+(rs-1)*8))|(t_mask&(c*8)));
        p.g_off=static_cast<std::uint16_t>((t_mask&(192+(R212_STRIP_HUB_R0-1-rt)*8))|(~t_mask&((11-c)*8)));
        p.split=static_cast<std::uint8_t>((t_mask&(12-c))|(~t_mask&(c+1)));
        // Modes 0 and 1: rows before the split use k hops, the others k-1. Mode 2: k and k+1.
        p.k_low=static_cast<std::int8_t>(k-1+two);
        p.first_is_next=static_cast<std::uint8_t>(1-two);
        p.near_sections=static_cast<std::uint8_t>(int(near_s)|(two<<1));
        return p;
    }

    // One column's sums without byte saturation, for the rare column that reaches the limit.
    __attribute__((noinline,target("avx2")))
    int strip_hub_exact_column(const StripHubLane& q,const StripPlan& p,unsigned i,int base)const {
        const unsigned dir=q.source&1U;
        ++strip_hub_.exact_columns;
        const auto* f=strip_hub_.source+q.f_block[i]+p.f_off;
        const auto* g=strip_hub_.target+q.g_block[i]+p.g_off;
        const int k_first=int(p.k_low)+int(p.first_is_next),k_other=int(p.k_low)+1-int(p.first_is_next);
        // Sums fit 16 signed bits: two bytes and at most 46 hops of under 25 ps above the slope.
        alignas(16) std::int16_t hop[8];
        for(unsigned l=0;l<8;++l)hop[l]=static_cast<std::int16_t>(strip_hub_.hop[dir][l]-kStripSlope*12);
        const auto h=_mm_load_si128(reinterpret_cast<const __m128i*>(hop));
        const auto first=_mm_mullo_epi16(h,_mm_set1_epi16(static_cast<short>(k_first)));
        const auto other=_mm_mullo_epi16(h,_mm_set1_epi16(static_cast<short>(k_other)));
        auto least=_mm_set1_epi16(32767);
        for(int row=0;row<12;++row) {
            const auto fv=_mm_cvtepu8_epi16(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(f+row*8)));
            const auto gv=_mm_cvtepu8_epi16(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(g+row*8)));
            least=_mm_min_epi16(least,_mm_add_epi16(_mm_add_epi16(fv,gv),row<p.split?first:other));
        }
        const int low=int(_mm_cvtsi128_si32(_mm_minpos_epu16(_mm_xor_si128(least,_mm_set1_epi16(short(0x8000)))))&0xffff)-32768;
        return base+low;
    }

    __attribute__((target("avx2")))
    std::uint32_t strip_hub_eval(const StripHubLane& q,const StripPlan& p,const std::int16_t* bases)const {
        const unsigned dir=q.source&1U;
        const std::uint64_t low_bytes=strip_hub_.hops[dir][int(p.k_low)-kStripMinHops];
        const std::uint64_t next_bytes=strip_hub_.hops_next[dir][int(p.k_low)+1-kStripMinHops];
        const auto first=_mm256_set1_epi64x(static_cast<long long>(p.first_is_next?next_bytes:low_bytes));
        const auto other=_mm256_set1_epi64x(static_cast<long long>(p.first_is_next?low_bytes:next_bytes));
        const auto* mask=reinterpret_cast<const __m256i*>(strip_hub_.row_mask[p.split]);
        const auto add0=_mm256_blendv_epi8(other,first,_mm256_load_si256(mask));
        const auto add1=_mm256_blendv_epi8(other,first,_mm256_load_si256(mask+1));
        const auto add2=_mm256_blendv_epi8(other,first,_mm256_load_si256(mask+2));
        const int minimum_hop=strip_hub_.hop_minimum[dir]-kStripSlope*12;
        const int scale=int(p.k_low)*minimum_hop-kStripHopBias;   // From byte sums to F'+G'+k*(hop-120).
        int best=1<<30;
        for(unsigned i=0;i<kStripColumns;++i) {
            const auto* f=reinterpret_cast<const __m256i*>(strip_hub_.source+q.f_block[i]+p.f_off);
            const auto* g=reinterpret_cast<const __m256i*>(strip_hub_.target+q.g_block[i]+p.g_off);
            auto minimum=_mm256_adds_epu8(_mm256_adds_epu8(_mm256_loadu_si256(f),_mm256_loadu_si256(g)),add0);
            minimum=_mm256_min_epu8(minimum,_mm256_adds_epu8(_mm256_adds_epu8(_mm256_loadu_si256(f+1),_mm256_loadu_si256(g+1)),add1));
            minimum=_mm256_min_epu8(minimum,_mm256_adds_epu8(_mm256_adds_epu8(_mm256_loadu_si256(f+2),_mm256_loadu_si256(g+2)),add2));
            auto folded=_mm_min_epu8(_mm256_castsi256_si128(minimum),_mm256_extracti128_si256(minimum,1));
            folded=_mm_min_epu8(folded,_mm_srli_epi16(folded,8));
            const int low=_mm_cvtsi128_si32(_mm_minpos_epu16(folded))&0xffff;
            // A saturated column is at least its base plus 255: often it cannot beat the first column.
            if(__builtin_expect(low<255,1)) {
                // Which column wins is close to random, so no branch.
                const int gain=low+int(bases[i])+scale-best;
                best+=gain&(gain>>31);
            }
            else if(255+int(bases[i])+scale<best)best=std::min(best,strip_hub_exact_column(q,p,i,int(bases[i])));
        }
        return std::uint32_t(best+kStripSlope*int(q.dy));
    }

    // Pick the columns with the smallest sums of far bases, and the row's plan.
    __attribute__((target("avx2")))
    void strip_hub_choose(StripHubLane& q)const {
        const auto& ends=strip_hub_.source_bases[std::size_t(q.source)*14U+q.xs];
        const auto& endt=strip_hub_.target_bases[std::size_t(q.target)*14U+q.xt];
        const bool near_s=q.rs<R212_STRIP_HUB_R0,near_t=q.rt<R212_STRIP_HUB_R0;
        q.both_near=near_s&near_t;
        q.plan=strip_plan(q.dy,q.rs,q.rt,near_s,near_t);
        const auto* base_s=ends.far+(q.plan.near_sections&1U)*8U;
        const auto* base_t=endt.far+((q.plan.near_sections>>1U)&1U)*8U;
        // As u16, so that minpos orders them.
        auto bounds=_mm_xor_si128(_mm_add_epi16(_mm_load_si128(reinterpret_cast<const __m128i*>(ends.far)),
                                                _mm_load_si128(reinterpret_cast<const __m128i*>(endt.far))),_mm_set1_epi16(short(0x8000)));
        const std::size_t source_row=std::size_t(q.source)*kStripDx,target_row=std::size_t(q.target)*kStripDx;
        for(unsigned i=0;i<kStripColumns;++i) {
            const unsigned index=(unsigned(_mm_cvtsi128_si32(_mm_minpos_epu16(bounds)))>>16U)&7U;
            bounds=_mm_or_si128(bounds,_mm_load_si128(reinterpret_cast<const __m128i*>(strip_hub_.column_taken[index])));
            const int column=kStripColumnX[index];
            q.column[i]=static_cast<std::uint8_t>(index);
            q.f_block[i]=static_cast<std::uint32_t>((source_row+unsigned(column-76-int(q.xs)+17))*kStripBlockBytes);
            q.g_block[i]=static_cast<std::uint32_t>((target_row+unsigned(76+int(q.xt)-column+17))*kStripBlockBytes);
            q.base[i]=static_cast<std::int16_t>(base_s[index]+base_t[index]);
        }
        q.planned=1;
    }
    static void strip_prefetch_rows(const std::uint8_t* at) {
        __builtin_prefetch(at,0,1);
        __builtin_prefetch(at+63U,0,1);
        __builtin_prefetch(at+95U,0,1);
    }
    // Second stream stage: the end records are cached by now, so choose and fetch the rows.
    __attribute__((noinline))
    void strip_hub_prefetch_rows(StripHubLane& q)const {
        strip_hub_choose(q);
        const auto& p=q.plan;
        for(unsigned i=0;i<kStripColumns;++i) {
            strip_prefetch_rows(strip_hub_.source+q.f_block[i]+p.f_off);
            strip_prefetch_rows(strip_hub_.target+q.g_block[i]+p.g_off);
        }
        if(q.both_near) {
            const auto second=strip_plan(q.dy,q.rs,q.rt,false,true);
            for(unsigned i=0;i<kStripColumns;++i) {
                strip_prefetch_rows(strip_hub_.source+q.f_block[i]+second.f_off);
                strip_prefetch_rows(strip_hub_.target+q.g_block[i]+second.g_off);
            }
        }
    }

    __attribute__((noinline))
    std::uint32_t strip_hub_value(StripHubLane& q)const {
        if(!q.planned)strip_hub_choose(q);
        std::uint32_t core=strip_hub_eval(q,q.plan,q.base);
        if(q.both_near) {
            // Both ends are close: the target's bound with its own rows and bases.
            const auto second=strip_plan(q.dy,q.rs,q.rt,false,true);
            const auto& ends=strip_hub_.source_bases[std::size_t(q.source)*14U+q.xs];
            const auto& endt=strip_hub_.target_bases[std::size_t(q.target)*14U+q.xt];
            std::int16_t bases[kStripColumns];
            for(unsigned i=0;i<kStripColumns;++i)bases[i]=static_cast<std::int16_t>(ends.far[q.column[i]]+endt.near[q.column[i]]);
            core=std::max(core,strip_hub_eval(q,second,bases));
        }
        return finite_delay_sum(core,q.additive);
    }

    StripHubLane strip_hub_lane(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty,std::uint32_t additive)const {
        const int up=int(ty>sy),down=1-up;   // The direction of a row is close to random: no branch on it.
        StripHubLane q;
        q.additive=additive;
        q.source=static_cast<std::uint16_t>(sc*2U+unsigned(down));
        q.target=static_cast<std::uint16_t>(tc*2U+unsigned(down));
        q.dy=static_cast<std::uint16_t>(std::abs(ty-sy));
        q.xs=static_cast<std::uint8_t>(sx-76);q.xt=static_cast<std::uint8_t>(tx-76);
        // Both endpoints are in open rows 50..99 of their hundred. Up: rows to the Block above the source and below the
        // target. Down: the other way round.
        const int ps=sy%100,pt=ty%100;
        q.rs=static_cast<std::uint8_t>(up*(100-ps)+down*(ps-49));
        q.rt=static_cast<std::uint8_t>(up*(pt-49)+down*(100-pt));
        q.planned=0;
        return q;
    }
    // First stream stage: record the row and fetch both end records.
    __attribute__((noinline))
    StripHubLane strip_hub_prepare(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty,std::uint32_t additive)const {
        const auto q=strip_hub_lane(sc,tc,sx,sy,tx,ty,additive);
        __builtin_prefetch(strip_hub_.source_bases.data()+std::size_t(q.source)*14U+q.xs,0,1);
        __builtin_prefetch(strip_hub_.target_bases.data()+std::size_t(q.target)*14U+q.xt,0,1);
        return q;
    }
