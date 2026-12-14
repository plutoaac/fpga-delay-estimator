// Mature TargetLocal(kind1), otherwise TargetLine(kind2). No First/Support.
// Negative decisions retain the original P descriptor and vector pipeline.
public:
    static_assert(sizeof(R212_LOCAL_GROUP_SOURCE_SHA)==65,"explicit TargetLocalLine source freeze SHA required");
    static_assert(C100_NEAR_WINNER_STATE && C100_NEAR_WINNER_LINE_EXCESS,"fixed mature target profile required");
    struct TargetLocalLinePlan {
        std::uint8_t kind,proposal; // Batch slots are written only under repair_mask.
        bool needed()const{return kind!=0;}
    };
    static_assert(sizeof(TargetLocalLinePlan)==2,"independent kind/proposal bytes");
private:
    struct TargetKindCounts {
        std::uint64_t calls=0,raised=0,nonraising=0,unsupported=0,no_legal=0;
        std::uint64_t prefix_calls=0,raise_ps=0;
        std::uint64_t grouped=0,groups=0,reverse_calls=0,row_tokens=0,line_calls=0,proposal_visits=0,complete_scans=0;
        std::uint64_t verified=0,old_prefix_calls=0,old_reverse_calls=0,old_line_calls=0;
    };
    struct TargetLocalLineCounts {
        std::uint64_t batch_plans=0,batch_redirected=0,scalar_plans=0,saved_plan_stage_bypasses=0;
        std::uint64_t baseline_numeric=0,baseline_resolved_reads=0,local_proposal255_calls=0,trace_logged=0;
        std::uint64_t batch_local_plans=0,local_certified=0,certified_trace_logged=0;
        TargetKindCounts local,line;
    };
    mutable TargetLocalLineCounts target_local_line_counts_;
    // Consumed-DEV provenance only; unset for ordinary PGO/performance. One
    // record per actual kind1/2 call, at most one call per original query.
    const bool target_local_line_trace_=std::getenv("R212_LOCAL_GROUP_TRACE")!=nullptr;
    static constexpr std::uint64_t kTargetLocalLineTraceLimit=315008U;
    const bool local_group_verify_=std::getenv("R212_LOCAL_GROUP_VERIFY")!=nullptr;
    TargetLocalLinePlan target_local_line_plan(const Architecture&a,unsigned sc,unsigned tc,
                                               int sx,int sy,int tx,int ty,bool from_batch)const {
        // One shared public local rectangle and original radius2/model gate
        // exclusion. No proposal lookup outside the existing21x25 support.
        const int dx=tx-sx,dy=ty-sy;
        if(unsigned(std::abs(dx))>std::min(near_winner_state_.local_span_x(),C100LocalProposalOrder::kX) ||
           unsigned(std::abs(dy))>std::min(near_winner_state_.local_span_y(),C100LocalProposalOrder::kY) ||
           (std::abs(dx)<=C100NearWinnerState::kRadius && std::abs(dy)<=C100NearWinnerState::kRadius) ||
           !geo_fast_ || !near_winner_state_.active() || sc>=208U || tc>=288U ||
           unsigned(sx)>=120U || unsigned(tx)>=120U || unsigned(sy)>=550U || unsigned(ty)>=550U ||
           fast43::Runtime::gate(sx,sy,tx,ty))return {0,C100NearWinnerState::kUninitialized};
        if(from_batch)++target_local_line_counts_.batch_plans;
        else ++target_local_line_counts_.scalar_plans;
        // Exact mature priority: ANY low16 target anomaly selects TargetLocal.
        // The nominal proposal only orders alternatives. Even255 needs the
        // complete unproposed recompose scan; it does not encode eligibility.
        if(near_winner_state_.local_recompose_mask(dx,dy,tx,ty))
            return {1,std::uint8_t(local_proposal_order_.proposal(sc,dx,dy,tc))};
        const auto line=near_winner_state_.local_line_excursion(sc,tc,dx,dy,tx,ty,in_[tc],
            [&](){return local_proposal_order_.proposal(sc,dx,dy,tc);},
            [&](int x,int y,int xx,int yy){return a.line_crossing_delay(x,y,xx,yy);});
        if(line.mask)return {2,std::uint8_t(line.proposal)};
        return {0,C100NearWinnerState::kUninitialized};
    }
    std::uint32_t apply_target_local_line(const Architecture&a,unsigned sc,unsigned tc,
                                          int sx,int sy,int tx,int ty,unsigned F,
                                          std::uint32_t baseline,const TargetLocalLinePlan& plan)const {
        auto& all=target_local_line_counts_;
        auto& c=plan.kind==1?all.local:all.line;++c.calls;
        all.local_proposal255_calls+=plan.kind==1 && plan.proposal==C100NearWinnerState::kUninitialized;
        const auto prefix=[&](unsigned first,unsigned last,int dx,int dy){return row_value(row_offset(first,dx,dy),last);};
        const auto reverse=[&](int x,int y,int dx,int dy){return geo_reverse(x,y,dx,dy);};
        const auto fee=[&](int x,int y,int xx,int yy){return a.line_crossing_delay(x,y,xx,yy);};
        C100NearWinnerState::RecomposeObserver observed;
        std::uint32_t value=baseline;
        const auto prepare_row=[&](unsigned first,int dx,int dy){return row_offset(first,dx,dy);};
        const auto read_row=[&](std::uint32_t row,unsigned terminal){return row_value(row,terminal);};
        if(local_group_verify_){
            C100NearWinnerState::LocalGroupWork work;
            // Different output sentinel checks false leaves output untouched.
            value=kInfiniteDelay;
            const bool raised=near_winner_state_.recompose_local_group(sc,tc,sx,sy,tx,ty,F,baseline,in_[tc],
                reverse,prepare_row,read_row,fee,value,&observed,plan.proposal,&work);
            c.grouped+=work.grouped;c.groups+=work.groups;c.reverse_calls+=work.reverse_calls;
            c.row_tokens+=work.row_token_calls;c.line_calls+=work.line_calls;
            c.proposal_visits+=work.proposal_visits;c.complete_scans+=work.complete_scan;
            if(!raised && value!=kInfiniteDelay)throw std::runtime_error("local group false wrote output");
            const auto actual=raised?value:baseline;
            std::uint32_t reference=kInfiniteDelay;C100NearWinnerState::RecomposeObserver old;
            unsigned reverse_calls=0,line_calls=0;
            const auto old_reverse=[&](int x,int y,int dx,int dy){++reverse_calls;return reverse(x,y,dx,dy);};
            const auto old_line=[&](int x,int y,int xx,int yy){++line_calls;return fee(x,y,xx,yy);};
            // Current same-P reference, including invalid-prefix-before-direct.
            const bool old_raised=near_winner_state_.recompose_line(sc,tc,sx,sy,tx,ty,F,baseline,in_[tc],
                old_reverse,prefix,old_line,reference,&old,plan.proposal);
            if(!old_raised && reference!=kInfiniteDelay)throw std::runtime_error("current recompose false wrote output");
            if(!old_raised)reference=baseline;
            if(old_raised!=raised || reference!=actual || old.status!=observed.status ||
               old.proposal_hit!=observed.proposal_hit || old.proposal_legal!=observed.proposal_legal ||
               old.proposal_early_return!=observed.proposal_early_return)
                throw std::runtime_error("local group same-P current recompose mismatch");
            ++c.verified;c.old_prefix_calls+=old.prefix_calls;c.old_reverse_calls+=reverse_calls;c.old_line_calls+=line_calls;
            value=actual;
        }else{
            // Parent observer/counters remain; new work diagnostics are absent.
            near_winner_state_.recompose_local_group(sc,tc,sx,sy,tx,ty,F,baseline,in_[tc],
                reverse,prepare_row,read_row,fee,value,&observed,plan.proposal,nullptr);
        }
        if(value<baseline)throw std::runtime_error("TargetLocalLine raising-only integration");
        c.raised+=observed.status==C100NearWinnerState::Raised;
        c.nonraising+=observed.status==C100NearWinnerState::NonRaising;
        c.unsupported+=observed.status==C100NearWinnerState::UnsupportedPrefix;
        c.no_legal+=observed.status==C100NearWinnerState::NoLegalAlternative;
        c.prefix_calls+=observed.prefix_calls;c.raise_ps+=value-baseline;
        return value;
    }
    void trace_target_local_line(const Architecture&a,const EndpointFacts&s,const EndpointFacts&t,
                                 const TargetLocalLinePlan&plan,std::uint32_t baseline,std::uint32_t value)const {
        if(!target_local_line_trace_)return;
        if(target_local_line_counts_.trace_logged+target_local_line_counts_.certified_trace_logged>=kTargetLocalLineTraceLimit)
            throw std::runtime_error("TargetLocalLine DEV trace quota exceeded");
        ++target_local_line_counts_.trace_logged;
        std::cerr<<"[r212-local-group-dev] event=recompose From="<<a.describe_node(s.node)<<" To="<<a.describe_node(t.node)
            <<" kind="<<unsigned(plan.kind)<<" last_stage_reached=1 proposal="<<unsigned(plan.proposal)
            <<" B="<<baseline<<" output="<<value<<'\n';
    }
    void trace_target_local_noop(const Architecture&a,const EndpointFacts&s,const EndpointFacts&t,
                                  unsigned proposal,int sx,int sy,int tx,int ty,
                                  const C100NearWinnerState::C0Geometry& geometry)const {
        if(!target_local_line_trace_)return;
        if(target_local_line_counts_.trace_logged+target_local_line_counts_.certified_trace_logged>=kTargetLocalLineTraceLimit)
            throw std::runtime_error("TargetLocalNoop DEV trace quota exceeded");
        ++target_local_line_counts_.certified_trace_logged;
        // Input and geometry only. No P, prefix or actual reverse evaluation.
        std::cerr<<"[r212-local-group-dev] event=certified From="<<a.describe_node(s.node)<<" To="<<a.describe_node(t.node)
            <<" kind=1 original_vector=1 same_side=1 proposal="<<proposal
            <<" sx="<<sx<<" sy="<<sy<<" tx="<<tx<<" ty="<<ty
            <<" qx="<<geometry.qx<<" qy="<<geometry.qy<<" group="<<geometry.group
            <<" nominal_reverse=1 line_surplus=0\n";
    }
    void verify_target_local_noop_public()const {
        const bool enabled=std::getenv("R212_TARGET_LOCAL_NOOP_VERIFY_PUBLIC")!=nullptr;
        std::uint64_t slots=0,radius2=0,valid=0,missing=0,zero_prefix=0;
        const auto started=std::clock();
        if(enabled){
            if(!near_winner_state_.active() || local_proposal_order_.table_bytes()!=C100LocalProposalOrder::kEntries)
                throw std::runtime_error("C0 public QA requires completed inherited arena/proposal");
            const auto prefix=[&](unsigned sc,unsigned tc,int dx,int dy){return row_value(row_offset(sc,dx,dy),tc);};
            for(unsigned sc=0;sc<C100LocalProposalOrder::kSources;++sc)
                for(int dy=-int(C100LocalProposalOrder::kY);dy<=int(C100LocalProposalOrder::kY);++dy)
                    for(int dx=-int(C100LocalProposalOrder::kX);dx<=int(C100LocalProposalOrder::kX);++dx)
                        for(unsigned tc=0;tc<C100LocalProposalOrder::kTargets;++tc){
                            ++slots;
                            if(std::abs(dx)<=2 && std::abs(dy)<=2){++radius2;continue;}
                            const unsigned proposal=local_proposal_order_.proposal(sc,dx,dy,tc);
                            if(proposal==C100NearWinnerState::kUninitialized){++missing;continue;}
                            zero_prefix+=near_winner_state_.verify_local_proposal_inequality(sc,tc,dx,dy,in_[tc],proposal,prefix);
                            ++valid;
                        }
            if(slots!=C100LocalProposalOrder::kEntries || radius2!=1497600U || valid+missing+radius2!=slots)
                throw std::runtime_error("C0 public proposal QA coverage");
        }
        std::cerr<<"[r212-target-local-noop-public] enabled="<<enabled<<" complete="<<enabled
            <<" slots="<<slots<<" radius2_excluded="<<radius2<<" valid="<<valid<<" missing="<<missing
            <<" zero_prefix="<<zero_prefix<<" arena_reads="<<(2U*valid)<<" violations=0 new_solver=0 new_table_bytes=0"
            <<" cpu_seconds="<<double(std::clock()-started)/CLOCKS_PER_SEC<<'\n';
    }
