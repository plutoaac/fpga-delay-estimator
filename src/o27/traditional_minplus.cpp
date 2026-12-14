#include "traditional_minplus.hpp"

#include "pango_graph.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#ifndef P13_TRIPLE_KERNEL
#define P13_TRIPLE_KERNEL 1
#endif
#ifndef P14_PREDECODE_KIND
#define P14_PREDECODE_KIND 0
#endif
#ifdef P13_PROFILE
#include <iostream>
#define P13STAT(field, value) (triple_stats.field += (value))
#else
#define P13STAT(field, value) ((void)0)
#endif

#ifndef PANGO_JOIN_KERNEL
#define PANGO_JOIN_KERNEL 6
#endif
#if PANGO_JOIN_KERNEL >= 5 && defined(__SSE2__)
#include <emmintrin.h>
#endif
#ifdef PANGO_JOIN_PROFILE
#include <iostream>
#define P12_COUNT(field, value) (join_stats.field += (value))
#else
#define P12_COUNT(field, value) ((void)0)
#endif

namespace pango {
namespace {

constexpr std::uint16_t kInf16 = std::numeric_limits<std::uint16_t>::max();

struct JoinSpan { std::uint16_t left=0,right=0,count=0; };

#if PANGO_JOIN_KERNEL == 6
std::uint32_t exact_span_min(const std::uint16_t* left,const std::uint16_t* right,
                            const std::vector<JoinSpan>& spans) {
    std::uint32_t result=kInfiniteDelay;
#if defined(__SSE2__)
    const auto zero=_mm_setzero_si128(),inf16=_mm_set1_epi16(-1),inf32=_mm_set1_epi32(0x7fffffff);
    auto low_best=inf32,high_best=inf32;
    const auto minimum=[](__m128i a,__m128i b) {
        const auto take_b=_mm_cmpgt_epi32(a,b);
        return _mm_or_si128(_mm_and_si128(take_b,b),_mm_andnot_si128(take_b,a));
    };
#endif
    for(const auto& span:spans) {
        std::size_t e=0;const auto* l=left+span.left;const auto* r=right+span.right;
#if defined(__SSE2__)
        for(;e+8<=span.count;e+=8) {
            const auto a=_mm_loadu_si128(reinterpret_cast<const __m128i*>(l+e));
            const auto b=_mm_loadu_si128(reinterpret_cast<const __m128i*>(r+e));
            const auto invalid=_mm_or_si128(_mm_cmpeq_epi16(a,inf16),_mm_cmpeq_epi16(b,inf16));
            const auto lo_mask=_mm_unpacklo_epi16(invalid,invalid),hi_mask=_mm_unpackhi_epi16(invalid,invalid);
            const auto lo_sum=_mm_add_epi32(_mm_unpacklo_epi16(a,zero),_mm_unpacklo_epi16(b,zero));
            const auto hi_sum=_mm_add_epi32(_mm_unpackhi_epi16(a,zero),_mm_unpackhi_epi16(b,zero));
            low_best=minimum(low_best,_mm_or_si128(_mm_andnot_si128(lo_mask,lo_sum),_mm_and_si128(lo_mask,inf32)));
            high_best=minimum(high_best,_mm_or_si128(_mm_andnot_si128(hi_mask,hi_sum),_mm_and_si128(hi_mask,inf32)));
        }
#endif
        for(;e<span.count;++e)
            if(l[e]!=kInf16 && r[e]!=kInf16)result=std::min(result,static_cast<std::uint32_t>(l[e])+r[e]);
    }
#if defined(__SSE2__)
    alignas(16) std::uint32_t lanes[4];_mm_storeu_si128(reinterpret_cast<__m128i*>(lanes),minimum(low_best,high_best));
    for(const auto value:lanes)if(value!=0x7fffffffU)result=std::min(result,value);
#endif
    return result;
}

#endif

#if PANGO_JOIN_KERNEL == 5
// Costs are uint16, but their sum is evaluated in uint32 without saturation.
// 2*65534 < INT32_MAX, so SSE2 signed min selection is exact with INT32_MAX
// reserved as the invalid-lane sentinel. Non-SSE2 builds use the scalar path.
std::uint32_t exact_packed_min(const std::uint16_t* left,
                              const std::uint16_t* right,std::size_t count) {
    std::uint32_t result=kInfiniteDelay;std::size_t e=0;
#if defined(__SSE2__)
    const auto zero=_mm_setzero_si128();const auto inf16=_mm_set1_epi16(-1);
    const auto inf32=_mm_set1_epi32(0x7fffffff);
    auto low_best=inf32,high_best=inf32;
    const auto minimum=[](__m128i a,__m128i b) {
        const auto take_b=_mm_cmpgt_epi32(a,b);
        return _mm_or_si128(_mm_and_si128(take_b,b),_mm_andnot_si128(take_b,a));
    };
    for (;e+8<=count;e+=8) {
        const auto a=_mm_loadu_si128(reinterpret_cast<const __m128i*>(left+e));
        const auto b=_mm_loadu_si128(reinterpret_cast<const __m128i*>(right+e));
        const auto invalid=_mm_or_si128(_mm_cmpeq_epi16(a,inf16),_mm_cmpeq_epi16(b,inf16));
        const auto lo_mask=_mm_unpacklo_epi16(invalid,invalid),hi_mask=_mm_unpackhi_epi16(invalid,invalid);
        const auto lo_sum=_mm_add_epi32(_mm_unpacklo_epi16(a,zero),_mm_unpacklo_epi16(b,zero));
        const auto hi_sum=_mm_add_epi32(_mm_unpackhi_epi16(a,zero),_mm_unpackhi_epi16(b,zero));
        const auto lo=_mm_or_si128(_mm_andnot_si128(lo_mask,lo_sum),_mm_and_si128(lo_mask,inf32));
        const auto hi=_mm_or_si128(_mm_andnot_si128(hi_mask,hi_sum),_mm_and_si128(hi_mask,inf32));
        low_best=minimum(low_best,lo);high_best=minimum(high_best,hi);
    }
    const auto both=minimum(low_best,high_best);
    alignas(16) std::uint32_t lanes[4];_mm_storeu_si128(reinterpret_cast<__m128i*>(lanes),both);
    const auto value=std::min(std::min(lanes[0],lanes[1]),std::min(lanes[2],lanes[3]));
    if(value!=0x7fffffffU)result=value;
#endif
    for (;e<count;++e)
        if(left[e]!=kInf16 && right[e]!=kInf16)
            result=std::min(result,static_cast<std::uint32_t>(left[e])+right[e]);
    return result;
}
#endif

enum Direction : std::uint8_t { East = 0, West = 1, North = 2, South = 3 };

struct MacroEdge {
    std::uint16_t source_slot;
    std::uint16_t target_slot;
    std::uint16_t length;
    std::uint16_t delay;
};

Direction direction_of(const NetRule& rule) {
    if (rule.delta_x > 0) return East;
    if (rule.delta_x < 0) return West;
    if (rule.delta_y > 0) return North;
    return South;
}

Direction opposite(Direction direction) {
    switch (direction) {
    case East: return West;
    case West: return East;
    case North: return South;
    case South: return North;
    }
    throw std::logic_error("invalid direction");
}

std::size_t maximum_for(Direction direction, const Architecture& arch) {
    return direction == East || direction == West ? arch.width() - 1
                                                   : arch.height() - 1;
}

std::array<std::vector<MacroEdge>, 4>
build_macro_edges(const Architecture& arch) {
    std::array<std::vector<MacroEdge>, 4> result;
    for (std::uint16_t source_port = 0;
         source_port < arch.port_count(); ++source_port) {
        const std::uint32_t source_state =
            arch.search_state_index(arch.node_from(0, source_port));
        if (source_state == kInvalidNode) continue;
        const auto source_slot = static_cast<std::uint16_t>(
            source_state % arch.search_state_port_count());
        for (const Arc& arc : arch.arcs_from(source_port)) {
            const NetRule* rule = arch.net_from(arc.target_port);
            if (rule == nullptr) continue;
            const std::uint32_t target_state =
                arch.search_state_index(arch.node_from(0, rule->target_port));
            if (target_state == kInvalidNode) continue;
            const auto target_slot = static_cast<std::uint16_t>(
                target_state % arch.search_state_port_count());
            const std::uint16_t length = static_cast<std::uint16_t>(
                std::abs(rule->delta_x != 0 ? rule->delta_x : rule->delta_y));
            result[direction_of(*rule)].push_back(
                {source_slot, target_slot, length, arc.delay});
        }
    }
    return result;
}

std::vector<std::uint16_t> direction_destinations(
    const std::vector<MacroEdge>& edges) {
    std::vector<std::uint16_t> result;
    result.reserve(edges.size());
    for (const MacroEdge& edge : edges) result.push_back(edge.target_slot);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

std::vector<std::uint16_t> direction_sources(
    const std::vector<MacroEdge>& edges) {
    std::vector<std::uint16_t> result;
    result.reserve(edges.size());
    for (const MacroEdge& edge : edges) result.push_back(edge.source_slot);
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

std::vector<std::uint16_t> one_dimensional_distances(
    std::size_t maximum,
    std::size_t slots,
    std::uint16_t source_slot,
    const std::vector<MacroEdge>& edges) {
    std::vector<std::uint16_t> distance((maximum + 1) * slots, kInf16);
    distance[source_slot] = 0;
    for (std::size_t displacement = 0; displacement <= maximum; ++displacement) {
        const std::size_t base = displacement * slots;
        for (const MacroEdge& edge : edges) {
            if (displacement + edge.length > maximum) continue;
            const std::uint16_t current = distance[base + edge.source_slot];
            if (current == kInf16) continue;
            const std::uint32_t candidate =
                static_cast<std::uint32_t>(current) + edge.delay;
            std::uint16_t& target = distance[
                (displacement + edge.length) * slots + edge.target_slot];
            if (candidate < kInf16 && candidate < target) {
                target = static_cast<std::uint16_t>(candidate);
            }
        }
    }
    return distance;
}

struct TransitionTable {
    std::size_t maximum = 0;
    std::size_t global_slots = 0;
    std::size_t start_count = 0;
    std::size_t top_k = 0;
    std::vector<std::uint16_t> start_slots;
    std::vector<std::uint16_t> end_slots;
    std::vector<std::int16_t> start_lookup;
    std::vector<std::int16_t> end_lookup;
    // Pack the ranked end index and its exact delay in one cache-friendly load.
    // Low 16 bits: compact end index. High 16 bits: delay.
    std::vector<std::uint32_t> ranked_end_entries;
    std::vector<std::uint16_t> minimum_values;

    std::uint32_t ranked_end_entry_compact(std::size_t distance,
                                           std::size_t start_compact,
                                           std::size_t rank) const {
        return ranked_end_entries[(distance * start_count + start_compact) *
                                  top_k + rank];
    }
    std::size_t memory_bytes() const {
        return (start_slots.capacity() + end_slots.capacity() +
                minimum_values.capacity()) *
                   sizeof(std::uint16_t) +
               ranked_end_entries.capacity() * sizeof(std::uint32_t) +
               (start_lookup.capacity() + end_lookup.capacity()) *
                   sizeof(std::int16_t);
    }

};

TransitionTable build_transition_table(std::size_t maximum,
                                       std::size_t slots,
                                       std::size_t top_k,
                                       const std::vector<MacroEdge>& edges) {
    TransitionTable table;
    table.maximum = maximum;
    table.global_slots = slots;
    table.top_k = top_k;
    table.start_slots = direction_sources(edges);
    table.start_count = table.start_slots.size();
    table.end_slots = direction_destinations(edges);
    table.start_lookup.assign(slots, -1);
    for (std::size_t compact = 0; compact < table.start_slots.size(); ++compact) {
        table.start_lookup[table.start_slots[compact]] =
            static_cast<std::int16_t>(compact);
    }
    table.end_lookup.assign(slots, -1);
    for (std::size_t end = 0; end < table.end_slots.size(); ++end) {
        table.end_lookup[table.end_slots[end]] = static_cast<std::int16_t>(end);
    }
    table.minimum_values.assign(maximum + 1, kInf16);
    constexpr std::uint32_t kInfRankedEntry =
        static_cast<std::uint32_t>(kInf16) |
        (static_cast<std::uint32_t>(kInf16) << 16U);
    table.ranked_end_entries.assign(
        (maximum + 1) * table.start_count * top_k, kInfRankedEntry);
    std::vector<std::pair<std::uint16_t, std::uint16_t>> candidates;
    candidates.reserve(table.end_slots.size());
    for (std::size_t compact = 0; compact < table.start_slots.size(); ++compact) {
        const std::size_t start = table.start_slots[compact];
        const auto distance = one_dimensional_distances(
            maximum, slots, static_cast<std::uint16_t>(start), edges);
        for (std::size_t displacement = 0;
             displacement <= maximum; ++displacement) {
            for (std::size_t end = 0; end < table.end_slots.size(); ++end) {
                const std::uint16_t value =
                    distance[displacement * slots + table.end_slots[end]];
                table.minimum_values[displacement] = std::min(
                    table.minimum_values[displacement],
                    value);
            }
            candidates.clear();
            for (std::size_t end = 0; end < table.end_slots.size(); ++end) {
                const std::uint16_t value =
                    distance[displacement * slots + table.end_slots[end]];
                if (value != kInf16) {
                    candidates.emplace_back(value,
                                            static_cast<std::uint16_t>(end));
                }
            }
            std::sort(candidates.begin(), candidates.end());
            for (std::size_t rank = 0;
                 rank < top_k && rank < candidates.size(); ++rank) {
                table.ranked_end_entries[
                    (displacement * table.start_count + compact) * top_k + rank] =
                    static_cast<std::uint32_t>(candidates[rank].second) |
                    (static_cast<std::uint32_t>(candidates[rank].first) << 16U);
            }
        }
    }
    return table;
}

struct SplitList {
    std::array<std::uint16_t, 17> values{};
    std::size_t count = 0;
};

#ifdef PANGO_ROUTE_TEMPLATE_DIAGNOSTICS
struct TemplateSplitList {
    std::array<std::uint16_t, 64> values{};
    std::size_t count = 0;

    void append(std::size_t value, std::size_t total) {
        if (value == 0 || value >= total) return;
        if (count >= values.size()) {
            throw std::logic_error("route template split capacity exceeded");
        }
        values[count++] = static_cast<std::uint16_t>(value);
    }

    void normalize() {
        std::sort(values.begin(), values.begin() + count);
        count = static_cast<std::size_t>(std::unique(
            values.begin(), values.begin() + count) - values.begin());
    }

    [[nodiscard]] bool contains(std::size_t value) const {
        return std::binary_search(values.begin(), values.begin() + count,
                                  static_cast<std::uint16_t>(value));
    }
};

TemplateSplitList as_template_splits(const SplitList& input) {
    TemplateSplitList result;
    for (std::size_t index = 0; index < input.count; ++index) {
        result.values[result.count++] = input.values[index];
    }
    return result;
}

void append_absolute_waypoint(TemplateSplitList& output,
                              int source_coordinate,
                              int target_coordinate,
                              int waypoint_coordinate) {
    const int total = std::abs(target_coordinate - source_coordinate);
    const int sign = target_coordinate < source_coordinate ? -1 : 1;
    const int relative = (waypoint_coordinate - source_coordinate) * sign;
    if (relative > 0 && relative < total) {
        output.append(static_cast<std::size_t>(relative),
                      static_cast<std::size_t>(total));
    }
}

TemplateSplitList union_splits(const TemplateSplitList& first,
                               const TemplateSplitList& second,
                               std::size_t total) {
    TemplateSplitList result;
    for (std::size_t index = 0; index < first.count; ++index) {
        result.append(first.values[index], total);
    }
    for (std::size_t index = 0; index < second.count; ++index) {
        result.append(second.values[index], total);
    }
    result.normalize();
    return result;
}

TemplateSplitList add_probe_families(
    const TemplateSplitList& compact,
    std::size_t total,
    std::initializer_list<std::size_t> probes) {
    TemplateSplitList result = compact;
    for (const std::size_t probe : probes) {
        if (probe < total) {
            result.append(probe, total);
            result.append(total - probe, total);
        }
    }
    result.normalize();
    return result;
}
#endif

SplitList candidate_splits(std::size_t total) {
    constexpr std::array<std::size_t, 8> probes{1, 2, 4, 8, 12, 16, 24, 32};
    SplitList result;
    auto append = [&](std::size_t value) {
        if (value > 0 && value < total) {
            result.values[result.count++] = static_cast<std::uint16_t>(value);
        }
    };
    for (const std::size_t probe : probes) {
        if (probe < total) {
            append(probe);
            append(total - probe);
        }
    }
    if (total > 1) append(total / 2);
    std::sort(result.values.begin(), result.values.begin() + result.count);
    result.count = static_cast<std::size_t>(std::unique(
        result.values.begin(), result.values.begin() + result.count) -
        result.values.begin());
    return result;
}

SplitList sparse_three_turn_splits(std::size_t total) {
    constexpr std::array<std::size_t, 3> probes{1, 4, 12};
    SplitList result;
    auto append = [&](std::size_t value) {
        if (value > 0 && value < total) {
            result.values[result.count++] = static_cast<std::uint16_t>(value);
        }
    };
    for (const std::size_t probe : probes) {
        if (probe < total) {
            append(probe);
            append(total - probe);
        }
    }
    if (total > 1) append(total / 2);
    std::sort(result.values.begin(), result.values.begin() + result.count);
    result.count = static_cast<std::size_t>(std::unique(
        result.values.begin(), result.values.begin() + result.count) -
        result.values.begin());
    return result;
}

} // namespace

struct TraditionalMinPlus::Impl {
    struct AxisTable {
        std::size_t maximum = 0;
        std::size_t global_slots = 0;
        std::size_t from_slot_count = 0;
        std::size_t to_slot_count = 0;
        std::size_t source_count = 0;
        std::size_t target_count = 0;
        std::size_t top_k = 0;
        std::vector<std::uint16_t> from_slots;
        std::vector<std::uint16_t> to_slots;
        std::vector<std::int16_t> from_lookup;
        std::vector<std::int16_t> to_lookup;
        std::vector<std::uint16_t> source_slots;
        std::vector<std::uint16_t> from_sources;
        // Same packed representation as TransitionTable::ranked_end_entries.
        std::vector<std::uint32_t> ranked_from_entries;
        std::vector<std::uint16_t> to_targets;
        std::vector<std::uint16_t> zero_to_targets;
        std::vector<std::uint16_t> minimum_from;
        std::vector<std::uint16_t> minimum_to;

        std::uint16_t from(std::size_t source,
                           std::size_t distance,
                           std::size_t slot) const {
            if (distance == 0) {
                return slot == source_slots[source] ? 0 : kInf16;
            }
            if (slot >= from_lookup.size()) return kInf16;
            const std::int16_t compact = from_lookup[slot];
            if (compact < 0) return kInf16;
            return from_sources[(source * (maximum + 1) + distance) *
                                from_slot_count + static_cast<std::size_t>(compact)];
        }
        std::uint16_t from_compact(std::size_t source,
                                   std::size_t distance,
                                   std::size_t compact) const {
            return from_sources[(source * (maximum + 1) + distance) *
                                from_slot_count + compact];
        }
        std::uint32_t ranked_from_entry(std::size_t source,
                                        std::size_t distance,
                                        std::size_t rank) const {
            return ranked_from_entries[
                (source * (maximum + 1) + distance) * top_k + rank];
        }
        std::uint16_t to(std::size_t target,
                         std::size_t distance,
                         std::size_t slot) const {
            if (distance == 0) {
                return zero_to_targets[target * global_slots + slot];
            }
            if (slot >= to_lookup.size()) return kInf16;
            const std::int16_t compact = to_lookup[slot];
            if (compact < 0) return kInf16;
            return to_targets[(target * (maximum + 1) + distance) *
                              to_slot_count + static_cast<std::size_t>(compact)];
        }
        std::uint16_t to_compact(std::size_t target,
                                 std::size_t distance,
                                 std::size_t compact) const {
            return to_targets[(target * (maximum + 1) + distance) *
                              to_slot_count + compact];
        }
        std::size_t memory_bytes() const {
            return (from_slots.capacity() + to_slots.capacity() + source_slots.capacity() +
                    from_sources.capacity() +
                    to_targets.capacity() + zero_to_targets.capacity() +
                    minimum_from.capacity() + minimum_to.capacity()) *
                       sizeof(std::uint16_t) +
                   ranked_from_entries.capacity() * sizeof(std::uint32_t) +
                   (from_lookup.capacity() + to_lookup.capacity()) *
                       sizeof(std::int16_t);
        }
    };

    struct JoinCertificate {
        std::uint64_t finite = 0;
        std::uint16_t minimum = kInf16;
    };
    struct JoinTable {
        std::size_t maximum = 0, columns = 0;
        std::vector<JoinCertificate> certificates;
        std::vector<std::uint16_t> values;
        std::vector<JoinSpan> spans;
    };
    static constexpr std::size_t kJoinDistance = 96;

    struct PredecodedRanks {
        std::size_t maximum = 0;
        std::vector<std::uint32_t> entries;
    };
    // INF terminates a ranked row; Unmapped skips only this finite candidate.
    static constexpr std::uint16_t kUnmappedRank = kInf16 - 1U;

    static std::uint32_t decode_rank(std::uint32_t entry,
                                    const std::vector<std::int16_t>& mapping) {
        const auto end = static_cast<std::uint16_t>(entry);
        if (end == kInf16) return entry;
        const auto next = mapping.at(end);
        return (entry & 0xffff0000U) |
            (next < 0 ? kUnmappedRank : static_cast<std::uint16_t>(next));
    }

    void build_predecoded_ranks() {
#if P14_PREDECODE_KIND > 0
        for (std::size_t f=0;f<4;++f) for(std::size_t n=0;n<4;++n) {
            if ((f<2)==(n<2)) continue;
            const auto& mapping=end_to_start[f][n];
            const auto& transition=transitions[f];
            auto& center=decoded_middle[f][n];
            center.maximum=std::min<std::size_t>(transition.maximum,96U);
            const auto count=(center.maximum+1)*transition.start_count*top_k;
            center.entries.reserve(count);
            for(std::size_t i=0;i<count;++i)
                center.entries.push_back(decode_rank(transition.ranked_end_entries[i],mapping));
#if P14_PREDECODE_KIND >= 2
            const auto& axis=axes[f];auto& first=decoded_first[f][n];
            first.maximum=std::min<std::size_t>(axis.maximum,96U);
            first.entries.reserve(source_slots.size()*(first.maximum+1)*top_k);
            for(std::size_t s=0;s<source_slots.size();++s)
                for(std::size_t d=0;d<=first.maximum;++d)
                    for(std::size_t rank=0;rank<top_k;++rank)
                        first.entries.push_back(decode_rank(
                            axis.ranked_from_entries[(s*(axis.maximum+1)+d)*top_k+rank],mapping));
#endif
        }
#endif
    }

    Impl(const Architecture& architecture,
         const std::vector<std::uint16_t>& requested_sources,
         const std::vector<std::uint16_t>& requested_targets,
         std::size_t requested_top_k,
         MinPlusBuild build)
        : arch(architecture), top_k(requested_top_k),
          compute_tables(build==MinPlusBuild::Full) {
        if (top_k == 0 || top_k > 40) {
            throw std::runtime_error("traditional min-plus top-k must be in [1,40]");
        }
        source_by_port.assign(arch.port_count(), -1);
        target_by_port.assign(arch.port_count(), -1);

        std::unordered_map<std::uint16_t, std::size_t> source_by_slot;
        for (const std::uint16_t port : requested_sources) {
            if (port >= arch.port_count()) {
                throw std::runtime_error("traditional min-plus source port out of range");
            }
            std::uint32_t state =
                arch.search_state_index(arch.node_from(0, port));
            if (state == kInvalidNode) {
                const NetRule* rule = arch.net_from(port);
                if (rule == nullptr) continue;
                state = arch.search_state_index(arch.node_from(0, rule->target_port));
            }
            if (state == kInvalidNode) continue;
            const auto slot = static_cast<std::uint16_t>(
                state % arch.search_state_port_count());
            auto [position, inserted] =
                source_by_slot.emplace(slot, source_slots.size());
            if (inserted) {
                if (source_slots.size() >= static_cast<std::size_t>(
                        std::numeric_limits<std::int16_t>::max())) {
                    throw std::runtime_error(
                        "too many traditional min-plus source classes");
                }
                source_slots.push_back(slot);
            }
            source_by_port[port] = static_cast<std::int16_t>(position->second);
        }
        for (const std::uint16_t port : requested_targets) {
            if (port >= arch.port_count()) {
                throw std::runtime_error("traditional min-plus target port out of range");
            }
            if (target_by_port[port] >= 0) continue;
            if (target_ports.size() >= static_cast<std::size_t>(
                    std::numeric_limits<std::int16_t>::max())) {
                throw std::runtime_error(
                    "too many traditional min-plus target classes");
            }
            target_by_port[port] = static_cast<std::int16_t>(target_ports.size());
            target_ports.push_back(port);
        }
        if (source_slots.empty() || target_ports.empty()) {
            throw std::runtime_error("traditional min-plus has no endpoint classes");
        }
        if(!compute_tables)return;

        horizontal_splits.resize(arch.width());
        for (std::size_t distance = 0;
             distance < horizontal_splits.size(); ++distance) {
            horizontal_splits[distance] = candidate_splits(distance);
        }
        vertical_splits.resize(arch.height());
        for (std::size_t distance = 0;
             distance < vertical_splits.size(); ++distance) {
            vertical_splits[distance] = candidate_splits(distance);
        }

        const auto edges = build_macro_edges(arch);
        axis_end_partitioned = true;
        std::vector<std::uint8_t> seen_end(arch.search_state_port_count(), 0);
        for (std::size_t d=0; d<4; ++d) {
            for (const auto slot:direction_destinations(edges[d])) {
                if (seen_end[slot]) axis_end_partitioned = false;
                seen_end[slot] = 1;
            }
        }
        for (std::size_t raw_direction = 0; raw_direction < 4; ++raw_direction) {
            const Direction direction = static_cast<Direction>(raw_direction);
            AxisTable& axis = axes[raw_direction];
            axis.maximum = maximum_for(direction, arch);
            axis.global_slots = arch.search_state_port_count();
            axis.from_slots = direction_destinations(edges[raw_direction]);
            axis.to_slots = direction_sources(edges[raw_direction]);
            axis.from_slot_count = axis.from_slots.size();
            axis.to_slot_count = axis.to_slots.size();
            axis.from_lookup.assign(axis.global_slots, -1);
            axis.to_lookup.assign(axis.global_slots, -1);
            for (std::size_t compact = 0;
                 compact < axis.from_slots.size(); ++compact) {
                axis.from_lookup[axis.from_slots[compact]] =
                    static_cast<std::int16_t>(compact);
            }
            for (std::size_t compact = 0;
                 compact < axis.to_slots.size(); ++compact) {
                axis.to_lookup[axis.to_slots[compact]] =
                    static_cast<std::int16_t>(compact);
            }
            axis.source_slots = source_slots;
            axis.source_count = source_slots.size();
            axis.target_count = target_ports.size();
            axis.top_k = top_k;
            const auto destinations = direction_destinations(edges[raw_direction]);

            axis.from_sources.assign(
                source_slots.size() * (axis.maximum + 1) * axis.from_slot_count,
                kInf16);
            axis.minimum_from.assign(source_slots.size() * (axis.maximum + 1),
                                     kInf16);
            constexpr std::uint32_t kInfRankedEntry =
                static_cast<std::uint32_t>(kInf16) |
                (static_cast<std::uint32_t>(kInf16) << 16U);
            axis.ranked_from_entries.assign(
                source_slots.size() * (axis.maximum + 1) * top_k,
                kInfRankedEntry);
            std::vector<std::pair<std::uint16_t, std::uint16_t>> candidates;
            candidates.reserve(destinations.size());
            for (std::size_t source = 0; source < source_slots.size(); ++source) {
                const auto distance = one_dimensional_distances(
                    axis.maximum, axis.global_slots, source_slots[source],
                    edges[raw_direction]);
                for (std::size_t displacement = 0;
                     displacement <= axis.maximum; ++displacement) {
                    for (std::size_t compact = 0;
                         compact < axis.from_slot_count; ++compact) {
                        const std::uint16_t value =
                            distance[displacement * axis.global_slots +
                                     axis.from_slots[compact]];
                        axis.from_sources[(source * (axis.maximum + 1) +
                                           displacement) * axis.from_slot_count +
                                          compact] = value;
                        axis.minimum_from[source * (axis.maximum + 1) +
                                          displacement] = std::min(
                            axis.minimum_from[source * (axis.maximum + 1) +
                                               displacement], value);
                    }
                    candidates.clear();
                    for (std::size_t compact = 0;
                         compact < axis.from_slot_count; ++compact) {
                        const std::uint16_t slot = axis.from_slots[compact];
                        const std::uint16_t value =
                            axis.from(source, displacement, slot);
                        if (value != kInf16) {
                            candidates.emplace_back(
                                value, static_cast<std::uint16_t>(compact));
                        }
                    }
                    std::sort(candidates.begin(), candidates.end());
                    for (std::size_t rank = 0;
                         rank < top_k && rank < candidates.size(); ++rank) {
                        axis.ranked_from_entries[
                            (source * (axis.maximum + 1) + displacement) * top_k +
                                 rank] =
                            static_cast<std::uint32_t>(candidates[rank].second) |
                            (static_cast<std::uint32_t>(candidates[rank].first)
                             << 16U);
                    }
                }
            }

            axis.to_targets.assign(
                target_ports.size() * (axis.maximum + 1) * axis.to_slot_count,
                kInf16);
            axis.zero_to_targets.assign(target_ports.size() * axis.global_slots,
                                        kInf16);
            axis.minimum_to.assign(target_ports.size() * (axis.maximum + 1),
                                   kInf16);
            std::vector<std::uint16_t> distance(
                (axis.maximum + 1) * axis.global_slots, kInf16);
            for (std::size_t target = 0; target < target_ports.size(); ++target) {
                std::fill(distance.begin(), distance.end(), kInf16);
                const std::uint16_t target_port = target_ports[target];
                const std::uint32_t target_state =
                    arch.search_state_index(arch.node_from(0, target_port));
                if (target_state != kInvalidNode) {
                    distance[target_state % axis.global_slots] = 0;
                } else {
                    for (const Arc& arc : arch.reverse_arcs_from(target_port)) {
                        const std::uint32_t predecessor = arch.search_state_index(
                            arch.node_from(0, arc.target_port));
                        if (predecessor == kInvalidNode) continue;
                        std::uint16_t& value =
                            distance[predecessor % axis.global_slots];
                        value = std::min(value, arc.delay);
                    }
                }
                for (std::size_t slot = 0; slot < axis.global_slots; ++slot) {
                    axis.zero_to_targets[target * axis.global_slots + slot] =
                        distance[slot];
                    axis.minimum_to[target * (axis.maximum + 1)] = std::min(
                        axis.minimum_to[target * (axis.maximum + 1)], distance[slot]);
                }
                for (std::size_t displacement = 0;
                     displacement <= axis.maximum; ++displacement) {
                    const std::size_t base = displacement * axis.global_slots;
                    for (const MacroEdge& edge : edges[raw_direction]) {
                        if (displacement + edge.length > axis.maximum) continue;
                        const std::uint16_t current =
                            distance[base + edge.target_slot];
                        if (current == kInf16) continue;
                        const std::uint32_t candidate =
                            static_cast<std::uint32_t>(current) + edge.delay;
                        std::uint16_t& source = distance[
                            (displacement + edge.length) * axis.global_slots +
                            edge.source_slot];
                        if (candidate < kInf16 && candidate < source) {
                            source = static_cast<std::uint16_t>(candidate);
                        }
                    }
                }
                for (std::size_t displacement = 1;
                     displacement <= axis.maximum; ++displacement) {
                    for (std::size_t compact = 0;
                         compact < axis.to_slot_count; ++compact) {
                        const std::uint16_t value =
                            distance[displacement * axis.global_slots +
                                     axis.to_slots[compact]];
                        axis.to_targets[(target * (axis.maximum + 1) +
                                         displacement) * axis.to_slot_count +
                                        compact] = value;
                        axis.minimum_to[target * (axis.maximum + 1) + displacement] =
                            std::min(axis.minimum_to[target * (axis.maximum + 1) +
                                                      displacement], value);
                    }
                }
            }
            transitions[raw_direction] = build_transition_table(
                axis.maximum, axis.global_slots, top_k, edges[raw_direction]);
        }
        for (std::size_t from_direction = 0; from_direction < 4;
             ++from_direction) {
            for (std::size_t to_direction = 0; to_direction < 4;
                 ++to_direction) {
                end_to_start[from_direction][to_direction].assign(
                    axes[from_direction].from_slots.size(), -1);
                for (std::size_t end = 0;
                     end < axes[from_direction].from_slots.size(); ++end) {
                    const std::uint16_t global =
                        axes[from_direction].from_slots[end];
                    if (global < axes[to_direction].to_lookup.size()) {
                        end_to_start[from_direction][to_direction][end] =
                            axes[to_direction].to_lookup[global];
                    }
                }
            }
        }
        build_join_tables();
        build_triple_bounds();
        build_predecoded_ranks();
    }

    void build_triple_bounds() {
        for (std::size_t last=0;last<4;++last) {
            zero_last_impossible[last]=true;
            const auto& axis=axes[last];
            for(std::size_t target=0;target<target_ports.size();++target)
                for(std::size_t c=0;c<axis.to_slot_count;++c)
                    if(axis.to_targets[target*(axis.maximum+1)*axis.to_slot_count+c]!=kInf16)
                        zero_last_impossible[last]=false;
        }
        for(std::size_t first=0;first<4;++first)for(std::size_t next=0;next<4;++next) {
            auto& zero=zero_middle_impossible[first][next];zero=true;
            const auto& middle=transitions[next];
            for(const auto index:end_to_start[first][next])
                if(index>=0 && static_cast<std::uint16_t>(middle.ranked_end_entries[static_cast<std::size_t>(index)*top_k])!=kInf16)
                    zero=false;
#if P13_TRIPLE_KERNEL >= 3
            // Only perpendicular pairs appear in the optimized path. Others
            // retain their original lower bounds and candidate evaluation.
            if((first<2)==(next<2))continue;
            auto& cm=conditioned_middle[first][next];cm.assign(middle.maximum+1,kInf16);
            for(std::size_t d=0;d<=middle.maximum;++d)
                for(const auto index:end_to_start[first][next]) {
                    if(index<0)continue;
                    const auto entry=middle.ranked_end_entries[(d*middle.start_count+static_cast<std::size_t>(index))*top_k];
                    if(static_cast<std::uint16_t>(entry)!=kInf16)
                        cm[d]=std::min(cm[d],static_cast<std::uint16_t>(entry>>16U));
                }
            const auto& last=axes[next];auto& ct=conditioned_to[first][next];
            ct.assign(target_ports.size()*(last.maximum+1),kInf16);
            for(std::size_t target=0;target<target_ports.size();++target)
                for(std::size_t d=0;d<=last.maximum;++d) {
                    auto& minimum=ct[target*(last.maximum+1)+d];
                    const auto* row=last.to_targets.data()+(target*(last.maximum+1)+d)*last.to_slot_count;
                    for(const auto index:end_to_start[first][next])
                        if(index>=0)minimum=std::min(minimum,row[static_cast<std::size_t>(index)]);
                }
#endif
        }
    }

    void build_join_tables() {
#if PANGO_JOIN_KERNEL == 6
        // Compile only the index mapping, never duplicate target matrices.
        // The supplied architecture has four spans per perpendicular pair;
        // generic run decomposition also handles other valid mappings.
        for(std::size_t f=0;f<4;++f)for(std::size_t s=0;s<4;++s) {
            if((f<2)==(s<2))continue;
            const auto& mapping=end_to_start[f][s];auto& spans=join_tables[f][s].spans;
            for(std::size_t i=0;i<mapping.size();) {
                if(mapping[i]<0){++i;continue;}
                const auto begin=i;const auto base=mapping[i++];
                while(i<mapping.size() && mapping[i]==base+static_cast<int>(i-begin))++i;
                spans.push_back({static_cast<std::uint16_t>(begin),static_cast<std::uint16_t>(base),static_cast<std::uint16_t>(i-begin)});
            }
        }
#elif PANGO_JOIN_KERNEL > 0
        for (std::size_t f=0; f<4; ++f) {
            const auto& first=axes[f];
            const auto columns=first.from_slot_count;
            if (columns>64 || columns!=transitions[f].end_slots.size()) continue;
#if PANGO_JOIN_KERNEL < 5
            auto& masks=join_source_masks[f];
            masks.resize(source_slots.size()*(first.maximum+1));
            for (std::size_t row=0; row<masks.size(); ++row) {
                std::uint64_t mask=0;
                for (std::size_t e=0; e<columns; ++e)
                    if (first.from_sources[row*columns+e]!=kInf16) mask|=std::uint64_t{1}<<e;
                masks[row]=mask;
            }
#endif
            for (std::size_t s=0; s<4; ++s) {
                if ((f<2)==(s<2)) continue;
                const auto& second=axes[s];auto& table=join_tables[f][s];
                table.maximum=std::min(kJoinDistance,second.maximum);table.columns=columns;
                const auto count=target_ports.size()*(table.maximum+1);
#if PANGO_JOIN_KERNEL < 5
                table.certificates.resize(count);
#endif
#if PANGO_JOIN_KERNEL >= 2
                table.values.assign(count*columns,kInf16);
#endif
                for (std::size_t target=0; target<target_ports.size(); ++target)
                    for (std::size_t d=0; d<=table.maximum; ++d) {
                        const auto row=target*(table.maximum+1)+d;
#if PANGO_JOIN_KERNEL < 5
                        auto& cert=table.certificates[row];
#endif
                        // Preserve legacy second-distance-zero storage, rather
                        // than silently replacing it with zero_to_targets.
                        const auto* original=second.to_targets.data()+
                            (target*(second.maximum+1)+d)*second.to_slot_count;
                        for (std::size_t e=0; e<columns; ++e) {
                            const auto index=end_to_start[f][s][e];
                            if (index<0) continue;
                            const auto value=original[static_cast<std::size_t>(index)];
                            if (value==kInf16) continue;
#if PANGO_JOIN_KERNEL < 5
                            cert.finite|=std::uint64_t{1}<<e;cert.minimum=std::min(cert.minimum,value);
#endif
#if PANGO_JOIN_KERNEL >= 2
                            table.values[row*columns+e]=value;
#endif
                        }
                    }
            }
        }
#endif
    }

#ifdef P13_PROFILE
    ~Impl() {
        std::cerr<<"p13_triple kernel="<<P13_TRIPLE_KERNEL<<" calls="<<triple_stats.calls
            <<" zero_middle_opportunity="<<triple_stats.zero_middle_opportunity<<" zero_last_opportunity="<<triple_stats.zero_last_opportunity
            <<" zero_pruned="<<triple_stats.zero_pruned<<" old_bound="<<triple_stats.old_bound<<" tight_bound="<<triple_stats.tight_bound
            <<" first_entries="<<triple_stats.first_entries<<" middle_entries="<<triple_stats.middle_entries
            <<" hoisted="<<triple_stats.hoisted<<'\n';
    }
#elif defined(PANGO_JOIN_PROFILE)
    ~Impl() {
        std::cerr << "p12_join kernel=" << PANGO_JOIN_KERNEL << " calls=" << join_stats.calls
            << " zero_first=" << join_stats.zero_first << " old_bound=" << join_stats.old_bound
            << " covered=" << join_stats.covered << " tight_bound=" << join_stats.tight_bound
            << " empty_mask=" << join_stats.empty_mask << " active_states=" << join_stats.active_states
            << " original_states=" << join_stats.original_states << '\n';
    }
#endif

    std::uint32_t combine(Direction first_direction,
                          std::size_t first_distance,
                          Direction second_direction,
                          std::size_t second_distance,
                          std::size_t source,
                          std::size_t target,
                          std::uint32_t cutoff = kInfiniteDelay) const {
        const AxisTable& first = axes[first_direction];
        const AxisTable& second = axes[second_direction];
        P12_COUNT(calls,1);
        std::uint32_t best = kInfiniteDelay;
        if (first_distance == 0) {
            P12_COUNT(zero_first,1);
            const std::size_t slot = source_slots[source];
            const std::uint16_t left = first.from(source, first_distance, slot);
            const std::uint16_t right = second.to(target, second_distance, slot);
            if (left != kInf16 && right != kInf16) {
                best = static_cast<std::uint32_t>(left) + right;
            }
            return best;
        }
        const std::uint16_t from_min = first.minimum_from[
            source * (first.maximum + 1) + first_distance];
        const std::uint16_t to_min = second.minimum_to[
            target * (second.maximum + 1) + second_distance];
        if (from_min == kInf16 || to_min == kInf16 ||
            static_cast<std::uint32_t>(from_min) + to_min >= cutoff) {
            P12_COUNT(old_bound,1);
            return kInfiniteDelay;
        }
#if PANGO_JOIN_KERNEL > 0
        const auto& join=join_tables[first_direction][second_direction];
#if PANGO_JOIN_KERNEL == 6
        if(!join.spans.empty()) {
            const auto* left=first.from_sources.data()+
                (source*(first.maximum+1)+first_distance)*first.from_slot_count;
            const auto* right=second.to_targets.data()+
                (target*(second.maximum+1)+second_distance)*second.to_slot_count;
            return exact_span_min(left,right,join.spans);
        }
#elif PANGO_JOIN_KERNEL == 5
        // Avoid the certificate/mask metadata lookup when it saves too few
        // joins. The packed sentinel values encode compatibility exactly.
        if (!join.values.empty() && second_distance<=join.maximum) {
            const auto row=target*(join.maximum+1)+second_distance;
            const auto* left=first.from_sources.data()+
                (source*(first.maximum+1)+first_distance)*join.columns;
            const auto* right=join.values.data()+row*join.columns;
            return exact_packed_min(left,right,join.columns);
        }
#else
        if (!join.certificates.empty() && second_distance<=join.maximum) {
            P12_COUNT(covered,1);
            const auto row=target*(join.maximum+1)+second_distance;
            const auto& cert=join.certificates[row];
            if (cert.minimum==kInf16 || static_cast<std::uint32_t>(from_min)+cert.minimum>=cutoff) {
                P12_COUNT(tight_bound,1);
                return kInfiniteDelay;
            }
            auto active=cert.finite & join_source_masks[first_direction][source*(first.maximum+1)+first_distance];
            if (!active) { P12_COUNT(empty_mask,1); return kInfiniteDelay; }
            P12_COUNT(active_states,static_cast<std::uint64_t>(__builtin_popcountll(active)));
            P12_COUNT(original_states,join.columns);
#if PANGO_JOIN_KERNEL >= 2
            const auto* left=first.from_sources.data()+
                (source*(first.maximum+1)+first_distance)*join.columns;
            const auto* right=join.values.data()+row*join.columns;
#if PANGO_JOIN_KERNEL == 2
            while (active) {
                const auto e=static_cast<std::size_t>(__builtin_ctzll(active));
                active &= active-1U;
                best=std::min(best,static_cast<std::uint32_t>(left[e])+right[e]);
            }
#else
            for (std::size_t e=0; e<join.columns; ++e) {
#if PANGO_JOIN_KERNEL == 3
                const auto value=(left[e]==kInf16 || right[e]==kInf16)
#else
                // Both rows are valid: a non-short-circuit boolean mask lets
                // the compiler express the reduction without a per-lane branch.
                const auto value=((left[e]==kInf16) | (right[e]==kInf16))
#endif
                    ? kInfiniteDelay : static_cast<std::uint32_t>(left[e])+right[e];
                best=std::min(best,value);
            }
#endif
            return best;
#endif
        }
#endif
#endif
        const auto& remap = end_to_start[first_direction][second_direction];
        const std::uint16_t* first_row =
            first.from_sources.data() +
            (source * (first.maximum + 1) + first_distance) *
                first.from_slot_count;
        const std::uint16_t* second_row =
            second.to_targets.data() +
            (target * (second.maximum + 1) + second_distance) *
                second.to_slot_count;
        for (std::size_t end = 0;
             end < transitions[first_direction].end_slots.size(); ++end) {
            const std::uint16_t left = first_row[end];
            const std::int16_t second_start = remap[end];
            if (second_start < 0) continue;
            const std::uint16_t right =
                second_row[static_cast<std::size_t>(second_start)];
            if (left == kInf16 || right == kInf16) continue;
            best = std::min(best, static_cast<std::uint32_t>(left) + right);
        }
        return best;
    }

    std::uint32_t combine_three(Direction first_direction,
                                std::size_t first_distance,
                                Direction middle_direction,
                                std::size_t middle_distance,
                                Direction last_direction,
                                std::size_t last_distance,
                                std::size_t source,
                                std::size_t target,
                                std::uint32_t cutoff = kInfiniteDelay) const {
        P13STAT(calls,1);
        const bool zero_middle=middle_distance==0 && zero_middle_impossible[first_direction][middle_direction];
        const bool zero_last=last_distance==0 && zero_last_impossible[last_direction];
        P13STAT(zero_middle_opportunity,zero_middle);
        P13STAT(zero_last_opportunity,zero_last);
#if P13_TRIPLE_KERNEL >= 1
        if(zero_middle || zero_last) {P13STAT(zero_pruned,1);return kInfiniteDelay;}
#endif
        const AxisTable& first = axes[first_direction];
        const TransitionTable& middle = transitions[middle_direction];
        const AxisTable& last = axes[last_direction];
        const std::uint16_t from_min = first.minimum_from[
            source * (first.maximum + 1) + first_distance];
        std::uint16_t middle_min = middle.minimum_values[middle_distance];
        std::uint16_t to_min = last.minimum_to[
            target * (last.maximum + 1) + last_distance];
        if (from_min == kInf16 || middle_min == kInf16 || to_min == kInf16 ||
            static_cast<std::uint64_t>(from_min) + middle_min + to_min >= cutoff) {
            P13STAT(old_bound,1);
            return kInfiniteDelay;
        }
#if P13_TRIPLE_KERNEL >= 3
        const auto& cm=conditioned_middle[first_direction][middle_direction];
        const auto& ct=conditioned_to[middle_direction][last_direction];
        if(!cm.empty())middle_min=std::max(middle_min,cm[middle_distance]);
        if(!ct.empty())to_min=std::max(to_min,ct[target*(last.maximum+1)+last_distance]);
        if(middle_min==kInf16 || to_min==kInf16 || static_cast<std::uint64_t>(from_min)+middle_min+to_min>=cutoff) {
            P13STAT(tight_bound,1);return kInfiniteDelay;
        }
#endif
        std::uint32_t best = kInfiniteDelay;
        const std::size_t first_row =
            (source * (first.maximum + 1) + first_distance) * top_k;
        const std::uint32_t* first_ranked =
            first.ranked_from_entries.data() + first_row;
#if P14_PREDECODE_KIND >= 2
        const auto& first_decoded=decoded_first[first_direction][middle_direction];
        const bool has_first_decoded=!first_decoded.entries.empty() && first_distance<=first_decoded.maximum;
        if(has_first_decoded)first_ranked=first_decoded.entries.data()+
            (source*(first_decoded.maximum+1)+first_distance)*top_k;
#else
        constexpr bool has_first_decoded=false;
#endif
#if P14_PREDECODE_KIND > 0
        const auto& middle_decoded=decoded_middle[middle_direction][last_direction];
        const bool has_middle_decoded=!middle_decoded.entries.empty() && middle_distance<=middle_decoded.maximum;
#endif
        const std::uint16_t* last_row =
            last.to_targets.data() +
            (target * (last.maximum + 1) + last_distance) *
                last.to_slot_count;
        for (std::size_t source_rank = 0; source_rank < top_k; ++source_rank) {
            P13STAT(first_entries,1);
            const std::uint32_t first_entry = first_ranked[source_rank];
            const std::uint16_t first_end =
                static_cast<std::uint16_t>(first_entry);
            // Ranked entries are populated in nondecreasing (delay, index)
            // order, with INF sentinels only at the tail.
            if (first_end == kInf16) break;
            const std::uint16_t left =
                static_cast<std::uint16_t>(first_entry >> 16U);
            const std::int16_t middle_start = has_first_decoded
                ? (first_end==kUnmappedRank ? -1 : static_cast<std::int16_t>(first_end))
                : end_to_start[first_direction][middle_direction][first_end];
            if (middle_start < 0) continue;
            if (static_cast<std::uint64_t>(left) + middle_min + to_min >=
                std::min(cutoff, best)) {
                break;
            }
            const std::uint32_t* middle_ranked =
                middle.ranked_end_entries.data() +
                (middle_distance * middle.start_count +
                 static_cast<std::size_t>(middle_start)) * top_k;
#if P14_PREDECODE_KIND > 0
            if(has_middle_decoded)middle_ranked=middle_decoded.entries.data()+
                (middle_distance*middle.start_count+static_cast<std::size_t>(middle_start))*top_k;
#endif
            for (std::size_t middle_rank = 0;
                 middle_rank < top_k; ++middle_rank) {
                P13STAT(middle_entries,1);
                const std::uint32_t middle_entry = middle_ranked[middle_rank];
                const std::uint16_t end_index =
                    static_cast<std::uint16_t>(middle_entry);
                if (end_index == kInf16) break;
                const std::uint16_t center =
                    static_cast<std::uint16_t>(middle_entry >> 16U);
                if (static_cast<std::uint64_t>(left) + center + to_min >=
                    std::min(cutoff, best)) {
                    break;
                }
                const std::int16_t last_start =
#if P14_PREDECODE_KIND > 0
                    has_middle_decoded
                    ? (end_index==kUnmappedRank ? -1 : static_cast<std::int16_t>(end_index))
                    :
#endif
                    end_to_start[middle_direction][last_direction][end_index];
                if (last_start < 0) continue;
                const std::uint16_t right =
                    last_row[static_cast<std::size_t>(last_start)];
                if (right == kInf16) continue;
                best = std::min(best, static_cast<std::uint32_t>(left) +
                                          center + right);
            }
        }
        return best;
    }

    std::uint32_t combine_four(Direction first_direction,
                               std::size_t first_distance,
                               Direction second_direction,
                               std::size_t second_distance,
                               Direction third_direction,
                               std::size_t third_distance,
                               Direction last_direction,
                               std::size_t last_distance,
                               std::size_t source,
                               std::size_t target,
                               std::uint32_t cutoff = kInfiniteDelay) const {
        constexpr std::size_t kDirectionalStates = 40;
        const AxisTable& first = axes[first_direction];
        const TransitionTable& second = transitions[second_direction];
        const TransitionTable& third = transitions[third_direction];
        const AxisTable& last = axes[last_direction];
        const std::uint16_t from_min = first.minimum_from[
            source * (first.maximum + 1) + first_distance];
        const std::uint16_t second_min = second.minimum_values[second_distance];
        const std::uint16_t third_min = third.minimum_values[third_distance];
        const std::uint16_t to_min = last.minimum_to[
            target * (last.maximum + 1) + last_distance];
        if (from_min == kInf16 || second_min == kInf16 || third_min == kInf16 ||
            to_min == kInf16 ||
            static_cast<std::uint64_t>(from_min) + second_min + third_min + to_min >=
                cutoff) {
            return kInfiniteDelay;
        }
        if (second.end_slots.size() > kDirectionalStates ||
            third.end_slots.size() > kDirectionalStates) {
            throw std::logic_error("unexpected directional state count");
        }
        std::array<std::uint32_t, kDirectionalStates> after_second;
        std::array<std::uint32_t, kDirectionalStates> after_third;
        after_second.fill(kInfiniteDelay);
        after_third.fill(kInfiniteDelay);

        const std::uint32_t* first_ranked =
            first.ranked_from_entries.data() +
            (source * (first.maximum + 1) + first_distance) * top_k;
        const std::uint16_t* last_row =
            last.to_targets.data() +
            (target * (last.maximum + 1) + last_distance) *
                last.to_slot_count;

        for (std::size_t first_rank = 0; first_rank < top_k; ++first_rank) {
            const std::uint32_t first_entry = first_ranked[first_rank];
            const std::uint16_t first_end =
                static_cast<std::uint16_t>(first_entry);
            if (first_end == kInf16) break;
            const std::uint16_t left =
                static_cast<std::uint16_t>(first_entry >> 16U);
            if (static_cast<std::uint64_t>(left) + second_min + third_min +
                    to_min >=
                cutoff) {
                break;
            }
            const std::int16_t second_start =
                end_to_start[first_direction][second_direction][first_end];
            if (second_start < 0) continue;
            const std::uint32_t* second_ranked =
                second.ranked_end_entries.data() +
                (second_distance * second.start_count +
                 static_cast<std::size_t>(second_start)) * top_k;
            for (std::size_t second_rank = 0;
                 second_rank < top_k; ++second_rank) {
                const std::uint32_t second_entry = second_ranked[second_rank];
                const std::uint16_t end_index =
                    static_cast<std::uint16_t>(second_entry);
                if (end_index == kInf16) break;
                const std::uint16_t center =
                    static_cast<std::uint16_t>(second_entry >> 16U);
                if (static_cast<std::uint64_t>(left) + center + third_min +
                        to_min >=
                    cutoff) {
                    break;
                }
                after_second[end_index] = std::min(
                    after_second[end_index],
                    static_cast<std::uint32_t>(left) + center);
            }
        }
        for (std::size_t second_end = 0;
             second_end < second.end_slots.size(); ++second_end) {
            if (after_second[second_end] == kInfiniteDelay) continue;
            if (static_cast<std::uint64_t>(after_second[second_end]) +
                    third_min + to_min >=
                cutoff) {
                continue;
            }
            const std::int16_t third_start =
                end_to_start[second_direction][third_direction][second_end];
            if (third_start < 0) continue;
            const std::uint32_t* third_ranked =
                third.ranked_end_entries.data() +
                (third_distance * third.start_count +
                 static_cast<std::size_t>(third_start)) * top_k;
            for (std::size_t third_rank = 0;
                 third_rank < top_k; ++third_rank) {
                const std::uint32_t third_entry = third_ranked[third_rank];
                const std::uint16_t end_index =
                    static_cast<std::uint16_t>(third_entry);
                if (end_index == kInf16) break;
                const std::uint16_t center =
                    static_cast<std::uint16_t>(third_entry >> 16U);
                if (static_cast<std::uint64_t>(after_second[second_end]) +
                        center + to_min >=
                    cutoff) {
                    break;
                }
                after_third[end_index] = std::min(
                    after_third[end_index],
                    after_second[second_end] + center);
            }
        }
        std::uint32_t best = kInfiniteDelay;
        for (std::size_t third_end = 0;
             third_end < third.end_slots.size(); ++third_end) {
            if (after_third[third_end] == kInfiniteDelay) continue;
            const std::int16_t last_start =
                end_to_start[third_direction][last_direction][third_end];
            if (last_start < 0) continue;
            const std::uint16_t right =
                last_row[static_cast<std::size_t>(last_start)];
            if (right == kInf16) continue;
            best = std::min(best, after_third[third_end] + right);
        }
        return best;
    }

#ifdef PANGO_PERIODIC_CORE_DIAGNOSTICS
    std::uint32_t diagnose_periodic_core_by_class(
        std::size_t source,
        std::size_t target,
        int dx,
        int dy) const {
        if (source >= source_slots.size() || target >= target_ports.size()) {
            return kInfiniteDelay;
        }
        const Direction horizontal = dx < 0 ? West : East;
        const Direction vertical = dy < 0 ? South : North;
        const std::size_t abs_x = static_cast<std::size_t>(std::abs(dx));
        const std::size_t abs_y = static_cast<std::size_t>(std::abs(dy));
        if (abs_x >= horizontal_splits.size() ||
            abs_y >= vertical_splits.size()) {
            return kInfiniteDelay;
        }

        std::uint32_t best = combine(horizontal, abs_x, vertical, abs_y,
                                     source, target);
        best = std::min(best, combine(vertical, abs_y, horizontal, abs_x,
                                      source, target, best));
        const SplitList& horizontal_candidates = horizontal_splits[abs_x];
        for (std::size_t index = 0;
             index < horizontal_candidates.count; ++index) {
            const std::size_t split = horizontal_candidates.values[index];
            best = std::min(best, combine_three(
                horizontal, split, vertical, abs_y,
                horizontal, abs_x - split, source, target, best));
        }
        const SplitList& vertical_candidates = vertical_splits[abs_y];
        for (std::size_t index = 0;
             index < vertical_candidates.count; ++index) {
            const std::size_t split = vertical_candidates.values[index];
            best = std::min(best, combine_three(
                vertical, split, horizontal, abs_x,
                vertical, abs_y - split, source, target, best));
        }
        return best;
    }

    PeriodicCoreDiagnostics diagnose_periodic_core(
        const PreparedQuery& query,
        int dx_adjust,
        int dy_adjust) const {
        PeriodicCoreDiagnostics result;
        if (!query.source_net_reachable ||
            query.source_port >= source_by_port.size() ||
            query.target_port >= target_by_port.size()) {
            return result;
        }
        const std::int16_t source = source_by_port[query.source_port];
        const std::int16_t target = target_by_port[query.target_port];
        if (source < 0 || target < 0) return result;
        result.source_class = static_cast<std::uint16_t>(source);
        result.target_class = static_cast<std::uint16_t>(target);
        result.delay = diagnose_periodic_core_by_class(
            static_cast<std::size_t>(source),
            static_cast<std::size_t>(target),
            query.dx + dx_adjust,
            query.dy + dy_adjust);
        return result;
    }
#endif

#ifdef PANGO_ROUTE_TEMPLATE_DIAGNOSTICS
    RouteTemplateDiagnostics diagnose_route_templates(
        const PreparedQuery& query) const {
        RouteTemplateDiagnostics result;
        if (query.source == query.target) {
            result.current_delay = 0;
            result.two_turn_delay = 0;
            result.compact_delay = 0;
            result.structural_delay = 0;
            result.template_delay = 0;
            result.block_full_delay = 0;
            return result;
        }
        if (!query.source_net_reachable ||
            query.source_port >= source_by_port.size() ||
            query.target_port >= target_by_port.size()) {
            return result;
        }
        const std::int16_t source_class = source_by_port[query.source_port];
        const std::int16_t target_class = target_by_port[query.target_port];
        if (source_class < 0 || target_class < 0) return result;

        const Direction horizontal = query.dx < 0 ? West : East;
        const Direction vertical = query.dy < 0 ? South : North;
        const std::size_t abs_x = static_cast<std::size_t>(std::abs(query.dx));
        const std::size_t abs_y = static_cast<std::size_t>(std::abs(query.dy));
        const std::size_t source_index = static_cast<std::size_t>(source_class);
        const std::size_t target_index = static_cast<std::size_t>(target_class);

        const std::uint32_t horizontal_first = combine(
            horizontal, abs_x, vertical, abs_y, source_index, target_index);
        const std::uint32_t vertical_first = combine(
            vertical, abs_y, horizontal, abs_x, source_index, target_index,
            horizontal_first);
        const std::uint32_t two_turn_core =
            std::min(horizontal_first, vertical_first);

        const TemplateSplitList current_x =
            as_template_splits(horizontal_splits[abs_x]);
        const TemplateSplitList current_y =
            as_template_splits(vertical_splits[abs_y]);
        const TemplateSplitList compact_x =
            as_template_splits(sparse_three_turn_splits(abs_x));
        const TemplateSplitList compact_y =
            as_template_splits(sparse_three_turn_splits(abs_y));

        TemplateSplitList structural_x;
        TemplateSplitList structural_y;
        for (const BlockGap& block : arch.block_gaps()) {
            append_absolute_waypoint(structural_x, query.source_x,
                                     query.target_x, block.left - 1);
            append_absolute_waypoint(structural_x, query.source_x,
                                     query.target_x, block.right + 1);
            append_absolute_waypoint(structural_y, query.source_y,
                                     query.target_y, block.lower - 1);
            append_absolute_waypoint(structural_y, query.source_y,
                                     query.target_y, block.upper + 1);
        }
        // Under the official zero-based rule, site=N is between N and N+1.
        // The first coordinate on the far side is therefore a deterministic
        // architecture waypoint.  Horizontal seams also coincide with the
        // repeated Block corridors in this device.
        for (const LineGap& line : arch.line_gaps()) {
            if (line.vertical) {
                append_absolute_waypoint(structural_x, query.source_x,
                                         query.target_x, line.site + 1);
            } else {
                append_absolute_waypoint(structural_y, query.source_y,
                                         query.target_y, line.site + 1);
            }
        }
        structural_x.normalize();
        structural_y.normalize();
        const TemplateSplitList template_x =
            union_splits(compact_x, structural_x, abs_x);
        const TemplateSplitList template_y =
            union_splits(compact_y, structural_y, abs_y);
        const TemplateSplitList block_full_x =
            union_splits(current_x, structural_x, abs_x);
        const TemplateSplitList block_full_y =
            union_splits(current_y, structural_y, abs_y);

        const std::array<TemplateSplitList, 8> augmented_x{{
            add_probe_families(compact_x, abs_x, {2}),
            add_probe_families(compact_x, abs_x, {8}),
            add_probe_families(compact_x, abs_x, {16}),
            add_probe_families(compact_x, abs_x, {24}),
            add_probe_families(compact_x, abs_x, {32}),
            add_probe_families(compact_x, abs_x, {2, 8}),
            add_probe_families(compact_x, abs_x, {2, 8, 16}),
            add_probe_families(compact_x, abs_x, {2, 8, 16, 24})}};
        const std::array<TemplateSplitList, 8> augmented_y{{
            add_probe_families(compact_y, abs_y, {2}),
            add_probe_families(compact_y, abs_y, {8}),
            add_probe_families(compact_y, abs_y, {16}),
            add_probe_families(compact_y, abs_y, {24}),
            add_probe_families(compact_y, abs_y, {32}),
            add_probe_families(compact_y, abs_y, {2, 8}),
            add_probe_families(compact_y, abs_y, {2, 8, 16}),
            add_probe_families(compact_y, abs_y, {2, 8, 16, 24})}};

        result.current_candidate_count = static_cast<std::uint16_t>(
            2 + current_x.count + current_y.count);
        result.compact_candidate_count = static_cast<std::uint16_t>(
            2 + compact_x.count + compact_y.count);
        result.structural_candidate_count = static_cast<std::uint16_t>(
            2 + structural_x.count + structural_y.count);
        result.template_candidate_count = static_cast<std::uint16_t>(
            2 + template_x.count + template_y.count);
        result.block_full_candidate_count = static_cast<std::uint16_t>(
            2 + block_full_x.count + block_full_y.count);

        auto ordinary_minimum = [&](const TemplateSplitList& x_splits,
                                    const TemplateSplitList& y_splits) {
            std::uint32_t best = two_turn_core;
            for (std::size_t index = 0; index < x_splits.count; ++index) {
                const std::size_t split = x_splits.values[index];
                best = std::min(best, combine_three(
                    horizontal, split, vertical, abs_y,
                    horizontal, abs_x - split,
                    source_index, target_index));
            }
            for (std::size_t index = 0; index < y_splits.count; ++index) {
                const std::size_t split = y_splits.values[index];
                best = std::min(best, combine_three(
                    vertical, split, horizontal, abs_x,
                    vertical, abs_y - split,
                    source_index, target_index));
            }
            return best;
        };

        struct PenalizedCore {
            std::uint32_t value = kInfiniteDelay;
            std::uint8_t axis = 0;
            std::int16_t coordinate = -1;
        };
        auto route_penalty = [&](const std::array<std::pair<int, int>, 4>& points,
                                 std::size_t segment_count) {
            std::uint32_t delay = 0;
            for (std::size_t segment = 0; segment < segment_count; ++segment) {
                const auto [x1, y1] = points[segment];
                const auto [x2, y2] = points[segment + 1];
                if (x1 == x2 && y1 == y2) continue;
                const BlockCrossingFeatures block =
                    arch.block_crossing_features(x1, y1, x2, y2);
                if (!block.traversable) {
                    return std::pair<bool, std::uint32_t>{false, 0};
                }
                delay += block.delay;
            }
            return std::pair<bool, std::uint32_t>{true, delay};
        };
        auto add_penalty = [](std::uint32_t core,
                              const std::pair<bool, std::uint32_t>& penalty) {
            if (core == kInfiniteDelay || !penalty.first) return kInfiniteDelay;
            const std::uint64_t total =
                static_cast<std::uint64_t>(core) + penalty.second;
            return total >= kInfiniteDelay
                       ? kInfiniteDelay
                       : static_cast<std::uint32_t>(total);
        };

        const std::array<std::pair<int, int>, 4> horizontal_first_points{{
            {query.source_x, query.source_y},
            {query.target_x, query.source_y},
            {query.target_x, query.target_y},
            {query.target_x, query.target_y}}};
        const std::array<std::pair<int, int>, 4> vertical_first_points{{
            {query.source_x, query.source_y},
            {query.source_x, query.target_y},
            {query.target_x, query.target_y},
            {query.target_x, query.target_y}}};
        PenalizedCore block_two_turn;
        block_two_turn.value = std::min(
            add_penalty(horizontal_first,
                        route_penalty(horizontal_first_points, 2)),
            add_penalty(vertical_first,
                        route_penalty(vertical_first_points, 2)));

        auto penalized_minimum = [&](const TemplateSplitList& x_splits,
                                     const TemplateSplitList& y_splits) {
            PenalizedCore best = block_two_turn;
            const int horizontal_sign = query.dx < 0 ? -1 : 1;
            const int vertical_sign = query.dy < 0 ? -1 : 1;
            for (std::size_t index = 0; index < x_splits.count; ++index) {
                const std::size_t split = x_splits.values[index];
                const int waypoint_x = query.source_x +
                    horizontal_sign * static_cast<int>(split);
                const std::array<std::pair<int, int>, 4> points{{
                    {query.source_x, query.source_y},
                    {waypoint_x, query.source_y},
                    {waypoint_x, query.target_y},
                    {query.target_x, query.target_y}}};
                const std::uint32_t candidate = add_penalty(
                    combine_three(horizontal, split, vertical, abs_y,
                                  horizontal, abs_x - split,
                                  source_index, target_index),
                    route_penalty(points, 3));
                if (candidate < best.value) {
                    best.value = candidate;
                    best.axis = 1;
                    best.coordinate = static_cast<std::int16_t>(waypoint_x);
                }
            }
            for (std::size_t index = 0; index < y_splits.count; ++index) {
                const std::size_t split = y_splits.values[index];
                const int waypoint_y = query.source_y +
                    vertical_sign * static_cast<int>(split);
                const std::array<std::pair<int, int>, 4> points{{
                    {query.source_x, query.source_y},
                    {query.source_x, waypoint_y},
                    {query.target_x, waypoint_y},
                    {query.target_x, query.target_y}}};
                const std::uint32_t candidate = add_penalty(
                    combine_three(vertical, split, horizontal, abs_x,
                                  vertical, abs_y - split,
                                  source_index, target_index),
                    route_penalty(points, 3));
                if (candidate < best.value) {
                    best.value = candidate;
                    best.axis = 2;
                    best.coordinate = static_cast<std::int16_t>(waypoint_y);
                }
            }
            return best;
        };

        const std::uint32_t current_core =
            ordinary_minimum(current_x, current_y);
        const std::uint32_t compact_core =
            ordinary_minimum(compact_x, compact_y);
        std::array<std::uint32_t, 8> augmented_cores{};
        for (std::size_t index = 0; index < augmented_cores.size(); ++index) {
            augmented_cores[index] = ordinary_minimum(
                augmented_x[index], augmented_y[index]);
            result.augmented_candidate_counts[index] =
                static_cast<std::uint16_t>(
                    2 + augmented_x[index].count + augmented_y[index].count);
        }
        const PenalizedCore structural_core =
            penalized_minimum(structural_x, structural_y);
        const PenalizedCore template_core =
            penalized_minimum(template_x, template_y);
        const PenalizedCore block_full_core =
            penalized_minimum(block_full_x, block_full_y);

        auto finalize = [&](std::uint32_t core) {
            if (core == kInfiniteDelay) return kInfiniteDelay;
            const std::uint64_t total = static_cast<std::uint64_t>(core) +
                query.initial_delay + query.line_delay;
            return total >= kInfiniteDelay
                       ? kInfiniteDelay
                       : static_cast<std::uint32_t>(total);
        };
        result.current_delay = finalize(current_core);
        result.two_turn_delay = finalize(two_turn_core);
        result.compact_delay = finalize(compact_core);
        result.structural_delay = finalize(structural_core.value);
        result.template_delay = finalize(template_core.value);
        result.block_full_delay = finalize(block_full_core.value);
        for (std::size_t index = 0; index < augmented_cores.size(); ++index) {
            result.augmented_delays[index] = finalize(augmented_cores[index]);
        }
        result.structural_winner_axis = structural_core.axis;
        result.structural_winner_coordinate = structural_core.coordinate;
        result.template_winner_axis = template_core.axis;
        result.template_winner_coordinate = template_core.coordinate;
        return result;
    }
#endif

    std::uint32_t predict_three_turn_candidates(std::uint32_t source,
                                                std::uint32_t target) const {
        if (source == target) return 0;
        const std::uint16_t source_port = arch.port_from_node(source);
        const std::uint16_t target_port = arch.port_from_node(target);
        if (source_port >= source_by_port.size() ||
            target_port >= target_by_port.size()) return kInfiniteDelay;
        const std::int16_t source_class = source_by_port[source_port];
        const std::int16_t target_class = target_by_port[target_port];
        if (source_class < 0 || target_class < 0) return kInfiniteDelay;

        int source_x = 0;
        int source_y = 0;
        std::tie(source_x, source_y) = arch.coordinates(source);
        std::uint16_t initial_delay = 0;
        if (arch.search_state_index(source) == kInvalidNode) {
            const std::size_t cell = arch.cell_from_node(source);
            const NetRule* rule = arch.net_from(source_port);
            if (rule == nullptr) return kInfiniteDelay;
            const std::uint32_t destination =
                arch.net_destination(cell, rule->slot);
            if (destination == kInvalidNode) return kInfiniteDelay;
            std::tie(source_x, source_y) = arch.coordinates(destination);
            initial_delay = arch.net_delay(cell, rule->slot);
        }
        int target_x = 0;
        int target_y = 0;
        std::tie(target_x, target_y) = arch.coordinates(target);
        const int dx = target_x - source_x;
        const int dy = target_y - source_y;
        const Direction horizontal = dx < 0 ? West : East;
        const Direction vertical = dy < 0 ? South : North;
        const std::size_t abs_x = static_cast<std::size_t>(std::abs(dx));
        const std::size_t abs_y = static_cast<std::size_t>(std::abs(dy));
        const SplitList x_splits = sparse_three_turn_splits(abs_x);
        const SplitList y_splits = sparse_three_turn_splits(abs_y);
        const std::size_t source_index = static_cast<std::size_t>(source_class);
        const std::size_t target_index = static_cast<std::size_t>(target_class);
        std::uint32_t best = kInfiniteDelay;
        for (std::size_t x_index = 0; x_index < x_splits.count; ++x_index) {
            const std::size_t split_x = x_splits.values[x_index];
            for (std::size_t y_index = 0; y_index < y_splits.count; ++y_index) {
                const std::size_t split_y = y_splits.values[y_index];
                best = std::min(best, combine_four(
                    horizontal, split_x, vertical, split_y,
                    horizontal, abs_x - split_x,
                    vertical, abs_y - split_y,
                    source_index, target_index, best));
                best = std::min(best, combine_four(
                    vertical, split_y, horizontal, split_x,
                    vertical, abs_y - split_y,
                    horizontal, abs_x - split_x,
                    source_index, target_index, best));
            }
        }
        if (best == kInfiniteDelay) return best;
        return best + initial_delay + arch.line_crossing_delay(
            source_x, source_y, target_x, target_y);
    }

    template<bool Bounded = false, bool TwoOnly = false>
    std::uint32_t predict(const PreparedQuery& query,
                          bool relaxed, std::uint32_t ceiling = kInfiniteDelay) const {
        if (query.source == query.target) {
            if constexpr (Bounded) return ceiling == 0 ? kInfiniteDelay : 0U;
            return 0;
        }
        if (!query.source_net_reachable) return kInfiniteDelay;
        const std::uint16_t source_port = query.source_port;
        const std::uint16_t target_port = query.target_port;
        if (source_port >= source_by_port.size() ||
            target_port >= target_by_port.size()) return kInfiniteDelay;
        const std::int16_t source_class =
            query.minplus_source_class >= 0 &&
                    static_cast<std::size_t>(query.minplus_source_class) <
                        source_slots.size()
            ? query.minplus_source_class
            : source_by_port[source_port];
        const std::int16_t target_class =
            query.minplus_target_class >= 0 &&
                    static_cast<std::size_t>(query.minplus_target_class) <
                        target_ports.size()
            ? query.minplus_target_class
            : target_by_port[target_port];
        if (source_class < 0 || target_class < 0) return kInfiniteDelay;

        const int source_x = query.source_x;
        const int source_y = query.source_y;
        const int target_x = query.target_x;
        const int target_y = query.target_y;
        const int dx = query.dx;
        const int dy = query.dy;
        const Direction horizontal = dx < 0 ? West : East;
        const Direction vertical = dy < 0 ? South : North;
        const std::size_t abs_x = static_cast<std::size_t>(std::abs(dx));
        const std::size_t abs_y = static_cast<std::size_t>(std::abs(dy));
        const std::size_t source_index = static_cast<std::size_t>(source_class);
        const std::size_t target_index = static_cast<std::size_t>(target_class);

        std::uint32_t initial_bound = kInfiniteDelay;
        if constexpr (Bounded) {
            const std::uint64_t additive = static_cast<std::uint64_t>(query.initial_delay) + query.line_delay;
            if (additive >= ceiling) return kInfiniteDelay;
            initial_bound = ceiling - static_cast<std::uint32_t>(additive);
        }
        std::uint32_t best = initial_bound;
        if (!relaxed) {
            // With disjoint directional endpoint states, a zero perpendicular
            // segment cannot change state. The full monotone family therefore
            // reduces exactly to the already-built one-dimensional table.
            if (axis_end_partitioned && (abs_x == 0 || abs_y == 0)) {
                const auto direction = abs_x == 0 ? vertical : horizontal;
                const auto value = axes[direction].to(target_index,
                    abs_x == 0 ? abs_y : abs_x, source_slots[source_index]);
                if (value == kInf16) return kInfiniteDelay;
                if constexpr (Bounded) { if (value >= initial_bound) return kInfiniteDelay; }
                return value + query.initial_delay + query.line_delay;
            }
            best = std::min(best, combine(horizontal, abs_x, vertical, abs_y,
                                         source_index, target_index, best));
            best = std::min(best, combine(vertical, abs_y, horizontal, abs_x,
                                           source_index, target_index, best));
            if constexpr (!TwoOnly) {
            const SplitList& horizontal_candidates = horizontal_splits[abs_x];
            for (std::size_t index = 0;
                 index < horizontal_candidates.count; ++index) {
                const std::size_t split = horizontal_candidates.values[index];
                best = std::min(best, combine_three(
                    horizontal, split, vertical, abs_y,
                    horizontal, abs_x - split, source_index, target_index, best));
            }
            const SplitList& vertical_candidates = vertical_splits[abs_y];
            for (std::size_t index = 0;
                 index < vertical_candidates.count; ++index) {
                const std::size_t split = vertical_candidates.values[index];
                best = std::min(best, combine_three(
                    vertical, split, horizontal, abs_x,
                    vertical, abs_y - split, source_index, target_index, best));
            }
            }
        } else {
            constexpr std::array<std::size_t, 8> detours{
                1, 2, 4, 8, 12, 16, 24, 32};
            const int horizontal_sign = dx < 0 ? -1 : 1;
            const int vertical_sign = dy < 0 ? -1 : 1;
            const Direction reverse_horizontal = opposite(horizontal);
            const Direction reverse_vertical = opposite(vertical);
#if P13_TRIPLE_KERNEL >= 2
            const bool allow_h_forward=abs_y!=0 || !zero_middle_impossible[horizontal][vertical];
            const bool allow_h_reverse=abs_y!=0 || !zero_middle_impossible[reverse_horizontal][vertical];
            const bool allow_v_forward=abs_x!=0 || !zero_middle_impossible[vertical][horizontal];
            const bool allow_v_reverse=abs_x!=0 || !zero_middle_impossible[reverse_vertical][horizontal];
            P13STAT(hoisted,8U*(!allow_h_forward+!allow_h_reverse+!allow_v_forward+!allow_v_reverse));
#else
            constexpr bool allow_h_forward=true,allow_h_reverse=true,allow_v_forward=true,allow_v_reverse=true;
#endif
            for (const std::size_t detour : detours) {
                const int beyond_target_x =
                    target_x + horizontal_sign * static_cast<int>(detour);
                if (allow_h_forward && beyond_target_x >= 0 &&
                    beyond_target_x < static_cast<int>(arch.width()) &&
                    abs_x + detour <= axes[horizontal].maximum) {
                    best = std::min(best, combine_three(
                        horizontal, abs_x + detour,
                        vertical, abs_y,
                        reverse_horizontal, detour,
                        source_index, target_index, best));
                }
                const int before_source_x =
                    source_x - horizontal_sign * static_cast<int>(detour);
                if (allow_h_reverse && before_source_x >= 0 &&
                    before_source_x < static_cast<int>(arch.width()) &&
                    abs_x + detour <= axes[horizontal].maximum) {
                    best = std::min(best, combine_three(
                        reverse_horizontal, detour,
                        vertical, abs_y,
                        horizontal, abs_x + detour,
                        source_index, target_index, best));
                }

                const int beyond_target_y =
                    target_y + vertical_sign * static_cast<int>(detour);
                if (allow_v_forward && beyond_target_y >= 0 &&
                    beyond_target_y < static_cast<int>(arch.height()) &&
                    abs_y + detour <= axes[vertical].maximum) {
                    best = std::min(best, combine_three(
                        vertical, abs_y + detour,
                        horizontal, abs_x,
                        reverse_vertical, detour,
                        source_index, target_index, best));
                }
                const int before_source_y =
                    source_y - vertical_sign * static_cast<int>(detour);
                if (allow_v_reverse && before_source_y >= 0 &&
                    before_source_y < static_cast<int>(arch.height()) &&
                    abs_y + detour <= axes[vertical].maximum) {
                    best = std::min(best, combine_three(
                        reverse_vertical, detour,
                        horizontal, abs_x,
                        vertical, abs_y + detour,
                        source_index, target_index, best));
                }
            }
        }
        if (best == kInfiniteDelay) return best;
        if constexpr (Bounded) {
            if (best >= initial_bound) return kInfiniteDelay;
        }
        return best + query.initial_delay + query.line_delay;
    }

    std::uint32_t predict(std::uint32_t source,
                          std::uint32_t target,
                          bool relaxed) const {
        PreparedQuery query;
        query.source = source;
        query.target = target;
        query.source_port = arch.port_from_node(source);
        query.target_port = arch.port_from_node(target);
        std::tie(query.source_x, query.source_y) = arch.coordinates(source);
        std::tie(query.target_x, query.target_y) = arch.coordinates(target);
        if (arch.search_state_index(source) == kInvalidNode) {
            const std::size_t cell = arch.cell_from_node(source);
            const NetRule* rule = arch.net_from(query.source_port);
            if (rule == nullptr) return kInfiniteDelay;
            const std::uint32_t destination =
                arch.net_destination(cell, rule->slot);
            if (destination == kInvalidNode) return kInfiniteDelay;
            std::tie(query.source_x, query.source_y) = arch.coordinates(destination);
            query.initial_delay = arch.net_delay(cell, rule->slot);
        }
        query.dx = query.target_x - query.source_x;
        query.dy = query.target_y - query.source_y;
        query.line_delay = arch.line_crossing_delay(
            query.source_x, query.source_y,
            query.target_x, query.target_y);
        query.minplus_source_class = source_by_port[query.source_port];
        query.minplus_target_class = target_by_port[query.target_port];
        return predict(query, relaxed);
    }

    std::size_t memory_bytes() const {
        std::size_t result =
            (source_by_port.capacity() + target_by_port.capacity() +
             source_slots.capacity() + target_ports.capacity()) *
            sizeof(std::uint16_t);
        for (const AxisTable& axis : axes) result += axis.memory_bytes();
        for (const TransitionTable& table : transitions) {
            result += table.memory_bytes();
        }
        for (const auto& row : end_to_start) {
            for (const auto& remap : row) {
                result += remap.capacity() * sizeof(std::int16_t);
            }
        }
        for (const auto& masks : join_source_masks) result+=masks.capacity()*sizeof(std::uint64_t);
        for (const auto& pairs : join_tables) for (const auto& table : pairs)
            result+=table.certificates.capacity()*sizeof(JoinCertificate)+table.values.capacity()*sizeof(std::uint16_t)+table.spans.capacity()*sizeof(JoinSpan);
        for(const auto& rows:conditioned_middle)for(const auto& v:rows)result+=v.capacity()*sizeof(std::uint16_t);
        for(const auto& rows:conditioned_to)for(const auto& v:rows)result+=v.capacity()*sizeof(std::uint16_t);
        for(const auto& rows:decoded_first)for(const auto& v:rows)result+=v.entries.capacity()*sizeof(std::uint32_t);
        for(const auto& rows:decoded_middle)for(const auto& v:rows)result+=v.entries.capacity()*sizeof(std::uint32_t);
        return result;
    }

    void require_compute_tables(const char* api) const {
        if(!compute_tables)
            throw std::runtime_error(std::string("traditional min-plus mapping-only compute reached: ")+api);
    }


    const Architecture& arch;
    std::size_t top_k;
    bool compute_tables = true;
    bool axis_end_partitioned = false;
    std::array<bool,4> zero_last_impossible{};
    std::array<std::array<bool,4>,4> zero_middle_impossible{};
    std::array<std::array<std::vector<std::uint16_t>,4>,4> conditioned_middle,conditioned_to;
    std::array<std::array<PredecodedRanks,4>,4> decoded_first,decoded_middle;
#ifdef P13_PROFILE
    struct TripleStats {std::uint64_t calls=0,zero_middle_opportunity=0,zero_last_opportunity=0,zero_pruned=0,old_bound=0,tight_bound=0,first_entries=0,middle_entries=0,hoisted=0;};
    mutable TripleStats triple_stats;
#endif
    std::array<std::vector<std::uint64_t>,4> join_source_masks;
    std::array<std::array<JoinTable,4>,4> join_tables;
#ifdef PANGO_JOIN_PROFILE
    struct JoinStats { std::uint64_t calls=0,zero_first=0,old_bound=0,covered=0,tight_bound=0,empty_mask=0,active_states=0,original_states=0; };
    mutable JoinStats join_stats;
#endif
    std::vector<std::int16_t> source_by_port;
    std::vector<std::int16_t> target_by_port;
    std::vector<std::uint16_t> source_slots;
    std::vector<std::uint16_t> target_ports;
    std::vector<SplitList> horizontal_splits;
    std::vector<SplitList> vertical_splits;
    std::array<AxisTable, 4> axes;
    std::array<TransitionTable, 4> transitions;
    std::array<std::array<std::vector<std::int16_t>, 4>, 4> end_to_start;
};

TraditionalMinPlus::TraditionalMinPlus(
    const Architecture& architecture,
    const std::vector<std::uint16_t>& source_ports,
    const std::vector<std::uint16_t>& target_ports,
    std::size_t top_k,
    MinPlusBuild build)
    : impl_(std::make_unique<Impl>(architecture, source_ports,
                                  target_ports, top_k, build)) {}

TraditionalMinPlus::~TraditionalMinPlus() = default;
TraditionalMinPlus::TraditionalMinPlus(TraditionalMinPlus&&) noexcept = default;
TraditionalMinPlus& TraditionalMinPlus::operator=(TraditionalMinPlus&&) noexcept = default;

std::uint32_t TraditionalMinPlus::predict(std::uint32_t source,
                                           std::uint32_t target) const {
    impl_->require_compute_tables("predict");
    return impl_->predict(source, target, false);
}

std::uint32_t TraditionalMinPlus::predict_prepared(
    const PreparedQuery& query) const {
    impl_->require_compute_tables("predict_prepared");
    return impl_->predict(query, false);
}

std::uint32_t TraditionalMinPlus::predict_below_prepared(
    const PreparedQuery& query, std::uint32_t ceiling) const {
    impl_->require_compute_tables("predict_below_prepared");
    return impl_->predict<true>(query, false, ceiling);
}

std::uint32_t TraditionalMinPlus::predict_two_turn_below_prepared(
    const PreparedQuery& query, std::uint32_t ceiling) const {
    impl_->require_compute_tables("predict_two_turn_below_prepared");
    return impl_->predict<true, true>(query, false, ceiling);
}

std::uint32_t TraditionalMinPlus::predict_relaxed(
    std::uint32_t source,
    std::uint32_t target) const {
    impl_->require_compute_tables("predict_relaxed");
    return impl_->predict(source, target, true);
}

std::uint32_t TraditionalMinPlus::predict_relaxed_prepared(
    const PreparedQuery& query) const {
    impl_->require_compute_tables("predict_relaxed_prepared");
    return impl_->predict(query, true);
}

std::uint32_t TraditionalMinPlus::predict_three_turn_candidates(
    std::uint32_t source,
    std::uint32_t target) const {
    impl_->require_compute_tables("predict_three_turn_candidates");
    return impl_->predict_three_turn_candidates(source, target);
}

#ifdef PANGO_ROUTE_TEMPLATE_DIAGNOSTICS
RouteTemplateDiagnostics TraditionalMinPlus::diagnose_route_templates(
    const PreparedQuery& query) const {
    impl_->require_compute_tables("diagnose_route_templates");
    return impl_->diagnose_route_templates(query);
}
#endif

#ifdef PANGO_PERIODIC_CORE_DIAGNOSTICS
PeriodicCoreDiagnostics TraditionalMinPlus::diagnose_periodic_core(
    const PreparedQuery& query,
    int dx_adjust,
    int dy_adjust) const {
    impl_->require_compute_tables("diagnose_periodic_core");
    return impl_->diagnose_periodic_core(query, dx_adjust, dy_adjust);
}

std::uint32_t TraditionalMinPlus::diagnose_periodic_core_by_class(
    std::size_t source_class,
    std::size_t target_class,
    int dx,
    int dy) const {
    impl_->require_compute_tables("diagnose_periodic_core_by_class");
    return impl_->diagnose_periodic_core_by_class(
        source_class, target_class, dx, dy);
}
#endif

std::size_t TraditionalMinPlus::memory_bytes() const {
    return impl_->memory_bytes();
}

bool TraditionalMinPlus::has_compute_tables() const {
    return impl_->compute_tables;
}

std::size_t TraditionalMinPlus::source_class_count() const {
    return impl_->source_slots.size();
}

std::size_t TraditionalMinPlus::target_class_count() const {
    return impl_->target_ports.size();
}

std::int16_t TraditionalMinPlus::source_class_for_port(
    std::uint16_t port) const {
    return port < impl_->source_by_port.size() ? impl_->source_by_port[port] : -1;
}

std::int16_t TraditionalMinPlus::target_class_for_port(
    std::uint16_t port) const {
    return port < impl_->target_by_port.size() ? impl_->target_by_port[port] : -1;
}

std::uint16_t TraditionalMinPlus::source_slot_for_class(
    std::size_t source_class) const {
    if (source_class >= impl_->source_slots.size()) {
        throw std::out_of_range("min-plus source class out of range");
    }
    return impl_->source_slots[source_class];
}

std::uint16_t TraditionalMinPlus::target_port_for_class(
    std::size_t target_class) const {
    if (target_class >= impl_->target_ports.size()) {
        throw std::out_of_range("min-plus target class out of range");
    }
    return impl_->target_ports[target_class];
}


} // namespace pango
