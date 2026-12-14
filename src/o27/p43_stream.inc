// Included inside run_traditional after the existing header/option checks.
// This branch is restricted to the certified full-domain P39 table mode.
#if defined(P43_COMPACT_STREAM) && defined(P38_FULL_DOMAIN) && defined(P42_NODE_NET_FACTS) && !defined(P15_TRACE) && !defined(P13_PHASE_PROFILE) && !defined(P14_INPUT_PROFILE)
#ifndef R212_INPUT_AHEAD
#define R212_INPUT_AHEAD 512
#endif
#ifndef R212_EMIT_DIGITS
#define R212_EMIT_DIGITS 1
#endif
#ifndef R212_EMIT_DIGITS_TOP
#define R212_EMIT_DIGITS_TOP 9999
#endif
if(p32_profile_free && p32_kernel && !periodic_core_oracle && !supervised_residual &&
   options.periodic_core_direct && options.sort_batch_size>0 && options.fusion_rule=="default" &&
   official_two_column && !options.timing_breakdown
#ifdef P43_DUAL_GEOMETRY
   && architecture.geometry_net_active()
#endif
   ){
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
    batch_compute_cpu_probe::Session batch_cpu_session;
#endif
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
    struct CompactQuery {pango::P32Kernel::PreparedAccess work;};
    // Row text and raw endpoints by field. Only scalar rows ever touch a CompactQuery.
    std::vector<const char*> row_data(options.sort_batch_size);
    std::vector<std::size_t> row_length(options.sort_batch_size);
#ifndef R212_FIELD_GAP
#define R212_FIELD_GAP 16U
#endif
    // The gap keeps row n of the four arrays out of one cache set and out of 4 KiB aliasing when a whole
    // array is a multiple of 4 KiB, as at batch 1024.
    const std::size_t field_stride=((options.sort_batch_size+7U)&~std::size_t(7))+R212_FIELD_GAP;
    std::vector<int> endpoint_fields(4U*field_stride+8U);
    // Aligned, so that no eight-row load splits a cache line.
    int* const field_source=reinterpret_cast<int*>((reinterpret_cast<std::uintptr_t>(endpoint_fields.data())+31U)&~std::uintptr_t(31));
    int* const field_source_word=field_source+field_stride;
    int* const field_target=field_source_word+field_stride,*const field_target_word=field_target+field_stride;
    const pango::P32Kernel::BatchRows batch_rows{field_source,field_source_word,field_target,field_target_word};
    const int* const source_words=p32_kernel->batch_source_words(),*const target_words=p32_kernel->batch_target_words();
    const auto source_facts=[&](std::size_t i){return pango::P32Kernel::batch_source_facts(architecture,batch_rows,i);};
    const auto target_facts=[&](std::size_t i){return pango::P32Kernel::batch_target_facts(architecture,batch_rows,i);};
    // Reuse descriptor slots: geometry preparation overwrites work in full.
    // The vector is constructed once rather than copying a temporary per row.
    std::vector<CompactQuery> batch(options.sort_batch_size);
#ifdef P49_SPLIT_CONSUME
    // Bounded batch-local values only; never retained across batches or keyed
    // by request identities. Keep descriptor/evaluation order unchanged.
    std::vector<std::uint32_t> consumed_delays(options.sort_batch_size+8U);
    std::vector<std::uint32_t> scalar_ids(2U*options.sort_batch_size+16U);
#if C100_FIELD_PIPELINE
    pango::P32Kernel::FieldPipelineCounts field_pipeline_counts;
#endif
#endif
    std::size_t batch_size=0;
#ifdef P44_ROW_LEASES
    std::size_t lease_text_bytes=0;
#else
    std::string text;text.reserve(options.sort_batch_size*48U);
#endif
#ifdef P43_FAST_ENDPOINT
    pango::p43::EndpointParser parser(architecture);
#endif
#if defined(C100_RAW_WRITER) && C100_RAW_WRITER && defined(P49_DECIMAL_LUT)
    // Rows go to a dedicated buffer; the header already queued in
    // output_buffer is written first so the byte order is unchanged.
#if defined(C100_DIRECT_OUTPUT) && C100_DIRECT_OUTPUT
    // Direct output (c100_direct_io.hpp): the row buffer is 4096-byte aligned
    // and its aligned prefix goes to the temporary file with unbuffered I/O;
    // the header moves into the buffer instead of the stream.
    pango::c100io::AlignedBuffer row_out(kIoBufferSize+pango::c100io::kDirectAlign+64U);
    pango::c100io::DirectWriter direct;
    bool direct_output=C100_DIRECT_OUTPUT_DEFAULT!=0;
    if(const char* flag=std::getenv("C100_DIRECT_OUTPUT"))direct_output=std::string(flag)=="1";
    direct_output=direct_output&&output_buffer.size()<=kIoBufferSize&&direct.open(output_file.path());
    std::size_t row_used=0;
    if(direct_output){
        std::memcpy(row_out.data(),output_buffer.data(),output_buffer.size());
        row_used=output_buffer.size();
        output_buffer.clear();
        std::cerr<<"[c100] direct output\n";
    }else{
        flush_output();
    }
#else
    flush_output();
    std::vector<char> row_out(kIoBufferSize+64U);
    std::size_t row_used=0;
#endif
    const auto flush_rows=[&](){
        if(!row_used)return;
#if defined(C100_DIRECT_OUTPUT) && C100_DIRECT_OUTPUT
        if(direct_output){
            // the aligned prefix now; the unaligned rest moves to the buffer front
            const std::size_t aligned=row_used/pango::c100io::kDirectAlign*pango::c100io::kDirectAlign;
            if(!aligned)return;
            direct.write_aligned(row_out.data(),aligned);
            std::memmove(row_out.data(),row_out.data()+aligned,row_used-aligned);
            row_used-=aligned;
            return;
        }
#endif
        output.write(row_out.data(),static_cast<std::streamsize>(row_used));
        if(!output)throw std::runtime_error("failed while writing output CSV");
        row_used=0;
    };
#if R212_EMIT_INLINE
    // A row whose first 64 bytes may not all be readable carries this bit in its length.
    constexpr std::size_t kRowTailShort=std::size_t(1)<<(sizeof(std::size_t)*8U-1U);
#endif
    const auto emit_row=[&](const char* row,std::size_t length,std::uint32_t delay){
#if R212_EMIT_INLINE
        const bool fixed_copy=length<=48U;
        length&=~kRowTailShort;
        if(row_used+length+64U>row_out.size()){
#else
        if(row_used+length+16U>row_out.size()){
#endif
            flush_rows();
            if(length+16U>row_out.size()){                   // oversized row: text straight to the stream
#if defined(C100_DIRECT_OUTPUT) && C100_DIRECT_OUTPUT
                if(direct_output){                              // (leaves direct mode: rest written cached)
                    direct.write_tail(row_out.data(),row_used);row_used=0;
                    direct.write_tail(row,length);
                }else
#endif
                {
                output.write(row,static_cast<std::streamsize>(length));
                if(!output)throw std::runtime_error("failed while writing output CSV");
                }
                length=0;
            }
        }
        char* q=row_out.data()+row_used;
#if R212_EMIT_INLINE
        // Every legal row is at most 39 bytes, so one fixed copy replaces the library call.
        if(fixed_copy){
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(q),_mm256_loadu_si256(reinterpret_cast<const __m256i*>(row)));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(q+32),_mm_loadu_si128(reinterpret_cast<const __m128i*>(row+32)));
        }else std::memcpy(q,row,length);
        q+=length;*q++=',';
#else
        std::memcpy(q,row,length);q+=length;*q++=',';
#endif
        if(delay<pango::p49::decimal_table.size()){
            const auto& entry=pango::p49::decimal_table[delay];
            std::memcpy(q,entry.text,sizeof(entry.text));q+=entry.length;
        }else{
            const auto result=std::to_chars(q,q+12,delay);
            if(result.ec!=std::errc())throw std::runtime_error("failed to format delay");
            q=result.ptr;
        }
        *q++='\n';
        row_used=static_cast<std::size_t>(q-row_out.data());
    };
