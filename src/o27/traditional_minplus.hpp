#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace pango {

class Architecture;
struct PreparedQuery;

#ifdef PANGO_PERIODIC_CORE_DIAGNOSTICS
// Research-only access to the architecture-derived top-8 min-plus core.  The
// returned delay intentionally excludes source Net and absolute Line Gap
// contributions, so translations in (dx,dy) can be compared directly.
struct PeriodicCoreDiagnostics {
    std::uint32_t delay = 0xffffffffU;
    std::uint16_t source_class = 0xffffU;
    std::uint16_t target_class = 0xffffU;
};
#endif

#ifdef PANGO_ROUTE_TEMPLATE_DIAGNOSTICS
// Research-only comparison of the existing relative split enumeration with
// fixed-architecture, target-conditioned route templates.  None of these
// fields is consulted by the production prediction path.
struct RouteTemplateDiagnostics {
    std::uint32_t current_delay = 0xffffffffU;
    std::uint32_t two_turn_delay = 0xffffffffU;
    std::uint32_t compact_delay = 0xffffffffU;
    std::uint32_t structural_delay = 0xffffffffU;
    std::uint32_t template_delay = 0xffffffffU;
    std::uint32_t block_full_delay = 0xffffffffU;
    // Compact {1,4,12,mid} plus selected missing probe families.  Index order:
    // +2, +8, +16, +24, +32, +{2,8}, +{2,8,16}, +{2,8,16,24}.
    std::array<std::uint32_t, 8> augmented_delays{
        0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU,
        0xffffffffU, 0xffffffffU, 0xffffffffU, 0xffffffffU};
    std::array<std::uint16_t, 8> augmented_candidate_counts{};
    std::uint16_t current_candidate_count = 0;
    std::uint16_t compact_candidate_count = 0;
    std::uint16_t structural_candidate_count = 0;
    std::uint16_t template_candidate_count = 0;
    std::uint16_t block_full_candidate_count = 0;
    std::int16_t structural_winner_coordinate = -1;
    std::int16_t template_winner_coordinate = -1;
    // 0 = a two-turn route, 1 = H-V-H with an x waypoint,
    // 2 = V-H-V with a y waypoint.
    std::uint8_t structural_winner_axis = 0;
    std::uint8_t template_winner_axis = 0;
};
#endif

// Architecture-only limited-bend distance oracle. It uses min-plus dynamic
// programming over the 208 contracted routing states and never reads labeled
// delay examples.
enum class MinPlusBuild : std::uint8_t { Full, MappingOnly };

class TraditionalMinPlus {
  public:
    TraditionalMinPlus(const Architecture& architecture,
                       const std::vector<std::uint16_t>& source_ports,
                       const std::vector<std::uint16_t>& target_ports,
                       std::size_t top_k = 8,
                       MinPlusBuild build = MinPlusBuild::Full);
    ~TraditionalMinPlus();

    TraditionalMinPlus(TraditionalMinPlus&&) noexcept;
    TraditionalMinPlus& operator=(TraditionalMinPlus&&) noexcept;
    TraditionalMinPlus(const TraditionalMinPlus&) = delete;
    TraditionalMinPlus& operator=(const TraditionalMinPlus&) = delete;

    [[nodiscard]] std::uint32_t predict(std::uint32_t source,
                                        std::uint32_t target) const;
    // Reuse query-local endpoint/coordinate/Net features prepared by the
    // caller. This avoids reconstructing the same features for Profile and
    // min-plus on every query requiring this path.
    [[nodiscard]] std::uint32_t predict_prepared(
        const PreparedQuery& query) const;
    // Exact same restricted-path minimum, but only if strictly below ceiling.
    // INF means no candidate below the ceiling, NOT necessarily unreachable.
    [[nodiscard]] std::uint32_t predict_below_prepared(
        const PreparedQuery& query, std::uint32_t ceiling) const;
    // Legal HV/VH subset only; can be higher than the full restricted minimum.
    [[nodiscard]] std::uint32_t predict_two_turn_below_prepared(
        const PreparedQuery& query, std::uint32_t ceiling) const;
    // Adds a small set of non-monotone overshoot/backtrack paths. Intended only
    // after predict() reports no limited-bend path.
    [[nodiscard]] std::uint32_t predict_relaxed(std::uint32_t source,
                                                std::uint32_t target) const;
    [[nodiscard]] std::uint32_t predict_relaxed_prepared(
        const PreparedQuery& query) const;
    // Additional H-V-H-V / V-H-V-H candidates for low-confidence queries.
    // The ordinary two-turn result should still be included by the caller.
    [[nodiscard]] std::uint32_t predict_three_turn_candidates(
        std::uint32_t source,
        std::uint32_t target) const;
#ifdef PANGO_ROUTE_TEMPLATE_DIAGNOSTICS
    // Offline diagnostic used by route_template_pilot.  This API is absent
    // from the production estimator build.
    [[nodiscard]] RouteTemplateDiagnostics diagnose_route_templates(
        const PreparedQuery& query) const;
#endif
#ifdef PANGO_PERIODIC_CORE_DIAGNOSTICS
    [[nodiscard]] PeriodicCoreDiagnostics diagnose_periodic_core(
        const PreparedQuery& query,
        int dx_adjust = 0,
        int dy_adjust = 0) const;
    [[nodiscard]] std::uint32_t diagnose_periodic_core_by_class(
        std::size_t source_class,
        std::size_t target_class,
        int dx,
        int dy) const;
#endif
    [[nodiscard]] std::size_t memory_bytes() const;
    [[nodiscard]] bool has_compute_tables() const;
    [[nodiscard]] std::size_t source_class_count() const;
    [[nodiscard]] std::size_t target_class_count() const;
    [[nodiscard]] std::int16_t source_class_for_port(
        std::uint16_t port) const;
    [[nodiscard]] std::int16_t target_class_for_port(
        std::uint16_t port) const;
    [[nodiscard]] std::uint16_t source_slot_for_class(
        std::size_t source_class) const;
    [[nodiscard]] std::uint16_t target_port_for_class(
        std::size_t target_class) const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pango
