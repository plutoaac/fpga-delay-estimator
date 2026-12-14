// Rows inside one band with their ends on opposite sides of the Block columns.
//
// The descriptor prices such a row with a Net over the columns, which pays the Block's fee. Near the band's edge it is often
// cheaper to leave the band, cross the columns in an open row and come back. The real paths do that on one long horizontal lane,
// which they join before the columns and leave after them. So this route is the minimum over the first open rows beside the
// band, the 8 lanes and the 10 columns where a lane can start of free(source -> lane) + hops + free(landing -> target) + Lines,
// and the row takes the smaller of the two routes.
//
// One table per end, by (port, direction, above or below, rows to the open row, columns to the lane's start or landing, lane),
// in bytes after removing 12 ps per column and a base per all but the last two. Between the two ends the columns add up to the
// same number for every start, so sums compare directly. An end further away than the table moves to the table's range by whole
// hops of the lane. The source's columns ascend and the target's descend, so one load per end covers a run of starts.
//
// Built at startup from the exact band core. All other rows are untouched. No Gold, model or per-query state.
private:
    static constexpr int kBandHubOpenRows=R212_BAND_HUB_OPEN_ROWS;
    static constexpr int kBandHubRows=std::min(R212_BAND_HUB_SUM-1,50)+kBandHubOpenRows-1;   // Rows from an end to the open row, from 1.
    static constexpr int kBandHubColumnMin=-9,kBandHubColumnMax=R212_BAND_HUB_COLUMN_MAX;
    static constexpr std::size_t kBandHubRowBytes=std::size_t(kBandHubColumnMax-kBandHubColumnMin+1)*8U;
    static constexpr int kBandHubSlope=12;
    // A row reads the tables only if its value is this far above the route's bound. Below it the bytes rarely leave room and the rare
    // gains are small: on balanced rows, 38% of the reads for 1% of the total lowering.
    static constexpr int kBandHubMargin=R212_BAND_HUB_MARGIN;
    static constexpr unsigned kBandHubFolds=8U;
    static_assert(kBandHubOpenRows>=1 && kBandHubOpenRows<=4,"band hub open rows");
    static_assert(R212_BAND_HUB_SUM>=2 && kBandHubRows<=60,"band hub rows");
    static_assert(kBandHubColumnMax>=19,"band hub columns: an end moves by at most 7 hops in all");
    struct BandHubTables {
        std::vector<std::uint8_t,C100DefaultInitAllocator<std::uint8_t>> owner;
        const std::uint8_t* source=nullptr;
        const std::uint8_t* target=nullptr;
        std::int16_t* source_base=nullptr;
        std::int16_t* target_base=nullptr;
        // The smallest base of any port and open row, by direction, above or below and rows: a row that cannot win even with these
        // reads no memory.
        std::int16_t least_source[2][2][kBandHubRows+1]{},least_target[2][2][kBandHubRows+1]{};
        // By total moved hops. Starts 6..9 take one more hop over the same columns; that is in hop_far, so one base serves both.
        std::uint64_t hop_near[2][kBandHubFolds]{},hop_far[2][kBandHubFolds]{};
        int hop_base[2][kBandHubFolds]{};
        // Lines paid twice by going back past an end, by direction, the end's x and start, from start 9 to start 0.
        alignas(16) std::uint8_t extra_source[2][120][16]{},extra_target[2][120][16]{};
#if R212_BAND_HUB_COUNT
        mutable std::uint64_t ids=0,gated=0,passed=0,planned=0,lowered=0;
#endif
    } band_hub_;
    struct BandHubPlan {
        const std::uint8_t* source;       // First open row, start 9: starts 9..0.
        const std::uint8_t* target;       // First open row, start 5: starts 5..0, 9..6.
        const std::int16_t* base_source;
        const std::int16_t* base_target;
        std::uint64_t hop_near,hop_far;
        const std::uint8_t* extra_source;
        const std::uint8_t* extra_target;
        std::uint32_t id;
        int fixed;                        // All that does not depend on the open row, the start or the lane.
    };
    struct BandHubEnds {
        int rx,ry,qx,qy,sx,sy,tx,ty;
        unsigned sc,tc;
    };
    [[nodiscard]] static std::size_t band_hub_key(unsigned port,unsigned direction,unsigned up,int rows) {
        return ((std::size_t(port)*2U+direction)*2U+up)*std::size_t(kBandHubRows)+std::size_t(rows-1);
    }
    [[nodiscard]] static BandHubEnds band_hub_ends(const BatchRows& rows,std::size_t id) {
        const auto half=[](unsigned w){return int(std::int16_t(std::uint16_t(w<<11U)))>>11;};
        const unsigned s=unsigned(rows.source[id]),t=unsigned(rows.target[id]),sm=unsigned(rows.source_word[id]),tm=unsigned(rows.target_word[id]);
        BandHubEnds e;
        e.rx=int(s&65535U);e.ry=int(s>>16U);e.qx=int(t&65535U);e.qy=int(t>>16U);
        e.sx=e.rx+half(sm);e.sy=e.ry+half(sm>>16U);e.tx=e.qx-half(tm);e.ty=e.qy-half(tm>>16U);
        e.sc=(sm>>5U)&255U;e.tc=(tm>>5U)&511U;
        return e;
    }
    // For rows the tiles did not sort out.
    [[nodiscard]] static bool band_hub_row(const BandHubEnds& e) {
        return e.sc<208U&&e.tc<288U&&e.sy>=0&&e.sy<550&&e.ty>=0&&e.sy/50==e.ty/50&&((e.sy/50)&1)==0&&
               ((e.sx>=0&&e.sx<76&&e.tx>89&&e.tx<120)||(e.tx>=0&&e.tx<76&&e.sx>89&&e.sx<120));
    }
    void initialize_band_hub(const Architecture& a) {
        const auto started=p43::cpu_clock();
        std::array<std::array<unsigned,8>,2> lane_source{},lane_target{};
        std::array<unsigned,2> found{};
        for(unsigned p=0;p<496;++p) {
            const auto* n=a.net_from(static_cast<std::uint16_t>(p));
            if(!n||n->delta_y!=0||std::abs(int(n->delta_x))!=10)continue;
            const unsigned direction=n->delta_x>0?0U:1U;
            if(found[direction]>=8||source_class_by_port_[p]<0||target_[p]<0)throw std::runtime_error("band hub lanes");
            lane_source[direction][found[direction]]=unsigned(source_class_by_port_[p]);
            lane_target[direction][found[direction]]=unsigned(target_[p]);
            ++found[direction];
        }
        if(found[0]!=8||found[1]!=8)throw std::runtime_error("band hub lanes");
        const auto source_keys=std::size_t(208)*4U*std::size_t(kBandHubRows),target_keys=std::size_t(288)*4U*std::size_t(kBandHubRows);
        // Bases and bytes on the same huge pages.
        const auto* at=strip_aligned(band_hub_.owner,(source_keys+target_keys)*(kBandHubRowBytes+sizeof(std::int16_t)));
        band_hub_.source=at;
        band_hub_.target=at+source_keys*kBandHubRowBytes;
        band_hub_.source_base=reinterpret_cast<std::int16_t*>(const_cast<std::uint8_t*>(at+(source_keys+target_keys)*kBandHubRowBytes));
        band_hub_.target_base=band_hub_.source_base+source_keys;
        std::vector<int> values(kBandHubRowBytes);
        const auto store=[&](const std::uint8_t* table,std::int16_t* bases,std::size_t key) {
            const int base=*std::min_element(values.begin(),values.end());
            if(base<-32768||base>32767)throw std::runtime_error("band hub base range");
            bases[key]=static_cast<std::int16_t>(base);
            auto* out=const_cast<std::uint8_t*>(table)+key*kBandHubRowBytes;
            for(std::size_t i=0;i<kBandHubRowBytes;++i)out[i]=static_cast<std::uint8_t>(std::min(values[i]-base,255));
        };
        const auto columns=std::size_t(kBandHubColumnMax-kBandHubColumnMin+1);
        for(unsigned direction=0;direction<2U;++direction) {
            const int side=direction?-1:1;
            for(unsigned up=0;up<2U;++up) {
                const int vertical=up?1:-1;
                for(int rows=1;rows<=kBandHubRows;++rows) {
                    if(rows>50) {
                        // Past the band core, ten times slower to build, and hardly any row would use them: this base fails its bound.
                        for(unsigned sc=0;sc<208U;++sc)band_hub_.source_base[band_hub_key(sc,direction,up,rows)]=32767;
                        for(unsigned tc=0;tc<288U;++tc)band_hub_.target_base[band_hub_key(tc,direction,up,rows)]=32767;
                        continue;
                    }
                    for(unsigned sc=0;sc<208U;++sc) {
                        for(std::size_t c=0;c<columns;++c)for(unsigned l=0;l<8U;++l) {
                            const int across=kBandHubColumnMin+int(c);
                            values[c*8U+l]=strip_core(sc,lane_target[direction][l],side*across,vertical*rows)-kBandHubSlope*across;
                        }
                        store(band_hub_.source,band_hub_.source_base,band_hub_key(sc,direction,up,rows));
                    }
                    for(unsigned tc=0;tc<288U;++tc) {
                        for(std::size_t c=0;c<columns;++c)for(unsigned l=0;l<8U;++l) {
                            const int across=kBandHubColumnMax-int(c);
                            values[c*8U+l]=strip_core(lane_source[direction][l],tc,side*across,-vertical*rows)-kBandHubSlope*across;
                        }
                        store(band_hub_.target,band_hub_.target_base,band_hub_key(tc,direction,up,rows));
                    }
                }
            }
            for(unsigned up=0;up<2U;++up)for(int rows=1;rows<=kBandHubRows;++rows) {
                const auto least=[&](const std::int16_t* bases,unsigned ports) {
                    int value=32767;
                    for(unsigned port=0;port<ports;++port)for(int r=0;r<kBandHubOpenRows&&rows+r<=kBandHubRows;++r)
                        value=std::min(value,int(bases[band_hub_key(port,direction,up,rows+r)]));
                    return static_cast<std::int16_t>(value);
                };
                band_hub_.least_source[direction][up][rows]=least(band_hub_.source_base,208U);
                band_hub_.least_target[direction][up][rows]=least(band_hub_.target_base,288U);
            }
            for(unsigned fold=0;fold<kBandHubFolds;++fold) {
                std::array<int,8> near_hops{},far_hops{};
                for(unsigned l=0;l<8U;++l) {
                    near_hops[l]=strip_core(lane_source[direction][l],lane_target[direction][l],side*10*int(fold),0);
                    far_hops[l]=strip_core(lane_source[direction][l],lane_target[direction][l],side*10*int(fold+1U),0)-kBandHubSlope*10;
                }
                const int base=std::min(*std::min_element(near_hops.begin(),near_hops.end()),*std::min_element(far_hops.begin(),far_hops.end()));
                std::uint64_t near_bytes=0,far_bytes=0;
                for(unsigned l=0;l<8U;++l) {
                    near_bytes|=std::uint64_t(std::min(near_hops[l]-base,255))<<(8U*l);
                    far_bytes|=std::uint64_t(std::min(far_hops[l]-base,255))<<(8U*l);
                }
                band_hub_.hop_near[direction][fold]=near_bytes;
                band_hub_.hop_far[direction][fold]=far_bytes;
                band_hub_.hop_base[direction][fold]=base;
            }
            for(int x=0;x<120;++x)for(int i=0;i<10;++i) {
                const int position=9-i;
                const int start=direction?90+position:75-position;
                const int landing=start+side*10*((14+position)/10+1);
                const auto twice=[&](int from,int to){return std::min(2*int(a.line_crossing_delay(from,0,to,0)),255);};
                band_hub_.extra_source[direction][x][i]=static_cast<std::uint8_t>((start-x)*side<0?twice(x,start):0);
                band_hub_.extra_target[direction][x][i]=static_cast<std::uint8_t>((x-landing)*side<0?twice(x,landing):0);
            }
        }
        const auto finished=p43::cpu_clock();
        std::cerr<<"[band-hub-startup] sum="<<R212_BAND_HUB_SUM<<" open_rows="<<kBandHubOpenRows<<" column_max="<<kBandHubColumnMax
                 <<" table_bytes="<<(source_keys+target_keys)*kBandHubRowBytes<<" build_cpu_seconds="<<double(finished-started)/CLOCKS_PER_SEC<<'\n';
    }
