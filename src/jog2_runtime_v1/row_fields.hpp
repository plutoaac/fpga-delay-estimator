#pragma once
// Complete public same-row closures plus one shared certified vertical spine.
// Dijkstra is used ONLY while building public architecture fields at startup.
#include "../r212_pair45_available_group_v1/vendor/row2/vendor/row/research/AccuracyCandidate/column_transfer_v1/column_transfer.hpp"
#include <queue>

namespace jog2_runtime_fields {
using namespace column_transfer;
using State = std::uint16_t;
constexpr State ROOT = 65534, NO_STATE = 65535;
struct Edge { U node=0, cost=0; };
struct RowClass { U representative=0, cells=0; std::vector<U> signature; std::string signature_sha; };
struct EndpointChoice { bool present=false, direct=false; U cost=0, state=BAD, first_out=BAD; };
struct Features {
    NormalizedQuery query;
    bool has_U=false;
    U upper=0, spine_index=0, first_lane=0, last_lane=0, middle_arc=0, line=0;
    U prefix_class=0,suffix_class=0,prefix_available=0,suffix_available=0,finite_pairs=0;
    EndpointChoice prefix,suffix;
    std::string status;
};

class RowEndpoint {
    const Arch& a_;
    const row2_capsule::Capsule& shared_;
    std::vector<U> hi_,hz_,spines_,adjacent_spines_;
    std::array<std::vector<U>,2> vi_,vz_;
    std::array<int,P> h_index_{};
    std::array<std::vector<U>,P> arcs_;
    std::array<U,H> row_class_{};
    std::vector<RowClass> classes_;
    std::vector<U> p_,q_;
    std::vector<State> pnext_,qprev_;
    std::vector<ColumnCertificate> certificates_;
    std::vector<std::array<U,H>> line_prefix_;
    U nh_=0,nv_=0,states_=0,lanes_=0;
    D sssp_runs_=0,row_edges_=0,row_signature_geometry_checks_=0;
    double row_class_cpu_=0,row_fields_cpu_=0,vertical_cpu_=0,spine_certificate_cpu_=0;
    bool built_=false,compact_=false;
    U current_spine_=BAD;
    std::vector<int> compact_class_slot_;
    U compact_classes_=0;
    D field_peak_=0,graph_peak_=0,queue_peak_=0;
    U compact_columns_built_=0,vertical_builds_=0;
    static void cost_need(bool ok, const char* msg) {
        if (!ok) throw std::runtime_error(msg);
    }
    static D cost_add64(D a, D b) {
        cost_need(a <= pqv::INF-b, "u64 addition"); return a+b;
    }
    static U cost_add(U a, U b) {
        cost_need(a != COST_INF && b != COST_INF, "INF is not a finite cost");
        D z=cost_add64(D(a),D(b));
        cost_need(z < COST_INF, "finite u32 cost overflow"); return U(z);
    }
    static U cost_u32(D z) {
        cost_need(z < COST_INF, "finite u32 cost overflow"); return U(z);
    }
    U arc(U from,U to)const{return arcs_[from][to];}
    U state(U x,U h)const{return x*nh_+h;}
    std::size_t base(U rc,U s,U lane)const{
        if(compact_){
            cost_need(current_spine_==s&&rc<compact_class_slot_.size()&&compact_class_slot_[rc]>=0,"live compact column/class required");
            return (std::size_t(compact_class_slot_[rc])*lanes_+lane)*states_;
        }
        return ((std::size_t(rc)*spines_.size()+s)*lanes_+lane)*states_;
    }
    std::size_t tmi(U d,U v,U m)const{return (std::size_t(d)*nv_+v)*H+m;}
    std::size_t ti(U dir,U start,U m,U end)const{return (((std::size_t(dir)*nv_+start)*H+m)*nv_+end);}
    U global_lane(U dir,U v)const{return dir*nv_+v;}
    U lane_input(U lane)const{return vi_[lane/nv_][lane%nv_];}
    U lane_output(U lane)const{return vz_[lane/nv_][lane%nv_];}
    U h_output(U h)const{return hz_[h];}
    std::pair<U,U> next_key(State next,U root_output)const {
        return next==ROOT?std::make_pair(root_output,0U):std::make_pair(h_output(U(next)%nh_),U(next)/nh_);
    }
    std::pair<U,U> prev_key(State prev,U root_input,U spine)const {
        return prev==ROOT?std::make_pair(root_input,spine):std::make_pair(hi_[U(prev)%nh_],U(prev)/nh_);
    }
    void derive() {
        h_index_.fill(-1);for(auto& row:arcs_)row.assign(P,COST_INF);
        for(U u=0;u<P;++u)for(auto e:a_.arcs[u])arcs_[u][e.to]=e.w;
        for(U z=0;z<P;++z){auto n=a_.nets[z];if(n.to==BAD)continue;if(n.dx)hi_.push_back(n.to);else vi_[n.dy>0?0:1].push_back(n.to);}
        std::sort(hi_.begin(),hi_.end());nh_=U(hi_.size());need(nh_==80&&std::adjacent_find(hi_.begin(),hi_.end())==hi_.end(),"all horizontal input lanes");
        for(U h=0;h<nh_;++h){h_index_[hi_[h]]=int(h);auto n=a_.reverse[hi_[h]];need(n.to!=BAD&&n.dx&&n.dy==0,"horizontal inverse raw pairing");hz_.push_back(n.to);}
        for(U d=0;d<2;++d){std::sort(vi_[d].begin(),vi_[d].end());need(vi_[d].size()==40&&std::adjacent_find(vi_[d].begin(),vi_[d].end())==vi_[d].end(),"all same-direction vertical lanes");for(U v:vi_[d]){auto n=a_.reverse[v];need(n.to!=BAD&&n.dx==0&&(n.dy>0)==(d==0),"vertical inverse raw pairing");vz_[d].push_back(n.to);}}
        nv_=U(vi_[0].size());lanes_=2*nv_;states_=W*nh_;need(states_<ROOT&&nv_<PRED_START,"complete predecessor representation capacity");
        std::set<U> adjacent,columns;
        for(auto b:a_.blocks)if(!b.vertical&&b.horizontal&&b.lo>0&&b.hi<int(H)-1){
            need(b.l==76&&b.r==89,"frozen common internal Block interval");
            if(b.l>0)adjacent.insert(U(b.l-1));if(b.r+1<int(W))adjacent.insert(U(b.r+1));
            // All publicly possible single-horizontal-Net exterior columns.
            // The endpoint closure below is still complete, not single-Net.
            for(int x=b.l;x<=b.r;++x)for(U z:hz_){const int next=x+a_.nets[z].dx;
                if(0<=next&&next<int(W)&&(next<b.l||next>b.r))columns.insert(U(next));}
        }
        adjacent_spines_.assign(adjacent.begin(),adjacent.end());spines_.assign(columns.begin(),columns.end());
        need(adjacent_spines_==std::vector<U>({75,90})&&spines_.size()==20,"same original2 plus all certified20 exterior columns");
        for(U j=0;j<20;++j)need(spines_[j]==(j<10?66+j:80+j),"frozen public candidate-column metadata");
        need(std::binary_search(spines_.begin(),spines_.end(),74U)&&std::binary_search(spines_.begin(),spines_.end(),91U),"fixed public outer spines present");
        spines_={74,91};
    }
    void classify_rows() {
        std::map<int,std::vector<U>> groups;for(U z:hz_)groups[a_.nets[z].dx].push_back(z);
        for(const auto& g:groups)for(U z:g.second){auto n=a_.nets[z];need(n.dx==g.first&&n.dy==0&&a_.reverse[n.to].to==z&&h_index_[n.to]>=0,"every raw horizontal Net has group movement and exact paired input");}
        std::map<std::vector<U>,U> lookup;
        for(U y=0;y<H;++y){tick();std::vector<U> signature;U cells=0;
            for(U x=0;x<W;++x){signature.push_back(a_.cells[y*W+x]);cells+=a_.cells[y*W+x];}
            for(const auto& g:groups)for(U x=0;x<W;++x){Landing l;
                if(a_.cells[y*W+x]){l=land_build(a_,y*W+x,g.first,0);++row_signature_geometry_checks_;}
                if(l.legal)need(l.cell/W==y,"horizontal signature changes actual row");
                signature.push_back(l.legal?1U:0U);signature.push_back(l.legal?l.cell%W:BAD);signature.push_back(l.legal?l.fee:0U);
            }
            auto found=lookup.find(signature);
            if(found==lookup.end()){
                U id=U(classes_.size());std::ostringstream canonical;for(U x:signature)canonical<<x<<',';auto bytes=canonical.str();
                classes_.push_back({y,cells,signature,pango::sha256_hex(pango::sha256_bytes(bytes.data(),bytes.size()))});lookup.emplace(std::move(signature),id);row_class_[y]=id;
            }else row_class_[y]=found->second;
        }
    }
    void certify_spines() {
        std::map<int,std::vector<U>> groups;for(U d=0;d<2;++d)for(U z:vz_[d])groups[a_.nets[z].dy].push_back(z);
        std::set<int> spans;for(const auto& g:groups){spans.insert(g.first);for(U z:g.second){auto n=a_.nets[z];need(!n.dx&&n.dy==g.first&&a_.reverse[n.to].to==z,"all vertical group raw members");}}
        need(spans==std::set<int>{-12,-4,-2,-1,1,2,4,12},"all public vertical displacement groups");
        certificates_.resize(spines_.size());line_prefix_.resize(spines_.size());
        for(U s=0;s<spines_.size();++s){tick();U x=spines_[s];auto& c=certificates_[s];
            for(U y=0;y<H;++y){if(!a_.cells[y*W+x]){c.passed=false;++c.missing_cells;if(c.first_bad_y<0)c.first_bad_y=int(y);}D fee=0;for(auto l:a_.lines)if(!l.vertical&&l.site<int(y))fee=add(fee,l.fee);line_prefix_[s][y]=cost_u32(fee);}
            for(const auto& g:groups)for(int y=0;y<int(H);++y){int ty=y+g.first;if(ty<0||ty>=int(H)||!a_.cells[U(y)*W+x])continue;++c.geometry_checks;auto l=land_build(a_,U(y)*W+x,0,g.first);if(!l.legal||l.cell!=U(ty)*W+x||l.fee!=line(s,U(y),U(ty))){c.passed=false;++c.failed_checks;if(c.first_bad_y<0){c.first_bad_y=y;c.first_bad_dy=g.first;}}}
        }
    }

