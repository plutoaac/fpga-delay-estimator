#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
namespace pango { namespace unified47 {
using I=std::int64_t;using Feature=std::array<I,47>;
static_assert(sizeof(Feature)==376,"frozen UnifiedPhysicalJog2MM47 wire stride");
struct Prediction {double delta=0;I raw=0;std::uint32_t delay=0;};
class Model {
    struct Impl;std::unique_ptr<Impl> p_;
public:
    // One complete all33819 singlefit receipt; ABI fold0 is identity, never routing.
    Model(const std::filesystem::path& receipt,const std::string& receipt_sha);
    ~Model();Model(const Model&)=delete;Model&operator=(const Model&)=delete;
    Prediction infer(const Feature&x,I lower)const;
    const std::string& sha()const;
    const std::string& receipt_sha()const;
    std::uint64_t bytes()const;
};
}}
