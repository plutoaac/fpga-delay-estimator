#pragma once
// Frozen v14 model identities, not mutable MANIFEST-supplied expectations.
#include "sha256.hpp"
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace pango::c100identity {
inline constexpr std::uint64_t far_bytes = 243146576;
inline constexpr std::uint64_t far_fnv64x3 = 12824348140091994604ULL;  // Checked by the far loader.
inline constexpr std::uint64_t block_bytes = 12824;
inline constexpr const char* block_sha256 = "174a2366ecc025335100b52e4f243c63c18dbbf1961b2e9d19898ce04141aa1d";
inline void verify_model_file(const std::filesystem::path& path, std::uint64_t bytes,
                              const char* expected, const char* model) {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error) throw std::runtime_error(std::string("C100 ") + model + " asset open: " + path.string());
    if (size != bytes) throw std::runtime_error(std::string("C100 ") + model + " asset size: " + path.string());
    if (sha256_hex(sha256_file(path)) != expected)
        throw std::runtime_error(std::string("C100 ") + model + " asset SHA-256 mismatch: " + path.string());
}
inline void verify_models(const char* path) {
    if (!path) throw std::runtime_error("C100 far asset path missing");
    const std::filesystem::path far(path);
    std::error_code error;
    const auto size = std::filesystem::file_size(far, error);
    if (error || size != far_bytes) throw std::runtime_error("C100 far asset size: " + far.string());
    verify_model_file(far.parent_path()/"block.bin", block_bytes, block_sha256, "block");
}
}