#endif
#if R212_EMIT_INLINE
    // One batch with local cursors: a store through char* could alias row_used and the buffer's own
    // pointers, so emit_row reloads them for every row. A row that may not fit goes through emit_row.
#if R212_EMIT_DIGITS
    std::vector<std::uint32_t> digit_fields(2U*options.sort_batch_size+24U);
#endif
    const auto emit_batch=[&](const char* const* rows,const std::size_t* lengths,const std::uint32_t* delays,std::size_t count){
#if R212_EMIT_DIGITS
        // Digits by vector arithmetic. With the decimal table each row's write position waited on a load from 50 KB of
        // table, and every batch left about 18 KB of it in a first-level cache of 32 KB.
        std::uint32_t* const digit_text=digit_fields.data();
        std::uint32_t* const digit_width=digit_text+options.sort_batch_size+8U;
        auto small=_mm256_set1_epi32(-1);
        for(std::size_t i=0;i<count;i+=8U){
            const auto d=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(delays+i));
            small=_mm256_and_si256(small,_mm256_cmpeq_epi32(_mm256_min_epu32(d,_mm256_set1_epi32(R212_EMIT_DIGITS_TOP)),d));
            // d/100 and d%100 in the two halves of a lane, then tens and ones of each: bytes in printing order.
            const auto hundreds=_mm256_srli_epi16(_mm256_mulhi_epu16(d,_mm256_set1_epi16(5243)),3);
            const auto pairs=_mm256_or_si256(hundreds,_mm256_slli_epi32(_mm256_sub_epi16(d,_mm256_mullo_epi16(hundreds,_mm256_set1_epi16(100))),16));
            const auto tens=_mm256_mulhi_epu16(pairs,_mm256_set1_epi16(6554));
            const auto ones=_mm256_sub_epi16(pairs,_mm256_mullo_epi16(tens,_mm256_set1_epi16(10)));
            const auto text=_mm256_add_epi8(_mm256_or_si256(tens,_mm256_slli_epi16(ones,8)),_mm256_set1_epi8('0'));
            const auto leading=_mm256_add_epi32(_mm256_cmpgt_epi32(_mm256_set1_epi32(1000),d),
                _mm256_add_epi32(_mm256_cmpgt_epi32(_mm256_set1_epi32(100),d),_mm256_cmpgt_epi32(_mm256_set1_epi32(10),d)));
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(digit_text+i),_mm256_srlv_epi32(text,_mm256_slli_epi32(_mm256_sub_epi32(_mm256_setzero_si256(),leading),3)));
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(digit_width+i),_mm256_add_epi32(_mm256_set1_epi32(4),leading));
        }
        // 48 bytes of row and the 64 emit_row keeps free, for every row of the batch.
        if(_mm256_testc_si256(small,_mm256_set1_epi32(-1))&&count*112U<=row_out.size()){
            if(row_used+count*112U>row_out.size())flush_rows();
            char* const start=row_out.data();
            char* q=start+row_used;
            for(std::size_t i=0;i<count;++i){
                const std::size_t length=lengths[i];
                if(length>48U){
                    row_used=std::size_t(q-start);emit_row(rows[i],length,delays[i]);
                    // A long row may have used the room kept for the others.
                    if(row_used+(count-i)*112U>row_out.size())flush_rows();
                    q=start+row_used;
                    continue;
                }
                const char* const row=rows[i];
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(q),_mm256_loadu_si256(reinterpret_cast<const __m256i*>(row)));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(q+32),_mm_loadu_si128(reinterpret_cast<const __m128i*>(row+32)));
                q+=length;*q=',';
                std::memcpy(q+1,digit_text+i,4U);
                const std::size_t width=digit_width[i];
                q[width+1U]='\n';
                q+=width+2U;
            }
            row_used=std::size_t(q-start);
            return;
        }