    void build_vertical() {
        // Borrow the only live capsule T/Tmin; allocate no numerical owner.
        for(U d=0;d<2;++d)for(U v=0;v<nv_;++v){
            need(shared_.first_port(d,v)==vz_[d][v]&&shared_.last_port(d,v)==vi_[d][v]&&shared_.first_span(d,v)==first_span(d,v),"same exact Row2 sorted raw-port direction/span catalog");
            for(U m=0;m<H;++m){U minimum=COST_INF;
                for(U w=0;w<nv_;++w){U cost=shared_.middle(d,v,m,w);minimum=std::min(minimum,cost);
                    if(m==0)need(cost==(v==w?0:COST_INF),"shared T m0 exact lane identity");}
                need(minimum==shared_.tmin(d,v,m),"same complete borrowed Tmin");
            }
        }
    }
    void build_fields() {
        std::size_t count=(compact_?std::size_t(compact_classes_):classes_.size()*spines_.size())*lanes_*states_;
        p_.assign(count,COST_INF);q_.assign(count,COST_INF);pnext_.assign(count,NO_STATE);qprev_.assign(count,NO_STATE);
        field_peak_=std::max(field_peak_,horizontal_field_capacity_bytes());
        struct Queue:std::priority_queue<std::pair<U,U>,std::vector<std::pair<U,U>>,std::greater<std::pair<U,U>>>{
            D capacity_bytes()const{return this->c.capacity()*sizeof(std::pair<U,U>);}
        };
        for(U rc=0;rc<classes_.size();++rc){if(compact_&&compact_class_slot_[rc]<0)continue;tick();U y=classes_[rc].representative;
            std::vector<std::vector<Edge>> forward(states_),reverse(states_);
            for(U x=0;x<W;++x)if(a_.cells[y*W+x])for(U h=0;h<nh_;++h){U from=state(x,h);
                for(auto e:a_.arcs[hi_[h]]){auto net=a_.nets[e.to];if(net.to==BAD||!net.dx)continue;auto land=land_build(a_,y*W+x,net.dx,0);if(!land.legal)continue;
                    need(land.cell/W==y&&h_index_[net.to]>=0,"complete row graph actual landing");U to=state(land.cell%W,U(h_index_[net.to])),weight=cost_add(e.w,land.fee);
                    forward[from].push_back({to,weight});reverse[to].push_back({from,weight});++row_edges_;
                }
            }
            D graph=(forward.capacity()+reverse.capacity())*sizeof(std::vector<Edge>);
            for(const auto&edges:forward)graph+=edges.capacity()*sizeof(Edge);
            for(const auto&edges:reverse)graph+=edges.capacity()*sizeof(Edge);
            graph_peak_=std::max(graph_peak_,graph);
            const U begin=compact_?current_spine_:0,end=compact_?current_spine_+1:U(spines_.size());
            for(U s=begin;s<end;++s)for(U lane=0;lane<lanes_;++lane){tick();U x=spines_[s],out=lane_output(lane),in=lane_input(lane);auto offset=base(rc,s,lane);Queue pq;
                // P terminal is spine Z_v. Seed EVERY horizontal input's final
                // direct Arc at the spine, then run reverse Dijkstra to closure.
                if(a_.cells[y*W+x])for(U h=0;h<nh_;++h){U cost=arc(hi_[h],out);if(cost==COST_INF)continue;U node=state(x,h);p_[offset+node]=cost;pnext_[offset+node]=ROOT;pq.push({cost,node});}
                while(!pq.empty()){auto current=pq.top();pq.pop();U dist=current.first,node=current.second;if(dist!=p_[offset+node])continue;
                    for(auto e:reverse[node]){U candidate=cost_add(dist,e.cost);auto index=offset+e.node;State old=pnext_[index];bool improve=candidate<p_[index];bool tie=candidate==p_[index]&&(old==NO_STATE||next_key(State(node),out)<next_key(old,out));
                        if(improve||tie){p_[index]=candidate;pnext_[index]=State(node);if(improve)pq.push({candidate,e.node});}
                    }
                }
                ++sssp_runs_;
                // Q starts at spine vertical II_w, before its first horizontal
                // Arc+Net. The root may be outside the 80 horizontal input set.
                if(a_.cells[y*W+x])for(auto e:a_.arcs[in]){auto net=a_.nets[e.to];if(net.to==BAD||!net.dx)continue;auto land=land_build(a_,y*W+x,net.dx,0);if(!land.legal)continue;need(land.cell/W==y&&h_index_[net.to]>=0,"Q root actual first horizontal Net");U node=state(land.cell%W,U(h_index_[net.to])),cost=cost_add(e.w,land.fee);auto index=offset+node;
                    if(cost<q_[index]){q_[index]=cost;qprev_[index]=ROOT;pq.push({cost,node});}
                }
                while(!pq.empty()){auto current=pq.top();pq.pop();U dist=current.first,node=current.second;if(dist!=q_[offset+node])continue;
                    for(auto e:forward[node]){U candidate=cost_add(dist,e.cost);auto index=offset+e.node;State old=qprev_[index];bool improve=candidate<q_[index];bool tie=candidate==q_[index]&&(old==NO_STATE||prev_key(State(node),in,x)<prev_key(old,in,x));
                        if(improve||tie){q_[index]=candidate;qprev_[index]=State(node);if(improve)pq.push({candidate,e.node});}
                    }
                }
                ++sssp_runs_;queue_peak_=std::max(queue_peak_,pq.capacity_bytes());
            }
        }
    }
    void take_endpoint(EndpointChoice& best,U value,bool direct,U node,U first_out)const {
        if(!best.present||value<best.cost||(value==best.cost&&std::make_tuple(first_out,node,direct)<std::make_tuple(best.first_out,best.state,best.direct)))best={true,direct,value,node,first_out};
    }
public:
    RowEndpoint(const Arch& a,const row2_capsule::Capsule& shared):a_(a),shared_(shared){}
    void build(){need(!built_,"RowEndpoint build once");derive();double t=cpu();classify_rows();row_class_cpu_=cpu()-t;t=cpu();certify_spines();spine_certificate_cpu_=cpu()-t;t=cpu();build_vertical();vertical_cpu_=cpu()-t;t=cpu();build_fields();row_fields_cpu_=cpu()-t;built_=true;}
    // One metadata/T owner; only classes with actual corridor query cells
    // receive horizontal fields. Each live column is discarded after packing.
    void prepare_compact(){
        need(!built_,"compact prepare once");compact_=true;derive();double at=cpu();classify_rows();row_class_cpu_=cpu()-at;
        compact_class_slot_.assign(classes_.size(),-1);
        for(U rc=0;rc<classes_.size();++rc){bool usable=false;
            for(U x=76;x<=89;++x)usable=usable||a_.cells[classes_[rc].representative*W+x];
            if(usable)compact_class_slot_[rc]=int(compact_classes_++);
        }
        at=cpu();certify_spines();spine_certificate_cpu_=cpu()-at;at=cpu();build_vertical();vertical_cpu_=cpu()-at;built_=true;
    }
    void build_compact_column(U spine){
        need(built_&&compact_&&current_spine_==BAD&&spine<spines_.size(),"one live compact column");
        current_spine_=spine;const double at=cpu();build_fields();row_fields_cpu_+=cpu()-at;++compact_columns_built_;
    }
    void release_compact_column(){
        std::vector<U>().swap(p_);std::vector<U>().swap(q_);std::vector<State>().swap(pnext_);std::vector<State>().swap(qprev_);current_spine_=BAD;
    }
    D horizontal_field_capacity_bytes()const{return (p_.capacity()+q_.capacity())*sizeof(U)+(pnext_.capacity()+qprev_.capacity())*sizeof(State);}
    D compact_field_peak_bytes()const{return field_peak_;}
    D compact_graph_peak_bytes()const{return graph_peak_;}
    D compact_queue_peak_bytes()const{return queue_peak_;}
    U compact_classes()const{return compact_classes_;}
    U compact_columns_built()const{return compact_columns_built_;}
    U vertical_builds()const{return vertical_builds_;}
    U middle_row_min(U d,U v,U m)const{return shared_.tmin(d,v,m);}
    D minimum_capacity_bytes()const{return 0;}
    D line_capacity_bytes()const{return line_prefix_.capacity()*sizeof(std::array<U,H>);}
    D auxiliary_vector_capacity_bytes()const{
        D n=(hi_.capacity()+hz_.capacity()+spines_.capacity()+adjacent_spines_.capacity())*sizeof(U);
        for(U d=0;d<2;++d)n+=(vi_[d].capacity()+vz_[d].capacity())*sizeof(U);
        for(const auto&r:arcs_)n+=r.capacity()*sizeof(U);
        n+=classes_.capacity()*sizeof(RowClass)+certificates_.capacity()*sizeof(ColumnCertificate)+compact_class_slot_.capacity()*sizeof(int);
        for(const auto&r:classes_)n+=r.signature.capacity()*sizeof(U)+r.signature_sha.capacity()+1;
        return n;
    }
    U line(U s,U y,U ty)const{return y<ty?line_prefix_[s][ty]-line_prefix_[s][y]:line_prefix_[s][y]-line_prefix_[s][ty];}
    // Read-only factor access. Same endpoint minimization and tie as features().
    // No extra P/Q/T storage and no build/search from these methods.
    using EndpointVector=std::array<EndpointChoice,40>;
    EndpointVector prefix_vector(Node source,U spine,U direction)const {
        EndpointVector out{};const U sx=source.cell%W,sy=source.cell/W,rc=row_class_[sy];
        struct Start {U node,cost,out;};std::vector<Start> starts;
        for(auto e:a_.arcs[source.port]){auto n=a_.nets[e.to];if(n.to==BAD||!n.dx)continue;
            auto l=land_build(a_,source.cell,n.dx,0);if(!l.legal)continue;
            need(l.cell/W==sy&&h_index_[n.to]>=0,"factor first horizontal connector");
            starts.push_back({state(l.cell%W,U(h_index_[n.to])),finite_add(e.w,l.fee),e.to});}
        for(U v=0;v<nv_;++v){auto offset=base(rc,spine,global_lane(direction,v));U z=vz_[direction][v];
            if(sx==spines_[spine]&&arc(source.port,z)!=COST_INF)take_endpoint(out[v],arc(source.port,z),true,BAD,z);
            for(auto c:starts){U tail=p_[offset+c.node];if(tail!=COST_INF)take_endpoint(out[v],finite_add(c.cost,tail),false,c.node,c.out);}}
        return out;
    }
    EndpointVector suffix_vector(Node target,U spine,U direction)const {
        EndpointVector out{};const U tx=target.cell%W,rc=row_class_[target.cell/W];
        for(U w=0;w<nv_;++w){auto offset=base(rc,spine,global_lane(direction,w));U root=vi_[direction][w];
            if(tx==spines_[spine]&&arc(root,target.port)!=COST_INF)take_endpoint(out[w],arc(root,target.port),true,BAD,target.port);
            for(U h=0;h<nh_;++h){U edge=arc(hi_[h],target.port),before=q_[offset+state(tx,h)];
                if(edge!=COST_INF&&before!=COST_INF)take_endpoint(out[w],finite_add(before,edge),false,state(tx,h),h_output(h));}}
        return out;
    }
    U first_span(U direction,U v)const{return U(std::abs(a_.nets[vz_[direction][v]].dy));}
    U first_port(U direction,U v)const{return vz_[direction][v];}
    U last_port(U direction,U w)const{return vi_[direction][w];}
    U middle_cost(U direction,U v,U m_after_first,U w)const{return shared_.middle(direction,v,m_after_first,w);}
    // Read-only fusion access: existing P/Q/T and dense Arc ownership stays here.
    U horizontal_count()const{return nh_;}
    U horizontal_input(U h)const{return hi_[h];}
    U horizontal_output(U h)const{return hz_[h];}
    U horizontal_state(U x,U h)const{return state(x,h);}
    U arc_cost(U from,U to)const{return arc(from,to);}
    U prefix_from_state(U cell,U spine,U direction,U v,U node)const{return p_[base(row_class_[cell/W],spine,global_lane(direction,v))+node];}
    U suffix_to_state(U cell,U spine,U direction,U w,U node)const{return q_[base(row_class_[cell/W],spine,global_lane(direction,w))+node];}


