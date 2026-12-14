#pragma once
// R146 consumes the immutable, fully certified R143 asset without rebuilding it.
// Proof-chain references and source binding live in research/R146.
#include <cstddef>
namespace pango::c100mandatoryidentity {
inline constexpr const char* model_sha256 = "d946ebb9c44c7bbe11769bbf1317fdcc5b1715047aaca16dc2b60b778c1abad6";
inline constexpr const char* header_sha256 = "b7308bd6affb5e8af7d90207624614eb06a47b5e8ac755750754695e95cb5c86";
inline constexpr const char* architecture_bundle_sha256 = "386c710e62706a2f138de24b92e62d7089b3818672de9bb33f86fcc9ffacb407";
inline constexpr const char* ports_sha256 = "0920bbb7a77f496bc020434977b1ce26098e61a89d7b30d1a3053d459860b96b";
inline constexpr std::size_t model_bytes = 27908720;
inline constexpr std::size_t retained_limit = 32U * 1024U * 1024U;
inline constexpr std::size_t load_scratch_bound = 2U * 1024U * 1024U;
} // namespace pango::c100mandatoryidentity
