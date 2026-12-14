#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace pango {

// Architecture-only O(1) approximation of the full limited-bend min-plus
// core.  Each key stores a center anchor and two period slopes.  Entries which
// cannot be represented exactly in the compact encoding are marked for the
// caller to fall back to TraditionalMinPlus.
class PeriodicCoreOracle {
  public:
    struct PreparedLookup {
        static constexpr std::uint32_t kInvalidIndex = 0xffffffffU;
        std::uint32_t entry_index = kInvalidIndex;
        std::int16_t x_periods_from_anchor = 0;
        std::int16_t y_periods_from_anchor = 0;

        [[nodiscard]] bool valid() const {
            return entry_index != kInvalidIndex;
        }
    };

    // Payload fields already fetched while resolving a direct lookup.  The
    // bias overlay consumes these fields without touching the
    // large PC2 array a second time.
    struct Prediction {
        std::uint32_t delay = 0xffffffffU;
        std::uint16_t anchor = 0xffffU;
        std::int8_t x_correction = 0;
        std::int8_t y_correction = 0;
    };

    static constexpr int kXPeriod = 20;
    static constexpr int kYPeriod = 12;
    static constexpr int kAnchorQx = 2;
    static constexpr int kAnchorQy = 20;
    static constexpr std::uint16_t kFallbackAnchor = 0xffffU;

    PeriodicCoreOracle() = default;
    PeriodicCoreOracle(const std::filesystem::path& path,
                       const std::filesystem::path& arch_directory);

    [[nodiscard]] std::uint32_t predict(std::size_t source_class,
                                        std::size_t target_class,
                                        int dx,
                                        int dy) const;
    // Split address generation from payload decoding so a small online ring
    // can compute each div/mod once, prefetch, and later consume the entry.
    [[nodiscard]] PreparedLookup prepare(std::size_t source_class,
                                         std::size_t target_class,
                                         int dx,
                                         int dy) const;
    [[nodiscard]] std::uint32_t predict(const PreparedLookup& lookup) const;
    [[nodiscard]] Prediction predict_with_payload(
        const PreparedLookup& lookup) const;
    void prefetch(const PreparedLookup& lookup) const;
    void prefetch(std::size_t source_class,
                  std::size_t target_class,
                  int dx,
                  int dy) const;
    [[nodiscard]] std::size_t memory_bytes() const;
    [[nodiscard]] std::size_t source_class_count() const {
        return source_classes_;
    }
    [[nodiscard]] std::size_t target_class_count() const {
        return target_classes_;
    }
    // Digest stored in the PANGOPC2 header and verified against the loaded
    // entries. Architecture-specific overlays can bind to the exact payload
    // without rescanning the 396 MiB file.
    [[nodiscard]] const std::array<std::uint8_t, 32>& payload_sha256() const {
        return payload_sha256_;
    }
    [[nodiscard]] std::uint16_t source_slot_for_class(
        std::size_t source_class) const;
    [[nodiscard]] std::uint16_t target_port_for_class(
        std::size_t target_class) const;

    static std::uint32_t pack_entry(std::uint16_t anchor,
                                    std::int8_t x_correction,
                                    std::int8_t y_correction);
    static void write(const std::filesystem::path& path,
                      const std::filesystem::path& arch_directory,
                      const std::vector<std::uint16_t>& source_slots,
                      const std::vector<std::uint16_t>& target_ports,
                      const std::vector<std::uint32_t>& entries);

  private:
    [[nodiscard]] std::size_t index(std::size_t source_class,
                                    std::size_t target_class,
                                    int quadrant,
                                    int rx,
                                    int ry) const;

    std::size_t source_classes_ = 0;
    std::size_t target_classes_ = 0;
    std::vector<std::uint16_t> source_slots_;
    std::vector<std::uint16_t> target_ports_;
    std::vector<std::uint32_t> entries_;
    std::array<std::uint8_t, 32> payload_sha256_{};
};

} // namespace pango
