// Proposal first; then complete public groups. Only geometry/address state is
// shared. Every member retains its own terminal read and Arc.
    struct LocalGroupWork {
        unsigned grouped=0,groups=0,reverse_calls=0,row_token_calls=0,line_calls=0;
        unsigned proposal_visits=0,complete_scan=0;
    };
    template<class Incoming,class Reverse,class PrepareRow,class ReadRow,class Line>
    bool recompose_local_group(unsigned sc,unsigned tc,int sx,int sy,int tx,int ty,
                   std::uint32_t additive,std::uint32_t baseline,const Incoming& incoming,
                   Reverse reverse,PrepareRow prepare_row,ReadRow read_row,Line line,
                   std::uint32_t& output,RecomposeObserver* observer=nullptr,
                   unsigned proposal=kUninitialized,LocalGroupWork* work=nullptr)const {
        if(work)*work=LocalGroupWork{};
        const auto prefix=[&](unsigned first,unsigned terminal,int dx,int dy) {
            return read_row(prepare_row(first,dx,dy),terminal);
        };
        // Inapplicable calls use the current method before any reordered work.
        // Its invalid-prefix and proposal/error ordering remain the reference.
        if(!active_ || sc>=kSources || tc>=kTargets || incoming.count>40U ||
           unsigned(sx)>=120U || unsigned(tx)>=120U || unsigned(sy)>=550U || unsigned(ty)>=550U ||
           !local_target_order_.ready() || !local_group_order_.usable(tx-sx,ty-sy,additive))
            return recompose_line(sc,tc,sx,sy,tx,ty,additive,baseline,incoming,reverse,prefix,line,output,observer,proposal);
        if(observer)*observer=RecomposeObserver{};
        if(work)work->grouped=1;
        // Same-cell/radius2 is outside usable() and keeps the original direct
        // branch. Prefix Q=S direct-min remains below, once per terminal.
        std::uint64_t best=kInvalid;
        const bool proposed=proposal<incoming.count && incoming.delay[proposal]!=65535U;
        if(observer)observer->proposal_hit=proposed;
        struct GroupState {
            std::uint32_t word,row,line_value;
            bool zero_prefix,line_ready;
        };
        // Deliberately no16-group cache or unconditional aggregate clearing.
        GroupState proposal_state;
        unsigned proposal_group=kGroups;
        int proposal_state_kind=0;
        const auto prepare=[&](unsigned g,GroupState& state,bool is_proposal)->int {
            if(work){++work->groups;++work->reverse_calls;}
            const auto& delta=groups_[g];
            state.word=reverse(tx,ty,delta.dx,delta.dy);
            if(state.word==kInvalid)return 0;
            if(observer && is_proposal)observer->proposal_legal=1;
            const int px=int(state.word&127U),py=int((state.word>>7U)&1023U),dx=px-sx,dy=py-sy;
            if(dx<-kBandX || dx>kBandX || dy<-kBandY || dy>kBandY){
                if(observer){++observer->legal_examined;observer->status=UnsupportedPrefix;}
                return -1;
            }
            state.row=prepare_row(sc,dx,dy);
            if(work)++work->row_token_calls;
            state.zero_prefix=!dx&&!dy;state.line_ready=false;
            return 1;
        };
        const auto visit=[&](unsigned j,GroupState& state)->bool {
            const auto& net=hub_net_[incoming.hub[j]];
            if(observer){++observer->legal_examined;++observer->prefix_calls;}
            std::uint32_t p=read_row(state.row,net.terminal);
            if(p==kInvalid){if(observer)observer->status=UnsupportedPrefix;return false;}
            if(state.zero_prefix){
                const unsigned d=direct(sc,net.terminal);
                if(d!=65535U)p=std::min(p,std::uint32_t(d));
            }
            if(!state.line_ready){
                state.line_value=line(sx,sy,int(state.word&127U),int((state.word>>7U)&1023U));
                state.line_ready=true;if(work)++work->line_calls;
            }
            const std::uint64_t candidate=std::uint64_t(p)+state.line_value+(state.word>>17U)+incoming.delay[j];
            if(candidate>=kInvalid || std::uint64_t(additive)+candidate>=kInvalid)
                throw std::runtime_error("R139 recomposition overflow");
            if(std::uint64_t(additive)+candidate<=baseline){
                if(observer){observer->status=NonRaising;observer->proposal_early_return=proposed&&j==proposal;}
                return false;
            }
            best=std::min(best,candidate);
            return true;
        };
        if(proposed){
            proposal_group=hub_net_[incoming.hub[proposal]].group;
            if(work)++work->proposal_visits;
            proposal_state_kind=prepare(proposal_group,proposal_state,true);
            if(proposal_state_kind<0)return false;
            if(proposal_state_kind && !visit(proposal,proposal_state))return false;
        }
        // Load the order only after the unchanged first-proposal exit chance.
        std::uint64_t order=local_group_order_.order(tx-sx,ty-sy);
        for(unsigned step=0;step<kGroups;++step,order>>=4U){
            const unsigned g=unsigned(order&15U);
            const unsigned begin=local_target_order_.begin(tc,g),end=local_target_order_.end(tc,g);
            if(begin==end)continue;
            GroupState current_state;
            GroupState& state=g==proposal_group?proposal_state:current_state;
            const int state_kind=g==proposal_group?proposal_state_kind:prepare(g,state,false);
            if(state_kind<0)return false;
            if(!state_kind)continue;
            for(unsigned i=begin;i<end;++i){
                const unsigned j=local_target_order_.member(tc,i);
                if(proposed && j==proposal)continue;
                if(!visit(j,state))return false;
            }
        }
        if(work)work->complete_scan=1;
        if(best==kInvalid){if(observer)observer->status=NoLegalAlternative;return false;}
        const std::uint64_t value=std::uint64_t(additive)+best;
        if(value>=kInvalid)throw std::runtime_error("R139 full recomposition overflow");
        if(value<=baseline){if(observer)observer->status=NonRaising;return false;}
        if(observer)observer->status=Raised;
        output=static_cast<std::uint32_t>(value);return true;
    }
