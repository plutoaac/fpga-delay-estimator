// Natural construction: complete q conversion, then immediate q/base destruction.
    void finish_far_edge_coeff_record_layout() {
        if(!far_edge_coeff_record_staging_)return;
        if(!shared_tc_active_ || farblk_.size() || farblk_.capacity() ||
           far_edge_q_.size()!=c100farec556::kTemporaryBytes ||
           shared_tc_stats_.edge_base_checks!=c100farec556::kRows ||
           edge_base_.size()!=c100farec556::kRows+8U)
            throw std::runtime_error("edge_coeff_record staging/complete public profile");
        const auto arc_max=*std::max_element(shared_tc_min_arc_.begin(),shared_tc_min_arc_.end());
        far_edge_coeff_record_bound_=shared_tc_stats_.edge_base_max+std::uint64_t(arc_max)+255U;
        const bool selected=c100farec556::profile(shared_tc_stats_.edge_base_max,arc_max);
        far_edge_coeff_record_base_capacity_peak_=2U*edge_base_.capacity();
        if(selected) {
#if C100_UNIFIED_COST_OWNER
            far_edge_coeff_record_.bind(main_packed10_arena_.data()+c100unified::kFarOrigin/4U,c100farec556::kStorageWords);
#else
            far_edge_coeff_record_.resize(c100farec556::kStorageWords);
#endif
            c100_hint_huge_pages(far_edge_coeff_record_.data(),4U*far_edge_coeff_record_.size());
            std::fill(far_edge_coeff_record_.begin()+c100farec556::kPayloadWords,far_edge_coeff_record_.end(),std::uint32_t(0));
        } else {
            if(far_block_bytes_!=c100sharedtc::kFarBlockBytes || far_classes_!=C100_FAR_CLASSES)
                throw std::runtime_error("edge_coeff_record legacy layout metadata");
#if C100_UNIFIED_COST_OWNER
            farblk_.bind(kernel_arena_data()+c100unified::kFarOrigin,c100sharedtc::kFarBytes);
#else
            farblk_.resize(c100sharedtc::kFarBytes);
#endif
            c100_hint_huge_pages(farblk_.data(),farblk_.size());
            std::memset(farblk_.data()+farblk_.size()-64U,0,64);
            for(std::size_t b=0;b<c100farec556::kBlocks;++b)
                farblk_[b*far_block_bytes_+far_block_bytes_-1U]=0;
        }
        far_edge_coeff_record_migration_capacity_bytes_=arena_.capacity()+far_edge_q_.capacity()+
            2U*edge_base_.capacity()+4U*far_edge_coeff_record_.capacity()+farblk_.capacity();
#if C100_UNIFIED_COST_OWNER
        const auto converted=selected?c100farec556::convert_public_packed(edge_base_.data(),shared_tc_min_arc_.data(),
            far_edge_q_.data(),far_edge_coeff_record_.data()):c100farec556::convert_public(c100farec556::kGroups,
            c100farec556::kColumns,c100farec556::kTargets,edge_base_,
#else
        const auto converted=c100farec556::convert_public(c100farec556::kGroups,
            c100farec556::kColumns,c100farec556::kTargets,edge_base_.data(),
#endif
            shared_tc_min_arc_.data(),
            far_edge_q_.data(),selected,far_edge_coeff_record_.data(),farblk_.data(),edge_off_.data(),far_block_bytes_);
        far_edge_coeff_record_values_=converted.values;far_edge_coeff_record_min_=converted.minimum;far_edge_coeff_record_max_=converted.maximum;
        if(far_edge_coeff_record_values_!=c100farec556::kValues || far_edge_coeff_record_max_>far_edge_coeff_record_bound_)
            throw std::runtime_error("edge_coeff_record complete public conversion coverage");
#if C100_UNIFIED_COST_OWNER
        far_edge_q_.reset(); // retire q view; owner storage remains allocated
#else
        decltype(far_edge_q_)().swap(far_edge_q_);
#endif
        far_edge_coeff_record_staging_=false;far_edge_coeff_record_mode_=selected;
        if(selected) {
#if C100_UNIFIED_COST_OWNER
            edge_base_.reset(); // full C16 may now overwrite q and base bytes
#else
            std::vector<std::uint16_t>().swap(edge_base_);
#endif
            far_block_bytes_=c100farec556::kStride;
            for(unsigned c=0;c<far_classes_;++c)rec_off_[c]=far_edge_coeff_record_classes_.record_offsets[c];
            for(unsigned x=0;x<c100farec556::kColumns;++x)edge_off_[x]=std::uint16_t(4U*x);
        }
        report_far_edge_coeff_record("migration_complete");
    }
    void report_far_edge_coeff_record(const char* phase)const {
        const auto arc_max=*std::max_element(shared_tc_min_arc_.begin(),shared_tc_min_arc_.end());
        if(far_edge_q_.size() || far_edge_q_.capacity() || far_edge_coeff_record_staging_ ||
           (far_edge_coeff_record_mode_ && (edge_base_.size() || edge_base_.capacity() || farblk_.size() || farblk_.capacity())))
            throw std::runtime_error("edge_coeff_record retained temporary/base/mirror capacity");
        if(far_edge_coeff_record_mode_ && std::strcmp(phase,"constructor_complete")==0 &&
           (far_edge_coeff_record_blocks_!=c100farec556::kBlocks ||
            far_edge_coeff_record_stored_records_!=c100farec556::kValues ||
            far_edge_coeff_record_extension_records_!=c100farec556::kBlocks*c100farec556::kExtensionKeys))
            throw std::runtime_error("edge_coeff_record full natural record scatter coverage");
        const std::size_t coefficient_capacity=
#if C100_HORIZONTAL_COEFF
            sizeof(horizontal_coefficients_[0])*horizontal_coefficients_.capacity();
#else
            0;
#endif
#if C100_UNIFIED_COST_OWNER
        std::cerr<<"[c100-unified-owner] phase="<<phase<<" owner_bytes="<<4U*main_packed10_arena_.size()
            <<" owner_capacity_bytes="<<4U*main_packed10_arena_.capacity()<<" main_bytes=373950720 inner_bytes=130470912"
            <<" far_payload_bytes=799358976 logical_C16_bytes=242012160 padding_bytes=144"
            <<" C16_physical_bytes="<<((C100_COMPACT77_C16 && far_edge_coeff_record_mode_)?184504320U:242012160U)
            <<" C16_edge_mirror_bytes="<<((C100_COMPACT77_C16 && far_edge_coeff_record_mode_)?0U:57507840U)
            <<" compact77_C16="<<(C100_COMPACT77_C16 && far_edge_coeff_record_mode_)
            <<" alias_q_bytes=171085888 alias_base_bytes=1188112"
            <<" q_view_retired="<<far_edge_q_.empty()<<" base_view_retired="<<edge_base_.empty()
            <<" selected="<<far_edge_coeff_record_mode_<<" converted_values="<<far_edge_coeff_record_values_
            <<" record_blocks="<<far_edge_coeff_record_blocks_<<" stored_records="<<far_edge_coeff_record_stored_records_
            <<" extension_records="<<far_edge_coeff_record_extension_records_<<" actual_peak_unverified=1\n";
#else
        std::cerr<<"[c100-far-edge-coeff-record] phase="<<phase<<" enabled=1 shared_active="<<unsigned(shared_tc_active_)
                 <<" selected="<<unsigned(far_edge_coeff_record_mode_)<<" profile_rows="<<shared_tc_stats_.edge_base_checks
                 <<" base_max="<<shared_tc_stats_.edge_base_max<<" arc_minimum_max="<<arc_max
                 <<" bound="<<far_edge_coeff_record_bound_<<" converted_values="<<far_edge_coeff_record_values_
                 <<" decoded_min="<<far_edge_coeff_record_min_<<" decoded_max="<<far_edge_coeff_record_max_
                 <<" temporary_q_size="<<far_edge_q_.size()<<" temporary_q_capacity="<<far_edge_q_.capacity()
                 <<" temporary_q_peak_capacity="<<far_edge_coeff_record_q_capacity_peak_
                 <<" base_capacity_bytes="<<2U*edge_base_.capacity()<<" base_peak_capacity_bytes="<<far_edge_coeff_record_base_capacity_peak_
                 <<" packed_size_bytes="<<4U*far_edge_coeff_record_.size()<<" packed_capacity_bytes="<<4U*far_edge_coeff_record_.capacity()
                 <<" far_size_bytes="<<farblk_.size()<<" far_capacity_bytes="<<farblk_.capacity()
                 <<" record_blocks="<<far_edge_coeff_record_blocks_<<" stored_record_slots="<<far_edge_coeff_record_stored_records_
                 <<" extension_record_slots="<<far_edge_coeff_record_extension_records_
                 <<" coefficient_capacity_bytes="<<coefficient_capacity
                 <<" runtime_stride="<<far_block_bytes_<<" public_profile_only=1 disk_format_unchanged=1"
                 <<" new_large_owners_excluded_from_original_small_scratch_claim=1"
                 <<" migration_large_owner_capacity_bytes="<<far_edge_coeff_record_migration_capacity_bytes_
                 <<" listed_large_owner_capacity_bytes="<<(arena_.capacity()+2U*edge_base_.capacity()+
                     4U*far_edge_coeff_record_.capacity()+farblk_.capacity()+coefficient_capacity)
                 <<" joint_peak_and_2GB_unverified=1\n";
#endif
    }
