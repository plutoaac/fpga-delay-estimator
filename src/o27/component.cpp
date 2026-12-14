// Standalone public component QA. No Gold, model, solver, path regeneration or
// official/performance claim; compares the old sealed complete One2 numbers.
#include "r212_metadata_adapter.hpp"
#include "one2_cap.hpp"
#include <iomanip>
namespace {
using namespace pqv;using namespace column_transfer;
std::string digest(const std::string&s){return pango::sha256_hex(pango::sha256_bytes(s.data(),s.size()));}
std::vector<std::string>split(const std::string&s){std::vector<std::string>v;std::size_t b=0;for(;;){const auto e=s.find(',',b);v.push_back(s.substr(b,e==s.npos?e:e-b));if(e==s.npos)return v;b=e+1;}}
}
int main(int argc,char**argv)try{
    using namespace pqv;using namespace column_transfer;
    const double started=cpu();Args args(argc,argv);args.only({"--arch","--inputs","--inputs-sha","--out","--deadline-utc-ms"});
    const auto raw=text(args.get("--inputs"),1<<20);need(digest(raw)==args.get("--inputs-sha"),"One2 new whitelist input manifest identity");
    const auto input=minijson::Parser(raw).parse();need(input.at("schema").as_string()=="one2_7590_public_inputs_v1"&&number(input.at("rows"))==33819,"One2 full33819 public component only");
    const auto&csvref=input.at("csv");const auto csv=text(csvref.at("path").as_string(),4<<20);
    need(csv.size()==number(csvref.at("bytes"))&&digest(csv)==csvref.at("sha256").as_string(),"One2 newly prepared whitelist CSV identity");
    fs::path out=args.get("--out");fresh(out);double at=cpu();Arch a(args.get("--arch"));const double arch_cpu=cpu()-at;
    at=cpu();row2_capsule::Capsule capsule(a);const double capsule_cpu=cpu()-at;
    at=cpu();jog2_runtime_fields::RowEndpoint row(a,capsule);row.prepare_compact();jog2_runtime_grouped::Grouped geometry(a,row);const double metadata_cpu=cpu()-at;
    at=cpu();one2_7590::Cap cap(a,row,capsule);const double cap_build_cpu=cpu()-at;
    need(row.sssp_runs()==0&&row.vertical_builds()==0&&row.horizontal_field_capacity_bytes()==0,"component adds no horizontal fields/SSSP or T owner");
    std::istringstream stream(csv);std::string line;std::getline(stream,line);if(!line.empty()&&line.back()=='\r')line.pop_back();need(line=="row,From,To,Q,Uone2","public whitelist, no labels/features");
    std::ofstream output(out/"COMPONENT.csv",std::ios::binary);need(bool(output),"fresh One2 component CSV");output<<"row,From,To,Q,Uone2_uncensored_cap,Uone2_sealed,output,expected,threshold_checks\n";
    U count=0,last=0;D changed=0,thresholds=0;double component_cpu=0;
    while(std::getline(stream,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();const auto values=split(line);need(values.size()==5&&count<33819,"One2 full public CSV extent");
        const U id=U(std::stoul(values[0])),Q=U(std::stoul(values[3])),sealed=U(std::stoul(values[4]));need((count==0||last<id)&&id<226160&&Q<COST_INF&&sealed<COST_INF,"One2 original ascending row ids and finite numbers");last=id;
        const auto s=parse_pin(a,values[1]),t=parse_pin(a,values[2]);one2_7590::Prepared prepared;prepared.query=normalize_query(a,s,t);const auto&q=prepared.query;
        need(q.valid&&q.gate&&!q.n.resolved,"One2 original full structural gate");
        for(U g=0;g<8;++g){prepared.source[g]=geometry.side_geometry(q,g,jog2_runtime_reference::Kind::Source);prepared.target[g]=geometry.side_geometry(q,g,jog2_runtime_reference::Kind::Target);}
        const auto old=capsule.full(row2_capsule::query(q));const U U0=old.has_U?old.choice.cost:COST_INF;need(Q<=U0,"actual Q already capped by original Row2; absent no-jog is INF");
        at=cpu();const U result=cap.apply(prepared,Q);component_cpu+=cpu()-at;const U expected=std::min(Q,sealed);need(result==expected,"all33819 strict post-Q scalar min contract");
        const std::array<U,4>limits{{0,sealed,sealed+1,COST_INF-1}};U uncensored=0;
        for(U limit:limits){const U after_old=std::min(limit,U0),value=cap.apply(prepared,after_old);need(value==std::min(limit,sealed),"strict threshold includes equality and uncensored prior Row2");if(limit==COST_INF-1)uncensored=value;++thresholds;}
        // The sealed family is finite. min(INF-1,U0,Ujog) therefore recovers
        // its full value, independently of the actual fitted prediction Q.
        need(uncensored==sealed,"all33819 full finite One2 matches inherited sealed reference");
        output<<id<<','<<values[1]<<','<<values[2]<<','<<Q<<','<<uncensored<<','<<sealed<<','<<result<<','<<expected<<",4\n";
        changed+=result<Q;++count;if((count&127)==0)tick();
    }
    output.close();need(count==33819&&stream.eof()&&bool(output),"complete33819 output retained");
    std::ostringstream report;report<<std::setprecision(12)<<"{\"schema\":\"one2_7590_component_v1\",\"passed\":true,\"complete\":true,\"rows\":"<<count<<",\"changed_actual_Q\":"<<changed<<",\"threshold_checks\":"<<thresholds<<",\"sealed_reference_mismatch\":0,\"strict_postQ_mismatch\":0,\"sealed_reference_reused\":true,\"reference_reenumerated\":false,\"full_finite_min_checked\":true,\"source_freeze_sha256\":"<<quote(ONE2_7590_SOURCE_SHA)<<",\"numeric_bytes\":"<<cap.numeric_bytes()<<",\"numeric_capacity_bytes\":"<<cap.numeric_capacity_bytes()<<",\"new_SSSP\":0,\"T_Tmin_owners\":1,\"new_Gold\":false,\"Gold_read\":false,\"model_read\":false,\"both\":false,\"spines\":[75,90],\"max_new_groups\":32,\"actual_estimator\":false,\"CPU_seconds\":{\"arch\":"<<arch_cpu<<",\"original_capsule\":"<<capsule_cpu<<",\"geometry_metadata\":"<<metadata_cpu<<",\"new_contraction\":"<<cap_build_cpu<<",\"strict_cap33819\":"<<component_cpu<<",\"before_report\":"<<cpu()-started<<"},\"output\":"<<ref(out/"COMPONENT.csv")<<"}";
    json_file(out/"RESULT.json",report.str());return 0;
}catch(const std::exception&e){std::cerr<<"One2 public component failed; partial retained: "<<e.what()<<'\n';return 2;}