#endif
        char* const begin=row_out.data();
        char* const limit=begin+row_out.size();
        const auto* const table=pango::p49::decimal_table.data();
        const std::uint32_t table_size=std::uint32_t(pango::p49::decimal_table.size());
        char* q=begin+row_used;
        for(std::size_t i=0;i<count;++i){
            const std::size_t length=lengths[i];
            const std::uint32_t delay=delays[i];
            if(length>48U||delay>=table_size||q+112U>limit){   // 48 bytes of row and the 64 emit_row keeps free
                row_used=std::size_t(q-begin);emit_row(rows[i],length,delay);q=begin+row_used;
                continue;
            }
            const char* const row=rows[i];
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(q),_mm256_loadu_si256(reinterpret_cast<const __m256i*>(row)));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(q+32),_mm_loadu_si128(reinterpret_cast<const __m128i*>(row+32)));
            q+=length;*q++=',';
            const auto& entry=table[delay];
            std::memcpy(q,entry.text,sizeof(entry.text));q+=entry.length;
            *q++='\n';
        }
        row_used=std::size_t(q-begin);
    };
#endif
    auto prepare_work=[&](CompactQuery& q,const pango::EndpointFacts& source,const pango::EndpointFacts& target){
#ifdef P43_DUAL_GEOMETRY
        const bool prepared=p32_kernel->prepare_geometry_endpoints(architecture,source,target,q.work);
#elif defined(P43_FUSED_ENDPOINTS)
        const bool prepared=p32_kernel->prepare_endpoints(architecture,source,target,q.work);
#else
        auto old=prepare_query(architecture,source,target);old.minplus_source_class=minplus.source_class_for_port(old.source_port);
        old.minplus_target_class=minplus.target_class_for_port(old.target_port);
        const bool prepared=p32_kernel->prepare(architecture,old,q.work);
#endif
        if(!prepared)throw std::runtime_error("P38 full-domain kernel coverage contract violated");
    };
    auto flush=[&](){
#if R212_HARD10_TINY12 && !R212_STRIP_HUB
#ifndef P43_PIPELINE
#error "Tiny12 row provenance requires the existing compact endpoint pipeline"
#endif
        // No EndpointFacts ABI change or per-request identity cache. Scalar
        // references map to this current batch; vector consumers carry slot index.
        if(batch_size)fast43_runtime->tiny_begin_batch(queries,&batch[0].source,sizeof(CompactQuery),batch_size);
#endif
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
        const std::uint64_t batch_cpu_queries_before=queries;
        batch_compute_cpu_probe::ComputeScope batch_cpu_scope(batch_cpu_session,batch_size);
#endif
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
#if C100_FIELD_PIPELINE
        bool field_consumed=false;
#endif
#ifdef P43_PIPELINE
        constexpr std::size_t geometry_ahead=32;
#if defined(C100_GEOMETRY_COMPUTE) && C100_GEOMETRY_COMPUTE
        if(p32_kernel->geometry_computed()){
            // endpoint Net words are computed by the kernel: no table to prefetch
#if defined(C100_BATCH_PREPARE_SUPPORTED) && C100_BATCH_PREPARE_SUPPORTED
            if(p32_kernel->batch_prepare_active()) {
#if C100_FIELD_PIPELINE
                if(p32_kernel->field_pipeline_active(options.periodic_core_prefetch_distance)) {
                    if(!p32_kernel->prepare_field_pipeline_batch(architecture,batch.data(),batch_rows,batch_size,consumed_delays.data(),field_pipeline_counts,scalar_ids.data()))
                        throw std::runtime_error("P38 full-domain kernel coverage contract violated");
                    field_consumed=true;
                } else
#endif
                if(!p32_kernel->prepare_geometry_batch(architecture,batch.data(),batch_rows,batch_size))
                    throw std::runtime_error("P38 full-domain kernel coverage contract violated");
            } else
#endif
            for(std::size_t i=0;i<batch_size;++i)prepare_work(batch[i],source_facts(i),target_facts(i));
        }else
#endif
        {
        for(std::size_t i=0;i<batch_size&&i<geometry_ahead;++i)
            architecture.prefetch_endpoint_geometry(source_facts(i),target_facts(i));
        for(std::size_t i=0;i<batch_size;++i){
            if(i+geometry_ahead<batch_size)architecture.prefetch_endpoint_geometry(source_facts(i+geometry_ahead),target_facts(i+geometry_ahead));
            prepare_work(batch[i],source_facts(i),target_facts(i));
        }
        }
#endif
#if C100_FIELD_PIPELINE
        if(!field_consumed) {
#endif
        const auto distance=options.periodic_core_prefetch_distance;
        std::size_t ahead=0;
        for(;ahead<batch_size&&ahead<distance;++ahead)p32_kernel->prefetch(batch[ahead].work);
        for(std::size_t i=0;i<batch_size;++i){
            const auto& item=batch[i];
            if(distance&&ahead<batch_size)p32_kernel->prefetch(batch[ahead++].work);
            const auto delay=p32_kernel->evaluate(item.work);
#ifdef P49_SPLIT_CONSUME
            consumed_delays[i]=delay;
        }
#if C100_FIELD_PIPELINE
        }
#endif
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
        batch_cpu_scope.finish();
#endif
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
        // Separate model consumption from string formatting/copying to reduce
        // overlapping live state. This changes prefetch-to-consume latency;
        // performance must be established with release builds and paired runs.
#if R212_EMIT_INLINE && defined(C100_RAW_WRITER) && C100_RAW_WRITER && defined(P49_DECIMAL_LUT)
        emit_batch(row_data.data(),row_length.data(),consumed_delays.data(),batch_size);queries+=batch_size;
#else
        for(std::size_t i=0;i<batch_size;++i){
            const auto delay=consumed_delays[i];
#endif
#endif
#if R212_EMIT_INLINE && defined(C100_RAW_WRITER) && C100_RAW_WRITER && defined(P49_DECIMAL_LUT)
#elif defined(C100_RAW_WRITER) && C100_RAW_WRITER && defined(P49_DECIMAL_LUT)
            emit_row(row_data[i],row_length[i],delay);++queries;
#else
            output_buffer.append(row_data[i],row_length[i]);output_buffer.push_back(',');
            append_uint32(output_buffer,delay);output_buffer.push_back('\n');
            if(output_buffer.size()>=kIoBufferSize)flush_output();++queries;
#endif
#if !(R212_EMIT_INLINE && defined(C100_RAW_WRITER) && C100_RAW_WRITER && defined(P49_DECIMAL_LUT))
        }
#endif
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
        batch_cpu_session.emitted(batch_size,queries-batch_cpu_queries_before);
#endif
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
        batch_size=0;
#ifdef P44_ROW_LEASES
        lease_text_bytes=0;
#else
        text.clear();
#endif
    };
