#pragma once
#ifndef ROW2_CAPSULE_EXTERNAL_JSON_SHA_HEADERS
#include "../../../../src/minijson.hpp"
#include "../../../../src/sha256.hpp"
#endif
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace pqv {
namespace fs=std::filesystem;
using U=std::uint32_t; using D=std::uint64_t;
constexpr U W=120,H=550,P=496,QX=18,QC=QX*H,N=QC*P,PC=W*H;
constexpr U BAD=std::numeric_limits<U>::max();
constexpr D INF=std::numeric_limits<D>::max();
constexpr U MAX_NET=PC*160;
inline D deadline=0;
inline void need(bool b,const std::string&s){if(!b)throw std::runtime_error(s);}
inline void need(bool b,const char*s){if(!b)throw std::runtime_error(s);}
inline void tick(){auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();need(ms>=0&&D(ms)<deadline,"deadline");}
inline double cpu(){return double(std::clock())/CLOCKS_PER_SEC;}
inline std::string sha(const fs::path&p){return pango::sha256_hex(pango::sha256_file(p));}
inline std::string quote(const std::string&s){std::string r="\"";for(unsigned char c:s){if(c=='"'||c=='\\'){r+='\\';r+=char(c);}else if(c=='\n')r+="\\n";else {need(c>=32,"JSON control char");r+=char(c);}}return r+'"';}
inline std::string ref(const fs::path&p){return "{\"path\":"+quote(p.generic_string())+",\"bytes\":"+std::to_string(fs::file_size(p))+",\"sha256\":"+quote(sha(p))+"}";}
inline void json_file(const fs::path&p,const std::string&s){need(!fs::exists(p),"existing report");fs::create_directories(p.parent_path());std::ofstream f(p);f<<s<<'\n';f.close();need(bool(f),"report write");std::cout<<"{\"report\":"<<ref(p)<<"}\n";}
inline void fresh(const fs::path&p){need(!fs::exists(p),"output exists");fs::create_directories(p);}
inline std::string text(const fs::path&p,std::size_t cap=8u<<20){auto n=fs::file_size(p);need(n<=cap,"text size cap");std::string s(n,'\0');std::ifstream f(p,std::ios::binary);f.read(s.data(),s.size());need(bool(f),"text read");return s;}
inline U number(const minijson::Value&v){auto n=v.as_integer();need(n>=0&&D(n)<=BAD,"u32 JSON");return U(n);}
inline D add(D a,D b){need(a<=INF-b,"u64 addition");return a+b;}
inline U bx(U x){return x<75?0:x>90?17:x-74;}
inline U qc(U x,U y){return y*QX+bx(x);}
inline U qnode(U cell,U port){need(cell<PC&&port<P,"physical node extent");return qc(cell%W,cell/W)*P+port;}
struct Args{
 std::map<std::string,std::string> a;
 Args(int argc,char**argv){for(int i=1;i<argc;i+=2){need(i+1<argc&&std::string(argv[i]).rfind("--",0)==0,"key/value CLI");need(a.emplace(argv[i],argv[i+1]).second,"duplicate CLI");}deadline=std::stoull(get("--deadline-utc-ms"));tick();}
 std::string get(const std::string&k)const{auto i=a.find(k);need(i!=a.end(),"missing CLI "+k);return i->second;}
 void only(std::initializer_list<const char*> ks)const{std::set<std::string>s;for(auto k:ks)s.insert(k);for(auto&x:a)need(s.count(x.first),"unknown CLI "+x.first);}
};
inline constexpr std::array<const char*,5> ARCH_NAMES={"SRB_Arc.json","SRB_Gap.json","SRB_Inst.json","SRB_Net.json","SRB_Port.json"};
inline constexpr std::array<const char*,5> ARCH_SHAS={
 "6c51e426b6820246151d903bf16d58ff9b857be5648243f10258055de8b19dff",
 "5e6a156373bcb8c1a653381d2a2cc7f16db1a2fec0e44362c936d99b66d9d6dd",
 "5b7dc880f67007b7fb10e33ac0864110a1c7604813a8730aedef60216000e277",
 "4231b9d315f9e27646aaae8d4fa35581825bbd07d4186d2f7f44813af6c22244",
 "e45cce375c1e14253ff3bdb4839962a97a46b4ea996917b36b189efd823d6515"};
inline std::string arch_identity(){std::string s="{";for(U i=0;i<5;++i){if(i)s+=',';s+=quote(ARCH_NAMES[i])+":"+quote(ARCH_SHAS[i]);}return s+'}';}
struct Arc{U to,w;};
struct Net{U to=BAD;int dx=0,dy=0;};
struct Block{int l,r,lo,hi;bool horizontal,vertical;U hf,vf,id;};
struct Line{bool vertical;int site;U fee;};
struct Arch{
 std::array<std::string,P> names;
 std::map<std::string,U> port;
 std::array<std::vector<Arc>,P> arcs;
 std::array<Net,P> nets,reverse;
 std::array<unsigned char,PC> cells{};
 std::array<unsigned char,QC> qcells{};
 std::array<unsigned char,P> source{};
 std::vector<Block> blocks;std::vector<Line> lines;U cell_count=0,arc_count=0;
 minijson::Value load(const fs::path&dir,U i){auto s=text(dir/ARCH_NAMES[i]);need(pango::sha256_hex(pango::sha256_bytes(s.data(),s.size()))==ARCH_SHAS[i],"architecture SHA");return minijson::Parser(s).parse();}
 struct MetadataCopyTag {};
 explicit Arch(MetadataCopyTag) {} // transient copy of already-owned R212 public metadata; no file/model I/O
 explicit Arch(const fs::path&dir){
  {auto j=load(dir,4);auto&v=j.at("Port").as_array();need(v.size()==P,"496 ports");for(U i=0;i<P;++i){names[i]=v[i].at("Name").as_string();need(port.emplace(names[i],i).second,"duplicate port");}}
  {auto j=load(dir,2);auto&v=(j.contains("Inst")?j.at("Inst"):j.at("Insts")).as_array();for(auto&r:v){U x=number(r.at("x")),y=number(r.at("y"));need(x<W&&y<H&&!cells[y*W+x],"physical cell");cells[y*W+x]=1;qcells[qc(x,y)]=1;++cell_count;}need(cell_count==60200,"fixed physical cells");}
  {auto j=load(dir,0);std::set<std::pair<U,U>>seen;for(auto&r:j.at("Arcs").as_array()){U u=port.at(r.at("from").as_string()),v=port.at(r.at("to").as_string()),w=number(r.at("delay"));need(w>0&&seen.emplace(u,v).second,"positive unique Arc");arcs[u].push_back({v,w});source[u]=1;++arc_count;}need(arc_count==8192,"Arc count");for(auto&row:arcs)std::sort(row.begin(),row.end(),[](Arc a,Arc b){return a.to<b.to;});}
  {auto j=load(dir,3);U count=0;for(auto&r:j.at("Nets").as_array()){U u=port.at(r.at("from").as_string()),v=port.at(r.at("to").as_string());int dx=int(r.at("delta x").as_integer()),dy=int(r.at("delta y").as_integer());need(nets[u].to==BAD&&reverse[v].to==BAD&&bool(dx)!=bool(dy)&&std::max(std::abs(dx),std::abs(dy))<=12,"Net pair/axis/span");need(!source[u]&&source[v],"Net roles");nets[u]={v,dx,dy};reverse[v]={u,dx,dy};++count;}need(count==160,"Net count");}
  {auto j=load(dir,1);auto&g=j.at("Gap");for(auto&r:g.at("Line").as_array()){auto d=r.at("direction").as_string();need(d=="vertical"||d=="horizontal","Line axis");lines.push_back({d=="vertical",int(number(r.at("site"))),number(r.at("delay"))});}for(auto&r:g.at("Block").as_array()){Block b{int(number(r.at("left"))),int(number(r.at("right"))),int(number(r.at("lower"))),int(number(r.at("upper"))),r.at("horizontal crossable").as_bool(),r.at("vertical crossable").as_bool(),number(r.at("horizontal cross delay")),number(r.at("vertical cross delay")),number(r.at("id"))};need(0<=b.l&&b.l<=b.r&&b.r<int(W)&&0<=b.lo&&b.lo<=b.hi&&b.hi<int(H),"Block extent");blocks.push_back(b);}need(blocks.size()<=32,"Block bitmask cap");}
  U ns=0;for(U p=0;p<P;++p){ns+=source[p];for(auto&e:arcs[p])need(!source[e.to],"Arc bipartition");}need(ns==208,"source ports");need(std::count(qcells.begin(),qcells.end(),1)==5700,"fixed quotient cell coverage");
 }
};
struct Landing{bool legal=false;U cell=0,fee=0;};
// Producer rule: unit walk; existent cells consume span, crossable holes skip it.
inline Landing land_build(const Arch&a,U cell,int dx,int dy){
 int x=int(cell%W),y=int(cell/W),ox=x,oy=y,span=std::abs(dx?dx:dy),step=(dx?dx:dy)>0?1:-1;
 bool h=dx!=0;U flown=0;int done=0;
 while(done<span){if(h)x+=step;else y+=step;if(x<0||x>=int(W)||y<0||y>=int(H))return{};
  if(a.cells[y*W+x]){++done;continue;}int hit=-1;for(U b=0;b<a.blocks.size();++b){auto&t=a.blocks[b];if(t.l<=x&&x<=t.r&&t.lo<=y&&y<=t.hi){hit=int(b);break;}}if(hit<0)return{};auto&t=a.blocks[hit];if(h?t.horizontal:t.vertical)flown|=U(1)<<hit;else ++done;
 }
 if(!a.cells[y*W+x])return{};D fee=0;
 for(auto&l:a.lines)if(l.vertical==h){int lo=h?std::min(ox,x):std::min(oy,y),hi=h?std::max(ox,x):std::max(oy,y);if(lo<=l.site&&l.site<hi)fee=add(fee,l.fee);}
 for(U b=0;b<a.blocks.size();++b)if(flown&(U(1)<<b))fee=add(fee,h?a.blocks[b].hf:a.blocks[b].vf);
 need(fee<=BAD,"Net fee overflow");return{true,U(y)*W+U(x),U(fee)};
}
// Checker rule is separate: enumerate a finite ray and charge crossed sets only
// after locating the endpoint. It never calls the producer landing routine.
inline Landing land_check(const Arch&a,U cell,int dx,int dy){
 const int x0=int(cell%W),y0=int(cell/W),sx=(dx>0)-(dx<0),sy=(dy>0)-(dy<0),required=std::abs(dx)+std::abs(dy);
 int counted=0,ex=-1,ey=-1;std::array<bool,32> cross{};
 for(int k=1;k<=int(W+H);++k){int x=x0+k*sx,y=y0+k*sy;if(x<0||x>=int(W)||y<0||y>=int(H))break;
  if(a.cells[U(y)*W+U(x)])++counted;
  else {bool found=false,skip=false;for(U i=0;i<a.blocks.size();++i){auto b=a.blocks[i];if(x>=b.l&&x<=b.r&&y>=b.lo&&y<=b.hi){need(!found,"overlapping missing-cell Blocks");found=true;skip=dx?b.horizontal:b.vertical;if(skip)cross[i]=true;}}if(!found)break;if(!skip)++counted;}
  if(counted==required){if(a.cells[U(y)*W+U(x)]){ex=x;ey=y;}break;}
 }
 if(ex<0)return{};D fee=0;
 for(auto l:a.lines){bool crossed=l.vertical?((x0<=l.site&&ex>l.site)||(ex<=l.site&&x0>l.site)):((y0<=l.site&&ey>l.site)||(ey<=l.site&&y0>l.site));if(crossed)fee=add(fee,l.fee);}
 for(U i=0;i<a.blocks.size();++i)if(cross[i])fee=add(fee,dx?a.blocks[i].hf:a.blocks[i].vf);
 need(fee<=BAD,"independent Net fee overflow");return{true,U(ey)*W+U(ex),U(fee)};
}
struct Node{U cell,port;};
inline Node parse_pin(const Arch&a,const std::string&s){need(s.rfind("SRB_",0)==0,"pin prefix");auto u=s.find('_',4),v=s.find('/',u);need(u!=s.npos&&v!=s.npos,"pin syntax");auto dec=[](const std::string&t){need(!t.empty()&&t.find_first_not_of("0123456789")==t.npos,"pin decimal");return std::stoul(t);};auto x=dec(s.substr(4,u-4)),y=dec(s.substr(u+1,v-u-1));need(x<W&&y<H&&a.cells[y*W+x],"pin physical cell");return{U(y*W+x),a.port.at(s.substr(v+1))};}
inline std::string pin(const Arch&a,Node n){return "SRB_"+std::to_string(n.cell%W)+"_"+std::to_string(n.cell/W)+"/"+a.names[n.port];}
inline bool same(Node a,Node b){return a.cell==b.cell&&a.port==b.port;}
struct Normal{Node s{},t{};D fee=0;U source_fee=0,target_fee=0;bool resolved=false,selected=false;int block=-1;};
inline Normal normalize(const Arch&a,Node s,Node t){
 Normal n;n.s=s;n.t=t;if(same(s,t)){n.resolved=true;return n;}
 if(!a.source[s.port]){auto z=a.nets[s.port];need(z.to!=BAD,"source terminal without mandatory Net");auto l=land_check(a,s.cell,z.dx,z.dy);need(l.legal,"source mandatory illegal");n.s={l.cell,z.to};n.source_fee=l.fee;n.fee=l.fee;if(same(n.s,t)){n.resolved=true;return n;}}
 if(a.source[t.port]){auto z=a.reverse[t.port];need(z.to!=BAD,"target has no mandatory incoming Net");auto back=land_check(a,t.cell,-z.dx,-z.dy);need(back.legal,"reverse mandatory illegal");auto f=land_check(a,back.cell,z.dx,z.dy);need(f.legal&&f.cell==t.cell&&f.fee==back.fee,"mandatory reverse/forward");n.t={back.cell,z.to};n.target_fee=f.fee;if(same(s,n.t)){n.source_fee=0;n.fee=f.fee;n.resolved=true;return n;}n.fee=add(n.fee,f.fee);}
 if(same(n.s,n.t)){n.resolved=true;return n;}
 int x=int(n.s.cell%W),y=int(n.s.cell/W),tx=int(n.t.cell%W),ty=int(n.t.cell/W);U count=0;
 for(U i=0;i<a.blocks.size();++i){auto b=a.blocks[i];if(!b.vertical&&b.horizontal&&b.lo>0&&b.hi<int(H)-1&&x>=b.l&&x<=b.r&&tx>=b.l&&tx<=b.r&&std::min(y,ty)<b.lo&&std::max(y,ty)>b.hi){++count;n.block=int(i);}}
 n.selected=count==1;return n;
}
struct Query{U id;std::string from,to;};
inline std::vector<Query> queries(const fs::path&p,U max){std::ifstream f(p);need(bool(f),"query CSV open");std::string s;std::getline(f,s);if(!s.empty()&&s.back()=='\r')s.pop_back();need(s=="case_id,From,To","public query schema only");std::vector<Query>q;std::set<U>seen;while(std::getline(f,s)){need(s.size()<512,"public query line cap");if(!s.empty()&&s.back()=='\r')s.pop_back();auto x=s.find(','),y=s.find(',',x+1);need(x!=s.npos&&y!=s.npos&&s.find(',',y+1)==s.npos,"public query fields");auto id=s.substr(0,x);need(!id.empty()&&id.find_first_not_of("0123456789")==id.npos,"case ID");auto v=std::stoull(id);need(v<46608&&seen.insert(U(v)).second,"case ID unique/range");q.push_back({U(v),s.substr(x+1,y-x-1),s.substr(y+1)});need(q.size()<=max,"query count cap");}need(f.eof(),"query EOF");return q;}
}