    const std::vector<U>& spines()const{return spines_;}
    const std::vector<RowClass>& classes()const{return classes_;}
    const std::array<U,H>& row_classes()const{return row_class_;}
    const std::vector<ColumnCertificate>& certificates()const{return certificates_;}
    U first_output(const Features& f)const{return vz_[f.query.direction][f.first_lane];}
    U final_input(const Features& f)const{return vi_[f.query.direction][f.last_lane];}
    D sssp_runs()const{return sssp_runs_;}D row_edges()const{return row_edges_;}D row_geometry_checks()const{return row_signature_geometry_checks_;}
    std::array<D,6> table_bytes()const{return{D(p_.size()*sizeof(U)),D(q_.size()*sizeof(U)),D(pnext_.size()*sizeof(State)),D(qprev_.size()*sizeof(State)),0,0};}
    std::array<D,6> table_capacity_bytes()const{return{D(p_.capacity()*sizeof(U)),D(q_.capacity()*sizeof(U)),D(pnext_.capacity()*sizeof(State)),D(qprev_.capacity()*sizeof(State)),0,0};}
    std::array<double,4> build_cpu()const{return{row_class_cpu_,spine_certificate_cpu_,vertical_cpu_,row_fields_cpu_};}
};
} // namespace jog2_runtime_fields