#if defined(C100_READER_DIRECT) && C100_READER_DIRECT
    pango::p18::BlockLineReader reader(input,kIoBufferSize);std::string_view row;std::uint64_t number=1;
#if defined(C100_CORE)
    {
        // Optional windowed input (C100_INPUT_MMAP=1 / 0 overrides the build default);
        // C100_INPUT_DIRECT=1 / 0 (build default C100_INPUT_DIRECT_DEFAULT): the
        // windows are read with unbuffered I/O instead.
        // Mapped windows save the kernel's copy of every input byte, and with it the block's passes through the L2 cache.
        // The package launcher still sets C100_INPUT_MMAP=0, so a separate name asks for plain reads.
        bool windows=true;
        if(const char* flag=std::getenv("R212_INPUT_READ"))windows=std::string(flag)!="1";
        bool direct=C100_INPUT_DIRECT_DEFAULT!=0;
        if(const char* flag=std::getenv("C100_INPUT_DIRECT"))direct=std::string(flag)=="1";
        if(windows||direct){
            const auto start=input.tellg();
            if(start>=0&&reader.use_input_windows(options.input.string().c_str(),static_cast<std::uint64_t>(start),direct))
                std::cerr<<"[c100] input windows"<<(direct?" (direct)":"")<<" from byte "<<static_cast<std::uint64_t>(start)<<'\n';
        }
    }