public:
    void report_local_group()const {
        const auto&c=target_local_line_counts_;
        std::cerr<<"[r212-fast43-local-group] batch_plans="<<c.batch_plans<<" batch_redirected="<<c.batch_redirected
            <<" scalar_plans="<<c.scalar_plans<<" saved_plan_stage_bypasses="<<c.saved_plan_stage_bypasses
            <<" target_local_selected="<<(c.local.calls+c.local_certified)<<" target_line_selected="<<c.line.calls
            <<" target_local_certified="<<c.local_certified
            <<" batch_local_plans="<<c.batch_local_plans<<" group_verify_enabled="<<local_group_verify_<<" group_work_measured="<<local_group_verify_;
        const auto kind=[](const char* name,const TargetKindCounts&k){
            std::cerr<<' '<<name<<"_calls="<<k.calls<<' '<<name<<"_raised="<<k.raised
                <<' '<<name<<"_nonraising="<<k.nonraising<<' '<<name<<"_unsupported="<<k.unsupported
                <<' '<<name<<"_no_legal="<<k.no_legal<<' '<<name<<"_prefix_calls="<<k.prefix_calls
                <<' '<<name<<"_raise_ps="<<k.raise_ps
                <<' '<<name<<"_grouped="<<k.grouped<<' '<<name<<"_groups="<<k.groups
                <<' '<<name<<"_reverse_calls="<<k.reverse_calls<<' '<<name<<"_row_tokens="<<k.row_tokens
                <<' '<<name<<"_line_calls="<<k.line_calls<<' '<<name<<"_proposal_visits="<<k.proposal_visits
                <<' '<<name<<"_complete_scans="<<k.complete_scans<<' '<<name<<"_verified="<<k.verified
                <<' '<<name<<"_old_prefix_calls="<<k.old_prefix_calls<<' '<<name<<"_old_reverse_calls="<<k.old_reverse_calls
                <<' '<<name<<"_old_line_calls="<<k.old_line_calls;
        };
        kind("target_local",c.local);kind("target_line",c.line);
        std::cerr<<" baseline_numeric="<<c.baseline_numeric<<" baseline_resolved_reads="<<c.baseline_resolved_reads
            <<" local_proposal255_calls="<<c.local_proposal255_calls<<" plan_bytes="<<sizeof(TargetLocalLinePlan)
            <<" trace_enabled="<<target_local_line_trace_<<" trace_logged="<<(c.trace_logged+c.certified_trace_logged)
            <<" recompose_trace_logged="<<c.trace_logged<<" certified_trace_logged="<<c.certified_trace_logged
            <<" trace_limit="<<kTargetLocalLineTraceLimit
            <<" target_support_calls=0 source_first_calls=0 scalar_replay=0 structural_gate_unchanged=1\n";
    }
