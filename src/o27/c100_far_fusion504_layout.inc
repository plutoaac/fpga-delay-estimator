// Natural construction: complete q conversion, then immediate q/base destruction.
    void finish_far_fusion504_layout() {
        if(!far_fusion504_staging_)return;
        if(!shared_tc_active_ || farblk_.size() || farblk_.capacity() ||
           far_edge_q_.size()!=c100farfusion504::kTemporaryBytes ||
           shared_tc_stats_.edge_base_checks!=c100farfusion504::kRows ||
           edge_base_.size()!=c100farfusion504::kRows+8U)
            throw std::runtime_error("fusion504 staging/complete public profile");
        const auto arc_max=*std::max_element(shared_tc_min_arc_.begin(),shared_tc_min_arc_.end());
        far_fusion504_bound_=shared_tc_stats_.edge_base_max+std::uint64_t(arc_max)+255U;
        const bool selected=c100farfusion504::profile(shared_tc_stats_.edge_base_max,arc_max);
        far_fusion504_base_capacity_peak_=2U*edge_base_.capacity();
        if(selected) {
            far_fusion504_.resize(c100farfusion504::kStorageWords);
            c100_hint_huge_pages(far_fusion504_.data(),4U*far_fusion504_.size());
            std::fill(far_fusion504_.begin()+c100farfusion504::kPayloadWords,far_fusion504_.end(),std::uint32_t(0));
        } else {
            if(far_block_bytes_!=c100sharedtc::kFarBlockBytes || far_classes_!=105U)
                throw std::runtime_error("fusion504 legacy layout metadata");
            farblk_.resize(c100sharedtc::kFarBytes);
            c100_hint_huge_pages(farblk_.data(),farblk_.size());
            std::memset(farblk_.data()+farblk_.size()-64U,0,64);
            for(std::size_t b=0;b<c100farfusion504::kBlocks;++b)
                farblk_[b*far_block_bytes_+far_block_bytes_-1U]=0;
        }
        far_fusion504_migration_capacity_bytes_=arena_.capacity()+far_edge_q_.capacity()+
            2U*edge_base_.capacity()+4U*far_fusion504_.capacity()+farblk_.capacity();
        const auto converted=c100farfusion504::convert_public(c100farfusion504::kGroups,
            c100farfusion504::kColumns,c100farfusion504::kTargets,edge_base_.data(),shared_tc_min_arc_.data(),
            far_edge_q_.data(),selected,far_fusion504_.data(),farblk_.data(),edge_off_.data(),far_block_bytes_);
        far_fusion504_values_=converted.values;far_fusion504_min_=converted.minimum;far_fusion504_max_=converted.maximum;
        if(far_fusion504_values_!=c100farfusion504::kValues || far_fusion504_max_>far_fusion504_bound_)
            throw std::runtime_error("fusion504 complete public conversion coverage");
        decltype(far_edge_q_)().swap(far_edge_q_);
        far_fusion504_staging_=false;far_fusion504_mode_=selected;
        if(selected) {
            std::vector<std::uint16_t>().swap(edge_base_);
            far_block_bytes_=c100farfusion504::kStride;
            for(unsigned c=0;c<far_classes_;++c)rec_off_[c]=far_fusion504_classes_.record_offsets[c];
            for(unsigned x=0;x<c100farfusion504::kColumns;++x)edge_off_[x]=std::uint16_t(4U*x);
        }
        report_far_fusion504("migration_complete");
    }
    void report_far_fusion504(const char* phase)const {
        const auto arc_max=*std::max_element(shared_tc_min_arc_.begin(),shared_tc_min_arc_.end());
        if(far_edge_q_.size() || far_edge_q_.capacity() || far_fusion504_staging_ ||
           (far_fusion504_mode_ && (edge_base_.size() || edge_base_.capacity() || farblk_.size() || farblk_.capacity())))
            throw std::runtime_error("fusion504 retained temporary/base/mirror capacity");
        if(far_fusion504_mode_ && std::strcmp(phase,"constructor_complete")==0 &&
           (far_fusion504_blocks_!=c100farfusion504::kBlocks ||
            far_fusion504_stored_records_!=c100farfusion504::kValues ||
            far_fusion504_orphan_records_!=c100farfusion504::kBlocks*c100farfusion504::kOrphans))
            throw std::runtime_error("fusion504 full natural record scatter coverage");
        const std::size_t coefficient_capacity=
#if C100_HORIZONTAL_COEFF
            sizeof(horizontal_coefficients_[0])*horizontal_coefficients_.capacity();
#else
            0;
#endif
        std::cerr<<"[c100-far-fusion504] phase="<<phase<<" enabled=1 shared_active="<<unsigned(shared_tc_active_)
                 <<" selected="<<unsigned(far_fusion504_mode_)<<" profile_rows="<<shared_tc_stats_.edge_base_checks
                 <<" base_max="<<shared_tc_stats_.edge_base_max<<" arc_minimum_max="<<arc_max
                 <<" bound="<<far_fusion504_bound_<<" converted_values="<<far_fusion504_values_
                 <<" decoded_min="<<far_fusion504_min_<<" decoded_max="<<far_fusion504_max_
                 <<" temporary_q_size="<<far_edge_q_.size()<<" temporary_q_capacity="<<far_edge_q_.capacity()
                 <<" temporary_q_peak_capacity="<<far_fusion504_q_capacity_peak_
                 <<" base_capacity_bytes="<<2U*edge_base_.capacity()<<" base_peak_capacity_bytes="<<far_fusion504_base_capacity_peak_
                 <<" packed_size_bytes="<<4U*far_fusion504_.size()<<" packed_capacity_bytes="<<4U*far_fusion504_.capacity()
                 <<" far_size_bytes="<<farblk_.size()<<" far_capacity_bytes="<<farblk_.capacity()
                 <<" record_blocks="<<far_fusion504_blocks_<<" stored_record_slots="<<far_fusion504_stored_records_
                 <<" orphan_record_slots="<<far_fusion504_orphan_records_
                 <<" coefficient_capacity_bytes="<<coefficient_capacity
                 <<" runtime_stride="<<far_block_bytes_<<" public_profile_only=1 disk_format_unchanged=1"
                 <<" new_large_owners_excluded_from_original_small_scratch_claim=1"
                 <<" migration_large_owner_capacity_bytes="<<far_fusion504_migration_capacity_bytes_
                 <<" listed_large_owner_capacity_bytes="<<(arena_.capacity()+2U*edge_base_.capacity()+
                     4U*far_fusion504_.capacity()+farblk_.capacity()+coefficient_capacity)
                 <<" joint_peak_and_2GB_unverified=1\n";
    }