#endif
#else
    pango::p18::BlockLineReader reader(input);std::string_view row;std::uint64_t number=1;
#endif
#if defined(__AVX2__) && defined(__BMI2__)
    const bool decode_rows=parser.decodes_rows();
    const std::size_t batch_limit=options.sort_batch_size;
#endif
    for(;;){
#if defined(__AVX2__) && defined(__BMI2__)
        if(decode_rows){
            // Common rows, one tight run per block or batch. Local pointers, because the stores could
            // otherwise alias the block position and the vectors' own pointers.
            const char* const stop=reader.fast_stop();
            const char* cursor=reader.fast_cursor();
            const char* const start=cursor;
            const char** const rows_out=row_data.data();
            std::size_t* const lengths_out=row_length.data();
            std::size_t n=batch_size;
            const std::size_t first_row=n;
            while(cursor<stop&&n<batch_limit){
                __builtin_prefetch(cursor+R212_INPUT_AHEAD,0,3);
                std::size_t text;
                const unsigned used=parser.decode_row(cursor,field_source+n,field_source_word+n,field_target+n,field_target_word+n,
                                                      source_words,target_words,text);
                if(!used)break;
                rows_out[n]=cursor;lengths_out[n]=text;
                cursor+=used;++n;
            }
            number+=n-first_row;
            lease_text_bytes+=std::size_t(cursor-start);
            batch_size=n;
            reader.fast_commit(cursor);
            if(n>=batch_limit){flush();continue;}
        }
#endif
        std::size_t comma;bool padded;
        if(!reader.next(row
#ifdef P44_ROW_LEASES
            ,flush
#endif
            ))break;
        ++number;if(row.empty()||row=="\r")continue;
        if(row.back()=='\r')row.remove_suffix(1);
#ifdef P46_DELIMITER_SSE
        comma=reader.sole_comma();
        if(comma==std::string_view::npos)
#else
        comma=row.find(',');
        if(comma==std::string_view::npos||row.find(',',comma+1)!=std::string_view::npos)
#endif
            throw std::runtime_error("expected exactly two columns at input line "+std::to_string(number));
        padded=reader.tail_readable(row,64U);
        pango::EndpointFacts source,target;
        try{
#ifdef P43_FAST_ENDPOINT
            // 16 readable bytes after the row cover a vector load from the
            // start of either column.
#if R212_EMIT_INLINE
            source=parser.parse(std::string_view(row.data(),comma),padded);
            target=parser.parse(std::string_view(row.data()+comma+1U,row.size()-comma-1U),padded);
#else
            const bool padded=reader.tail_readable(row,16U);
            source=parser.parse(row.substr(0,comma),padded);target=parser.parse(row.substr(comma+1),padded);
#endif
#else
            source=architecture.parse_endpoint_facts(row.substr(0,comma));target=architecture.parse_endpoint_facts(row.substr(comma+1));
#endif
        }catch(const std::exception& e){throw std::runtime_error("input line "+std::to_string(number)+": "+e.what());}
        field_source[batch_size]=source.x|(source.y<<16U);field_source_word[batch_size]=source_words[source.port];
        field_target[batch_size]=target.x|(target.y<<16U);field_target_word[batch_size]=target_words[target.port];
#ifdef P44_ROW_LEASES
        if(lease_text_bytes>std::numeric_limits<std::uint32_t>::max()-row.size())throw std::runtime_error("sorted query batch text exceeds 4GiB");
#if R212_EMIT_INLINE
        row_data[batch_size]=row.data();row_length[batch_size]=row.size()|(padded?std::size_t(0):kRowTailShort);
#else
        row_data[batch_size]=row.data();row_length[batch_size]=row.size();
#endif
        lease_text_bytes+=row.size();
#else
        if(text.size()>std::numeric_limits<std::uint32_t>::max()-row.size())throw std::runtime_error("sorted query batch text exceeds 4GiB");
        q.offset=static_cast<std::uint32_t>(text.size());q.length=static_cast<std::uint32_t>(row.size());
        text.append(row.data(),row.size());
#endif
        if(++batch_size>=options.sort_batch_size)flush();
    }
    if(input.bad()||(!input.eof()&&input.fail()))throw std::runtime_error("failed while reading input CSV");
