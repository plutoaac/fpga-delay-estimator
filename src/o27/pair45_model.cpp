#include "pair45_model.hpp"
#include "pair45_identity.hpp"
#include "sha256.hpp"
#include "minijson.hpp"
#include <cfenv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <utility>
#include <vector>
#if defined(__FAST_MATH__) || defined(C100_CORE) || defined(P32_KERNEL)
#error "VerticalPair45 inference must be compiled as a separate strict-FP TU without R212 macros/LTO"
#endif
static_assert(__GNUC__==11&&__cplusplus==201703L,"GCC11/C++17 inference contract");
namespace pango { namespace pair45 {
namespace {
using U=std::uint64_t;
constexpr unsigned F=45,T=256,D=8,SLOTS=511,HEAD=512,NODE=16,LEAF=65535;
constexpr U BYTES=HEAD+U(T)*SLOTS*NODE;
constexpr const char* BASE="201601197d43e657333b8ac8343692c3c13cb617b0cab30da380820920e052fc";
constexpr const char* ARCH="22f50bf40f7dfd7e663ae961e2dc3dbcfb0b6742aee72fb94882fb78a0fdb3b1";
constexpr const char* SCHEMA="517468e03c22622aeb7539cdec6d6e4a36b4ce15254e67abc2008e9c01c60e00";
constexpr const char* PLAN="51b975b9c89b56b0b15cb2c0fd3133466d95f1e3bf75fd3c23bd248002b9730d";
void need(bool b,const char*s){if(!b)throw std::runtime_error(s);}
U get(const unsigned char*p,unsigned n){U x=0;for(unsigned k=0;k<n;++k)x|=U(p[k])<<(8*k);return x;}
// Predict-only fixed-width reads. Constructor already rejected non-little-endian hosts.
// memcpy is valid for unaligned byte storage and creates no typed-alias access.
inline std::uint16_t load16(const unsigned char*p){std::uint16_t v;std::memcpy(&v,p,sizeof(v));return v;}
inline U load64(const unsigned char*p){U v;std::memcpy(&v,p,sizeof(v));return v;}
I integer(U b){I x;std::memcpy(&x,&b,8);return x;}
double real(U b){double x;std::memcpy(&x,&b,8);return x;}
bool digest(const std::string&s){return s.size()==64&&s.find_first_not_of("0123456789abcdef")==s.npos;}
std::string hex(const unsigned char*p,unsigned n){const char*d="0123456789abcdef";std::string s;for(unsigned k=0;k<n;++k){s+=d[p[k]>>4];s+=d[p[k]&15];}return s;}
std::string read(const std::filesystem::path&p,std::uintmax_t cap){auto n=std::filesystem::file_size(p);need(n<=cap,"small singlefit receipt extent");std::string s(n,'\0');std::ifstream f(p,std::ios::binary);f.read(s.data(),std::streamsize(s.size()));need(bool(f)&&f.peek()==std::char_traits<char>::eof(),"complete singlefit receipt");return s;}
}
struct Model::Impl {
    std::vector<unsigned char> image;std::string model_sha,receipt_hash;
    const unsigned char* node(unsigned t,unsigned p)const{return image.data()+HEAD+(std::size_t(t)*SLOTS+p)*NODE;}
    void walk(unsigned t,unsigned p,unsigned depth,std::array<bool,SLOTS>&seen){
        need(p<SLOTS&&!seen[p],"loaded tree extent/cycle");seen[p]=true;const auto*q=node(t,p);const auto f=get(q+8,2);
        if(f==LEAF){need(std::isfinite(real(get(q,8))),"finite leaf payload");return;}
        need(f<F&&depth<D,"loaded internal feature/depth");walk(t,p*2+1,depth+1,seen);walk(t,p*2+2,depth+1,seen);
    }
    Impl(const std::filesystem::path&receipt,const std::string&expected){
        static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559,"binary64");
        std::uint16_t little=1;need(*reinterpret_cast<unsigned char*>(&little)==1&&std::fegetround()==FE_TONEAREST,"little endian/FE_TONEAREST");
        need(expected==pair45_identity::RECEIPT_SHA,"bound45 singlefit receipt identity");
        need(digest(expected),"explicit singlefit receipt SHA required");const auto text=read(receipt,1U<<20);
        receipt_hash=pango::sha256_hex(pango::sha256_bytes(text.data(),text.size()));need(receipt_hash==expected,"singlefit receipt SHA");
        const auto m=minijson::Parser(text).parse();
        need(m.at("complete").as_bool()&&m.at("fold").as_integer()==0&&m.at("train_rows").as_integer()==33819,"one all33819 singlefit model; CV folds rejected by denominator");
        need(m.at("schema").as_string()=="vertical_pair45_model_frozen_v2"&&m.at("all_trees_retained").as_bool()&&!m.at("heldout_features_read").as_bool(),"frozen VerticalPair45 singlefit receipt contract");
        need(m.at("baseline_core_sha256").as_string()==BASE&&m.at("architecture_bundle_sha256").as_string()==ARCH&&m.at("schema_sha256").as_string()==SCHEMA&&m.at("protocol_sha256").as_string()==PLAN,"frozen feature/base/arch/recipe identity");
        auto path=std::filesystem::path(m.at("model").at("path").as_string());if(path.is_relative())path=receipt.parent_path()/path;
        model_sha=m.at("model").at("sha256").as_string();need(digest(model_sha)&&m.at("model").at("bytes").as_integer()==I(BYTES)&&std::filesystem::file_size(path)==BYTES,"model reference/extent");
        need(model_sha==pair45_identity::MODEL_SHA&&m.at("source_sha256").as_string()==pair45_identity::LEARNER_SHA,"bound45 full model/learner identity");
        image.resize(BYTES);std::ifstream f(path,std::ios::binary);f.read(reinterpret_cast<char*>(image.data()),std::streamsize(image.size()));need(bool(f)&&f.peek()==std::char_traits<char>::eof(),"complete model EOF");
        need(pango::sha256_hex(pango::sha256_bytes(image.data(),image.size()))==model_sha,"fixed complete model SHA");
        need(std::memcmp(image.data(),"SRBVP045",8)==0,"model magic");
        for(const auto&v:std::vector<std::pair<unsigned,U>>{{8,4503},{12,HEAD},{16,F},{20,T},{24,D},{28,SLOTS},{32,NODE},{36,7},{56,0},{60,0}})need(get(image.data()+v.first,4)==v.second,"model header scalar/fold0");
        need(get(image.data()+40,8)==U(T)*SLOTS*NODE&&get(image.data()+48,8)==33819,"singlefit denominator/payload");
        const auto match=[&](unsigned at,const std::string&v){need(digest(v)&&hex(image.data()+at,32)==v,"embedded model identity");};
        match(64,BASE);match(96,ARCH);match(128,SCHEMA);match(160,PLAN);match(192,m.at("split_sha256").as_string());
        match(224,m.at("bin_manifest").at("sha256").as_string());match(288,m.at("source_sha256").as_string());match(320,m.at("compiler_flags_identity_sha256").as_string());
        match(256,pango::sha256_hex(pango::sha256_bytes(image.data()+HEAD,image.size()-HEAD)));
        for(unsigned k=352;k<HEAD;++k)need(image[k]==0,"header reserved zero");
        for(unsigned t=0;t<T;++t){std::array<bool,SLOTS>seen{};walk(t,0,0,seen);for(unsigned p=0;p<SLOTS;++p){const auto*q=node(t,p);for(unsigned k=10;k<NODE;++k)need(q[k]==0,"node reserved zero");if(!seen[p])need(get(q,8)==0&&get(q+8,2)==LEAF,"canonical unused positive zero leaf");}}
    }
    double predict(const Feature&x)const{
        static_assert(T%4==0,"four-tree groups cover the complete forest");
        // One scalar transition, identical to the parent traversal. A terminal
        // lane is never visited again, including for trees whose root is a leaf.
        const auto step=[&](unsigned tree,unsigned& p,double& leaf){
            const auto*q=node(tree,p);const unsigned feature=unsigned(load16(q+8));
            if(feature==LEAF){leaf=real(load64(q));return true;}
            const I threshold=integer(load64(q));const bool right=x[feature]>threshold;
            p=(p<<1)+(right?2:1);return false;
        };
        double sum=0;
        for(unsigned t=0;t<T;t+=4){
            unsigned p0=0,p1=0,p2=0,p3=0;
            double leaf0=0,leaf1=0,leaf2=0,leaf3=0;
            bool done0=false,done1=false,done2=false,done3=false;
            while(!(done0&&done1&&done2&&done3)){
                if(!done0)done0=step(t,p0,leaf0);
                if(!done1)done1=step(t+1,p1,leaf1);
                if(!done2)done2=step(t+2,p2,leaf2);
                if(!done3)done3=step(t+3,p3,leaf3);
            }
            // Exactly the parent's t0..t255 binary64 addition sequence.
            // Do not form a group subtotal or four independent accumulators.
            sum=sum+leaf0;
            sum=sum+leaf1;
            sum=sum+leaf2;
            sum=sum+leaf3;
        }
        need(std::isfinite(sum),"finite loaded delta");return sum;
    }
};
Model::Model(const std::filesystem::path&p,const std::string&s):p_(std::make_unique<Impl>(p,s)){}
Model::~Model()=default;
Prediction Model::infer(const Feature&x,I lower)const{
    need(x[0]>=0&&x[0]<4294967295LL&&x[12]>=1&&x[12]<=4,"gate/P/cutcount extent");
    const I L=x[12]==1?x[0]+x[7]:x[0]+x[42];need((x[12]!=1||x[6]==1)&&L==lower&&L>=x[1],"same VerticalPair45 C/multi floor");
    Prediction result;result.delta=p_->predict(x);const double plus=static_cast<double>(x[0])+result.delta;const double adjusted=plus+0.5;
    need(std::isfinite(adjusted)&&adjusted>=-0x1p63&&adjusted<0x1p63,"independent raw integer range");
    const double rounded=std::floor(adjusted);result.raw=static_cast<I>(rounded);const I projected=result.raw<lower?lower:result.raw;
    need(projected>=0&&projected<4294967295LL,"finite output representation");result.delay=std::uint32_t(projected);return result;
}
const std::string&Model::sha()const{return p_->model_sha;}
const std::string&Model::receipt_sha()const{return p_->receipt_hash;}
std::uint64_t Model::bytes()const{return p_->image.capacity();}
}}
