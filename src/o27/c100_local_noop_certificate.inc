// C0 is called only after the unchanged plan selected kind1 in the original
// direct-vector eligible AND same_side subset. It consumes that same proposal.
// No P, free-prefix, actual reverse, signed Block or new table is read here.
    struct C0Geometry {int qx,qy;unsigned group;}; // Optional DEV trace scratch only.
    template<class Incoming,class Line>
    bool local_noop_certificate(unsigned tc,int sx,int sy,int tx,int ty,
                                const Incoming& incoming,unsigned proposal,Line line,
                                C0Geometry* geometry=nullptr)const {
        if(proposal>=incoming.count || incoming.delay[proposal]==65535U)return false;
        const unsigned h=incoming.hub[proposal];
        if(h>=kHubs || hub_net_[h].group>=kGroups)throw std::runtime_error("C0 incoming hub");
        const auto& net=hub_net_[h];const unsigned bit=1U<<net.group;
        const auto mask=bad_nominal_reverse_[unsigned(ty)*120U+unsigned(tx)];
        if(mask&bit)return false; // Real reverse must return the nominal origin.
        const int qx=tx-net.dx,qy=ty-net.dy;
        if(!((sx<76 && tx<76 && qx<76) || (sx>89 && tx>89 && qx>89)))return false;
        // Normal Net + zero Line(Q,T) implies zero triangle surplus. Otherwise
        // require exactly zero Line from Q to its moving-axis projection.
        if(mask&(bit<<16U)){
            if(net.dx){
                const int projected=std::clamp(qx,std::min(sx,tx),std::max(sx,tx));
                if(qx!=projected && line(qx,qy,projected,qy)!=0)return false;
            }else{
                const int projected=std::clamp(qy,std::min(sy,ty),std::max(sy,ty));
                if(qy!=projected && line(qx,qy,qx,projected)!=0)return false;
            }
        }
        if(geometry)*geometry={qx,qy,net.group};
        (void)tc; // Incoming list already identifies the unchanged canonical target.
        return true;
    }

    // Complete public-domain diagnostic only, after the existing arena and
    // proposal have been constructed. No new solver or retained numeric table.
    template<class Incoming,class Prefix>
    bool verify_local_proposal_inequality(unsigned sc,unsigned tc,int dx,int dy,
                                          const Incoming& incoming,unsigned proposal,Prefix prefix)const {
        if(proposal>=incoming.count || incoming.delay[proposal]==65535U)
            throw std::runtime_error("C0 public proposal is not a real incoming member");
        const unsigned h=incoming.hub[proposal];
        if(h>=kHubs)throw std::runtime_error("C0 public proposal hub");
        const auto& net=hub_net_[h];const int px=dx-net.dx,py=dy-net.dy;
        if(std::abs(px)>20 || std::abs(py)>24)
            throw std::runtime_error("C0 public prefix exceeds proved stored rectangle");
        const std::uint32_t nominal=prefix(sc,tc,dx,dy);
        std::uint32_t before_net=prefix(sc,net.terminal,px,py);
        if(!px && !py){
            const unsigned d=direct(sc,net.terminal);
            if(d!=65535U)before_net=std::min(before_net,std::uint32_t(d));
        }
        if(nominal>=65535U || before_net==kInvalid ||
           std::uint64_t(before_net)+incoming.delay[proposal]>nominal)
            throw std::runtime_error("C0 public U+Arc<=M failed sc="+std::to_string(sc)+
                " tc="+std::to_string(tc)+" dx="+std::to_string(dx)+" dy="+std::to_string(dy)+
                " proposal="+std::to_string(proposal)+" U="+std::to_string(before_net)+
                " Arc="+std::to_string(incoming.delay[proposal])+" M="+std::to_string(nominal));
        return !px && !py;
    }