#if defined(C100_RAW_WRITER) && C100_RAW_WRITER && defined(P49_DECIMAL_LUT)
#if R212_STRIP_HUB
    flush();p32_kernel->report_local_group();flush_rows();
#else
    flush();p32_kernel->report_local_group();fast43_runtime->complete(queries);flush_rows();
#endif
#if defined(C100_DIRECT_OUTPUT) && C100_DIRECT_OUTPUT
    if(direct_output){direct.write_tail(row_out.data(),row_used);row_used=0;direct.close();}
#endif
    flush_output();output_file.commit();
#else
#if R212_STRIP_HUB
    flush();p32_kernel->report_local_group();flush_output();output_file.commit();
#else
    flush();p32_kernel->report_local_group();fast43_runtime->complete(queries);flush_output();output_file.commit();
#endif
#endif
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
    batch_cpu_session.finish(queries,field_pipeline_counts.rows,field_pipeline_counts.batches,
        p32_kernel->field_pipeline_active(options.periodic_core_prefetch_distance));
#endif
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
    if(!options.quiet){
        const auto finished=std::chrono::steady_clock::now();
        const double load=std::chrono::duration<double>(model_ready-start).count();
        const double total=std::chrono::duration<double>(finished-start).count();
        const double cpu=double(pango::p43::cpu_clock()-query_cpu_started)/CLOCKS_PER_SEC;
        std::cerr<<"mode=traditional, p43_compact=1, point_pair_answer_cache=removed\n"
                 <<"queries="<<queries<<", sort_batch_size="<<options.sort_batch_size
                 <<", periodic_core_prefetch_distance="<<options.periodic_core_prefetch_distance<<'\n'
                 <<"traditional_load_seconds="<<load<<", total_seconds="<<total<<", query_cpu_seconds="<<cpu<<'\n';
#if defined(C100_BATCH_PREPARE_SUPPORTED) && C100_BATCH_PREPARE_SUPPORTED
        p32_kernel->report_batch_prepare();
#endif
#if C100_FIELD_PIPELINE
        p32_kernel->report_field_pipeline(field_pipeline_counts,options.periodic_core_prefetch_distance);
#endif
    }
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
    batch_cpu_session.report();
#endif
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
#if R212_ENV_PROBE
    pango::c100probe::report(options.output.string().c_str());
#endif
    return;
}
#endif