#if R212_BAND_HUB_COUNT
public:
    void report_band_hub()const {
        std::cerr<<"[band-hub-complete] ids="<<band_hub_.ids<<" gated="<<band_hub_.gated<<" passed="<<band_hub_.passed<<" planned="<<band_hub_.planned<<" lowered="<<band_hub_.lowered<<'\n';
    }
private:
#endif
    __attribute__((target("avx2")))
    int band_hub_eval(const BandHubPlan& p,int best)const {
        const auto spread_far=_mm256_setr_epi8(0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,3,3,3,3,3,3,3,3);
        const auto spread_near=_mm256_setr_epi8(4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,6,6,6,6,6,6,6,6,7,7,7,7,7,7,7,7);
        const auto spread_last=_mm_setr_epi8(8,8,8,8,8,8,8,8,9,9,9,9,9,9,9,9);
        const auto extra=_mm_adds_epu8(_mm_load_si128(reinterpret_cast<const __m128i*>(p.extra_source)),_mm_load_si128(reinterpret_cast<const __m128i*>(p.extra_target)));
        const auto extras=_mm256_broadcastsi128_si256(extra);
        const auto add_far=_mm256_adds_epu8(_mm256_set1_epi64x(static_cast<long long>(p.hop_far)),_mm256_shuffle_epi8(extras,spread_far));
        const auto add_near=_mm256_adds_epu8(_mm256_set1_epi64x(static_cast<long long>(p.hop_near)),_mm256_shuffle_epi8(extras,spread_near));
        const auto add_last=_mm_adds_epu8(_mm_set1_epi64x(static_cast<long long>(p.hop_near)),_mm_shuffle_epi8(extra,spread_last));
        for(int r=0;r<kBandHubOpenRows;++r) {
            const int bases=p.fixed+int(p.base_source[r])+int(p.base_target[r]);
            if(bases>=best)continue;
            const auto* f=p.source+std::size_t(r)*kBandHubRowBytes;
            const auto* g=p.target+std::size_t(r)*kBandHubRowBytes;
            const auto sum_far=_mm256_adds_epu8(_mm256_adds_epu8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f)),_mm256_loadu_si256(reinterpret_cast<const __m256i*>(g+48U))),add_far);
            const auto sum_near=_mm256_adds_epu8(_mm256_adds_epu8(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(f+32U)),_mm256_loadu_si256(reinterpret_cast<const __m256i*>(g))),add_near);
            const auto sum_last=_mm_adds_epu8(_mm_adds_epu8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(f+64U)),_mm_loadu_si128(reinterpret_cast<const __m128i*>(g+32U))),add_last);
            auto low=_mm_min_epu8(_mm_min_epu8(_mm256_castsi256_si128(sum_far),_mm256_extracti128_si256(sum_far,1)),
                                  _mm_min_epu8(_mm256_castsi256_si128(sum_near),_mm256_extracti128_si256(sum_near,1)));
            low=_mm_min_epu8(low,sum_last);
            low=_mm_min_epu8(low,_mm_srli_epi16(low,8));
            const int least=_mm_cvtsi128_si32(_mm_minpos_epu16(low))&0xffff;
            if(least<255)best=std::min(best,bases+least);
        }
        return best;
    }
    // Together after the tiles, like the scalar rows. Only rows whose smallest possible route beats their value read the tables.
    // Each pass fetches what the next one reads, so the rows of a chunk wait for memory at the same time.
    __attribute__((noinline,target("avx2")))
    void run_band_hub_rows(const Architecture& a,const BatchRows& rows,const std::uint32_t* ids,std::size_t count,std::uint32_t* delays)const {
        constexpr std::size_t kChunk=16;
        BandHubPlan plans[kChunk];
        const auto net_fee=[](int x1,int y1,int x2,int y2) {
            return y1==y2&&((y1/50)&1)==0&&std::min(x1,x2)<90&&std::max(x1,x2)>75?292:0;
        };
#if R212_BAND_HUB_COUNT
        band_hub_.ids+=count;
#endif
        for(std::size_t first=0;first<count;first+=kChunk) {
            std::size_t planned=0;
            const std::size_t last=std::min(count,first+kChunk);
            for(std::size_t i=first;i<last;++i) {
                const auto e=band_hub_ends(rows,ids[i]);
                const int to_top=(50-e.sy%50)+(50-e.ty%50),to_bottom=(e.sy%50+1)+(e.ty%50+1);
                const int h=e.sy/100;
                const unsigned up=h==0||(h<5&&to_top<to_bottom);
                if((up?to_top:to_bottom)>R212_BAND_HUB_SUM)continue;
                const unsigned direction=e.sx<76?0U:1U;
                const int near_source=direction?e.sx-90:75-e.sx,near_target=direction?75-e.tx:e.tx-90;
                const int fold_source=std::max(0,near_source-kBandHubColumnMax+9)/10,fold_target=std::max(0,near_target-kBandHubColumnMax+9)/10;
                const int column_source=near_source-10*fold_source,column_target=near_target-10*fold_target;
                const unsigned fold=unsigned(fold_source+fold_target);
                const int rows_source=up?50-e.sy%50:e.sy%50+1,rows_target=up?50-e.ty%50:e.ty%50+1;
                const auto source_key=band_hub_key(e.sc,direction,up,rows_source),target_key=band_hub_key(e.tc,direction,up,rows_target);
                const int y=up?h*100+50:h*100-1;
                const int fixed=int(a.line_crossing_delay(e.rx,e.ry,e.sx,e.sy)+a.line_crossing_delay(e.tx,e.ty,e.qx,e.qy)+
                                    a.line_crossing_delay(e.sx,e.sy,e.tx,y)+a.line_crossing_delay(e.tx,y,e.tx,e.ty))+
                                net_fee(e.rx,e.ry,e.sx,e.sy)+net_fee(e.qx,e.qy,e.tx,e.ty)+
                                kBandHubSlope*(column_source+column_target-5)+band_hub_.hop_base[direction][fold];
#if R212_BAND_HUB_COUNT
                ++band_hub_.gated;
#endif
                if(fixed+kBandHubMargin+int(band_hub_.least_source[direction][up][rows_source])+int(band_hub_.least_target[direction][up][rows_target])>=int(delays[ids[i]]))continue;
                auto& p=plans[planned++];
                p.id=ids[i];
                p.fixed=fixed;
                p.base_source=band_hub_.source_base+source_key;
                p.base_target=band_hub_.target_base+target_key;
                p.source=band_hub_.source+source_key*kBandHubRowBytes+std::size_t(column_source-9-kBandHubColumnMin)*8U;
                p.target=band_hub_.target+target_key*kBandHubRowBytes+std::size_t(kBandHubColumnMax-column_target)*8U;
                p.hop_near=band_hub_.hop_near[direction][fold];
                p.hop_far=band_hub_.hop_far[direction][fold];
                p.extra_source=band_hub_.extra_source[direction][e.sx];
                p.extra_target=band_hub_.extra_target[direction][e.tx];
                __builtin_prefetch(p.base_source,0,1);
                __builtin_prefetch(p.base_source+kBandHubOpenRows-1,0,1);
                __builtin_prefetch(p.base_target,0,1);
                __builtin_prefetch(p.base_target+kBandHubOpenRows-1,0,1);
            }
#if R212_BAND_HUB_COUNT
            band_hub_.passed+=planned;
#endif
            std::size_t useful=0;
            for(std::size_t i=0;i<planned;++i) {
                const auto& p=plans[i];
                const int value=int(delays[p.id])-kBandHubMargin;
                bool reads=false;
                for(int r=0;r<kBandHubOpenRows;++r) {
                    if(p.fixed+int(p.base_source[r])+int(p.base_target[r])>=value)continue;
                    reads=true;
                    const auto* f=p.source+std::size_t(r)*kBandHubRowBytes;
                    const auto* g=p.target+std::size_t(r)*kBandHubRowBytes;
                    __builtin_prefetch(f,0,1);
                    __builtin_prefetch(f+64U,0,1);
                    __builtin_prefetch(f+79U,0,1);
                    __builtin_prefetch(g,0,1);
                    __builtin_prefetch(g+64U,0,1);
                    __builtin_prefetch(g+79U,0,1);
                }
                if(reads) {
                    if(useful!=i)plans[useful]=p;
                    ++useful;
                }
            }
#if R212_BAND_HUB_COUNT
            band_hub_.planned+=useful;
#endif
            for(std::size_t i=0;i<useful;++i) {
                const auto id=plans[i].id;
                const int value=band_hub_eval(plans[i],int(delays[id]));
#if R212_BAND_HUB_COUNT
                band_hub_.lowered+=std::uint32_t(value)<delays[id];
#endif
                delays[id]=std::uint32_t(value);
            }
        }
    }
public:
