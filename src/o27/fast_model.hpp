#pragma once

#include "pango_graph.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace pango {

class FastModel {
  public:
    FastModel(const std::filesystem::path& path, const Architecture& architecture);

    [[nodiscard]] std::uint32_t predict(const Architecture& architecture,
                                        std::uint32_t source,
                                        std::uint32_t target) const;

  private:
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t port_count_ = 0;
    std::vector<double> coefficients_;
    std::vector<float> source_bias_;
    std::vector<float> target_bias_;
    std::vector<float> pair_bias_;
    std::vector<float> delta_bias_;
    bool hierarchical_ = false;
    bool compact_hierarchical_ = false;
    std::uint32_t region_count_ = 0;
    std::uint32_t y_band_size_ = 0;
    std::uint32_t y_band_count_ = 0;
    std::uint32_t distance_band_count_ = 0;
    std::vector<std::int16_t> x_cuts_;
    std::vector<std::int16_t> source_compact_index_;
    std::vector<std::int16_t> target_compact_index_;
    std::uint32_t compact_source_count_ = 0;
    std::uint32_t compact_target_count_ = 0;
    std::vector<float> pair_quadrant_bias_;
    std::vector<float> source_quadrant_band_bias_;
    std::vector<float> source_region_bias_;
    std::vector<float> region_pair_bias_;
    std::vector<float> target_quadrant_band_bias_;
    std::vector<std::uint64_t> signature_keys_;
    std::vector<float> source_gap_signature_bias_;
};

} // namespace pango
