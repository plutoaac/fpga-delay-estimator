#pragma once

#include "pango_graph.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace pango {

struct SupervisedCorrection {
    bool applicable = false;
    bool capped = false;
    std::int32_t correction = 0;
};

// A compact, deterministic residual lookup learned offline from the public
// Golden data.  The model never replaces the architecture-derived estimator:
// it can only add a bounded integer correction on requests whose Line Gap
// semantics are known to agree between the public and corrected definitions.
class SupervisedResidualModel {
  public:
    SupervisedResidualModel(const std::filesystem::path& path,
                            const Architecture& architecture,
                            const std::filesystem::path& arch_directory,
                            const std::filesystem::path& profile_path);

    [[nodiscard]] SupervisedCorrection predict(const Architecture& architecture,
                                               std::uint32_t source,
                                               std::uint32_t target) const;
    [[nodiscard]] std::size_t memory_bytes() const;
    [[nodiscard]] std::int32_t correction_cap() const {
        return correction_cap_;
    }

  private:
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::uint32_t port_count_ = 0;
    std::uint32_t region_count_ = 0;
    std::uint32_t y_band_size_ = 0;
    std::uint32_t y_band_count_ = 0;
    std::uint32_t distance_band_count_ = 0;
    std::int32_t correction_cap_ = 0;
    std::vector<std::int16_t> x_cuts_;
    std::vector<std::int16_t> pair_correction_;
    std::vector<std::int16_t> pair_quadrant_correction_;
    std::vector<std::int16_t> distance_band_correction_;
    std::vector<std::int16_t> region_pair_correction_;
    std::vector<std::uint64_t> signature_keys_;
    std::vector<std::int16_t> signature_correction_;
};

} // namespace pango
