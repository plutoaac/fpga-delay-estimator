#pragma once
// C100 compact kernel: drop-in replacement of the P49 P32Kernel interface that
// needs no large shipped model.
//
//   core(sc, tc, d) = min over I-port hubs h with an Arc h->tc of
//                     T(sc, h, d) + arc(h, tc)
//
// * |dy| <= kBandY: T is the EXACT translation-invariant core distance,
//   generated at start-up from the architecture (c100_band.hpp) and stored as
//   one 162-byte hub row per (source class, dx, dy).  Rows within the inner
//   square keep full 16-bit values; outer rows keep an 8-bit offset to the row
//   minimum (saturated at 255, see REPORT for the measured effect).
// * |dy| >  kBandY: exact band value of the last in-band row of the same
//   12-row phase plus a fitted piecewise-linear growth shared by an x class
//   (offline teacher: exact full-domain tables; tools/farbuild2.cpp for
//   C100FAR2, tools/farbuild3.cpp for C100FAR3).  This part is an
//   approximation, not a bound.
//
// Endpoint normalisation, mandatory first/last Nets, monotone Line fee, the
// P45 lower-bound atlas and the P38/P49 crossable-Block branch are inherited
// from P49. P44 certificates are optional and OFF in C100; this is not output
// equivalence to P49. The P45 atlas is applied as
// max(core, near_nominal + delta) with the unchanged P49 assets and gate; its
// value does not depend on the C100 core.  Its lower-bound property is the P49
// design claim (quotient-graph bound) and is not re-proven here; the exact band
// core is a lower bound of the real core only under the argument in REPORT.md
// (every real edge has a translation-invariant counterpart of equal cost; the
// Block jump is never a shortcut).  C100_P45_OFF=1 disables the floor
// (diagnostic).
//
// Immutable architecture data only: no request/result memoisation.
// R168 (default OFF) stores only |dx|<=59 and extends target values from
// fixed phase-10 anchors. Its cropped search may change even inner values;
// the original exact-band claims above do not apply to that approximation.
#include "pango_graph.hpp"
#include "fast43_runtime.hpp"
#include "hard10_batch_base_mode.hpp"
#ifndef R212_STRIP_HUB
#define R212_STRIP_HUB 0
#endif
#ifndef R212_STRIP_HUB_COLUMNS
#define R212_STRIP_HUB_COLUMNS 2
#endif
#ifndef R212_STRIP_HUB_SKIP
#define R212_STRIP_HUB_SKIP 0
#endif
#ifndef R212_STRIP_HUB_COUNT
#define R212_STRIP_HUB_COUNT 0
#endif
#ifndef R212_STRIP_HUB_R0
#define R212_STRIP_HUB_R0 18
#endif
#ifndef R212_SCALAR_BURST
#if R212_STRIP_HUB && defined(__BMI2__)
#define R212_SCALAR_BURST 1
#else
#define R212_SCALAR_BURST 0
#endif
#endif
#ifndef R212_TILE_ARITHMETIC
#define R212_TILE_ARITHMETIC R212_SCALAR_BURST
#endif
#ifndef R212_INNER_FLOOR
#define R212_INNER_FLOOR R212_TILE_ARITHMETIC
#endif
#ifndef R212_BAND_HUB
#define R212_BAND_HUB R212_TILE_ARITHMETIC
#endif
#ifndef R212_BAND_HUB_SUM
#define R212_BAND_HUB_SUM 100
#endif
#ifndef R212_BAND_HUB_OPEN_ROWS
#define R212_BAND_HUB_OPEN_ROWS 3
#endif
#ifndef R212_BAND_HUB_COLUMN_MAX
#define R212_BAND_HUB_COLUMN_MAX 29
#endif
#ifndef R212_BAND_HUB_MARGIN
#define R212_BAND_HUB_MARGIN 64
#endif
#ifndef R212_BAND_HUB_COUNT
#define R212_BAND_HUB_COUNT 0
#endif
#ifndef R212_STRIP_HUB_LEAD
#define R212_STRIP_HUB_LEAD 2
#endif
#ifndef R212_EMIT_INLINE
#define R212_EMIT_INLINE 0
#endif
#ifndef R212_G_STAY
#define R212_G_STAY 0
#endif
#include "sha256.hpp"
#include "c100_model_identity.hpp"
#include "p32_identity.hpp"
#ifndef C100_RAW_WRITER
// Raw-buffer row writer in the P43 compact stream (p43_stream.inc).
#define C100_RAW_WRITER 1
#endif
#ifndef C100_GEOMETRY_COMPUTE
// Endpoint Net geometry computed from small tables instead of P49's 8.4 MB
// cell x Net-group table (identical words; see init_geometry()).
#define C100_GEOMETRY_COMPUTE 1
#endif
#ifndef C100_P44_CERTS
// P44 near/Line certificates: redundant with the exact band core on every
// labelled set (1 of 1,364,800 outputs differs without them); off by default.
#define C100_P44_CERTS 0
#endif
#if C100_P44_CERTS
#include "p44_near_factor.hpp"
#include "p44_line_certificate.hpp"
#endif
#include "p45_lower_bound.hpp"
#include "c100_band.hpp"
#ifndef C100_PATH_ENDPOINT_BOUND
#define C100_PATH_ENDPOINT_BOUND 0
#endif
#ifndef C100_PATH_FRONTIER_BUDGET
#define C100_PATH_FRONTIER_BUDGET 0
#endif
#ifndef C100_ENDPOINT_STATE_GATE
#define C100_ENDPOINT_STATE_GATE 0
#endif
#if C100_ENDPOINT_STATE_GATE && (!C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET)
#error "C100 endpoint state gate is an E0-only development profile"
#endif
#if C100_ENDPOINT_STATE_GATE
#include "c100_endpoint_state_gate.hpp"
#endif
#ifndef C100_PATH_DEFERRED
#define C100_PATH_DEFERRED 0
#endif
#ifndef C100_LASTNET_PROFILE
#define C100_LASTNET_PROFILE 0
#endif
#ifndef C100_LASTNET_COUNTERS
#define C100_LASTNET_COUNTERS 0
#endif
#ifndef C100_LASTNET_ISOLATE
#define C100_LASTNET_ISOLATE 0
#endif
#ifndef C100_LASTNET_ZERO_EFFECT
#define C100_LASTNET_ZERO_EFFECT 0
#endif
#ifndef C100_THRESHOLD_EVENT
#define C100_THRESHOLD_EVENT 0
#endif
#ifndef C100_CROSSING_TRANSFER
#define C100_CROSSING_TRANSFER 0
#endif
#if C100_CROSSING_TRANSFER && (C100_THRESHOLD_EVENT || C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET || C100_ENDPOINT_STATE_GATE || C100_PATH_DEFERRED || C100_LASTNET_PROFILE || C100_LASTNET_COUNTERS || C100_LASTNET_ISOLATE || C100_LASTNET_ZERO_EFFECT)
#error "Crossing transfer is a separate research profile"
#endif
#if C100_CROSSING_TRANSFER
#include "c100_crossing_transfer.hpp"
#endif
#if C100_THRESHOLD_EVENT && (C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET || C100_ENDPOINT_STATE_GATE || C100_PATH_DEFERRED || C100_LASTNET_PROFILE || C100_LASTNET_COUNTERS || C100_LASTNET_ISOLATE || C100_LASTNET_ZERO_EFFECT)
#error "Threshold event is a separate research profile from endpoint/frontier/last-Net paths"
#endif
#if C100_THRESHOLD_EVENT
#include "c100_threshold_event.hpp"
#endif
#if C100_LASTNET_COUNTERS && !C100_LASTNET_PROFILE
#error "Last-Net counters require the separate last-Net profile"
#endif
#if C100_LASTNET_ISOLATE && !C100_LASTNET_PROFILE
#error "Last-Net function isolation requires the last-Net profile"
#endif
#if C100_LASTNET_ZERO_EFFECT && !C100_LASTNET_PROFILE
#error "Last-Net zero-effect certificate requires the last-Net profile"
#endif
#if C100_LASTNET_PROFILE
#if C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET
#error "Last-Net profile prototype is separate from online path bounds"
#endif
#include "c100_lastnet_profile.hpp"
#endif
#if C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET
#include "c100_path_endpoint.hpp"
#endif
#include <array>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <tuple>
#include <vector>
#ifndef C100_SHARED_TC
#define C100_SHARED_TC 0
#endif
#ifndef C100_HORIZONTAL_HALF_BAND
#define C100_HORIZONTAL_HALF_BAND 0
#endif
#if C100_HORIZONTAL_HALF_BAND != 0 && C100_HORIZONTAL_HALF_BAND != 1
#error "C100_HORIZONTAL_HALF_BAND must be 0 or 1"
#endif
#ifndef C100_HORIZONTAL_COEFF
#define C100_HORIZONTAL_COEFF 0
#endif
#if C100_HORIZONTAL_COEFF != 0 && C100_HORIZONTAL_COEFF != 1
#error "C100_HORIZONTAL_COEFF must be 0 or 1"
#endif
#if C100_HORIZONTAL_COEFF && !C100_HORIZONTAL_HALF_BAND
#error "R170 requires C100_HORIZONTAL_HALF_BAND=1"
#endif
#ifndef C100_COEFF16_BIASED
#define C100_COEFF16_BIASED 0
#endif
#if C100_COEFF16_BIASED != 0 && C100_COEFF16_BIASED != 1
#error "C100_COEFF16_BIASED must be 0 or 1"
#endif
#if C100_SHARED_TC != 0 && C100_SHARED_TC != 1
#error "C100_SHARED_TC must be 0 or 1"
#endif
#if C100_SHARED_TC && C100_CROSSING_TRANSFER == 1 && C100_CROSSING_DUALITY == 2 && \
    !C100_LASTNET_PROFILE && !C100_LASTNET_COUNTERS && !C100_LASTNET_ISOLATE && \
    !C100_LASTNET_ZERO_EFFECT && !C100_THRESHOLD_EVENT && !C100_PATH_ENDPOINT_BOUND && \
    !C100_PATH_FRONTIER_BUDGET && !C100_PATH_DEFERRED && !C100_ENDPOINT_STATE_GATE && !C100_P44_CERTS && \
    !defined(P13_PHASE_PROFILE) && !defined(P14_INPUT_PROFILE) && !defined(P15_TRACE)
#define C100_SHARED_TC_SUPPORTED 1
#include "c100_shared_tc.hpp"
#else
#define C100_SHARED_TC_SUPPORTED 0
#endif
#ifndef C100_FAR_EDGE_COEFF_RECORD
#define C100_FAR_EDGE_COEFF_RECORD 0
#endif
#if C100_FAR_EDGE_COEFF_RECORD != 0 && C100_FAR_EDGE_COEFF_RECORD != 1
#error "C100_FAR_EDGE_COEFF_RECORD must be 0 or 1"
#endif
// Other compile profiles retain their original representation and preparation.
#define C100_FAR_EDGE_COEFF_RECORD_SUPPORTED (C100_FAR_EDGE_COEFF_RECORD && C100_SHARED_TC_SUPPORTED && C100_HORIZONTAL_HALF_BAND && C100_COEFF16_BIASED)
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
#include "c100_far_edge_coeff_record.hpp"
#endif
#ifndef C100_UNIFIED_COST_OWNER
#define C100_UNIFIED_COST_OWNER 0
#endif
#if defined(C100_COMPACT77_C16) && C100_COMPACT77_C16 && (!C100_UNIFIED_COST_OWNER || !C100_MAIN_PACKED10 || !C100_COEFF16_BIASED || !C100_FAR_EDGE_COEFF_RECORD_SUPPORTED)
#error "compact77 C16 requires the selected unified FF556/packed10/biased-C16 profile"
#endif
#if C100_UNIFIED_COST_OWNER
#if !C100_MAIN_PACKED10 || !C100_FAR_EDGE_COEFF_RECORD_SUPPORTED || !C100_COEFF16_BIASED
#error "unified owner requires packed10, FF556 and full biased C16"
#endif
#include "c100_unified_cost_owner.hpp"
#endif
#if C100_MAIN_PACKED10
#if !C100_SHARED_TC_SUPPORTED
#error "main_packed10 requires the shared-TC representation"
#endif
#include "c100_main_packed10.hpp"
#endif
#ifndef C100_VERTICAL_PORT_STATE
#define C100_VERTICAL_PORT_STATE 0
#endif
#if C100_VERTICAL_PORT_STATE != 0 && C100_VERTICAL_PORT_STATE != 1
#error "C100_VERTICAL_PORT_STATE must be 0 or 1"
#endif
#ifndef C100_VERTICAL_KEEP_BASE
#define C100_VERTICAL_KEEP_BASE 0
#endif
#if C100_VERTICAL_KEEP_BASE != 0 && C100_VERTICAL_KEEP_BASE != 1
#error "C100_VERTICAL_KEEP_BASE must be 0 or 1"
#endif
#if C100_VERTICAL_KEEP_BASE && !C100_VERTICAL_PORT_STATE
#error "R138 requires C100_VERTICAL_PORT_STATE=1"
#endif
#if C100_VERTICAL_PORT_STATE && !C100_SHARED_TC_SUPPORTED
#error "R137 requires the ordinary R130 shared TC crossing1/duality2 profile"
#endif
#if C100_VERTICAL_PORT_STATE
#include "c100_vertical_port_state.hpp"
#endif
#ifndef C100_NEAR_WINNER_STATE
#define C100_NEAR_WINNER_STATE 0
#endif
#if C100_NEAR_WINNER_STATE != 0 && C100_NEAR_WINNER_STATE != 1
#error "C100_NEAR_WINNER_STATE must be 0 or 1"
#endif
#if C100_NEAR_WINNER_STATE && !C100_SHARED_TC_SUPPORTED
#error "R139 requires the ordinary R130 shared TC profile"
#endif
#ifndef C100_NEAR_WINNER_LINE_EXCESS
#define C100_NEAR_WINNER_LINE_EXCESS 0
#endif
#if C100_NEAR_WINNER_LINE_EXCESS != 0 && C100_NEAR_WINNER_LINE_EXCESS != 1
#error "C100_NEAR_WINNER_LINE_EXCESS must be 0 or 1"
#endif
#if C100_NEAR_WINNER_LINE_EXCESS && !C100_NEAR_WINNER_STATE
#error "R140 requires C100_NEAR_WINNER_STATE=1"
#endif
#if C100_NEAR_WINNER_STATE
#include "c100_near_winner_state.hpp"
#include "c100_local_proposal_order.hpp"
#endif
#ifndef C100_BATCH_CORRECTION_PLAN
#define C100_BATCH_CORRECTION_PLAN 0
#endif
#if C100_BATCH_CORRECTION_PLAN != 0 && C100_BATCH_CORRECTION_PLAN != 1
#error "C100_BATCH_CORRECTION_PLAN must be 0 or 1"
#endif
#ifndef C100_MANDATORY_CUT
#define C100_MANDATORY_CUT 0
#endif
#if C100_MANDATORY_CUT != 0 && C100_MANDATORY_CUT != 1
#error "C100_MANDATORY_CUT must be 0 or 1"
#endif
#if C100_MANDATORY_CUT
#if !C100_VERTICAL_PORT_STATE || !C100_VERTICAL_KEEP_BASE || !C100_NEAR_WINNER_STATE || !C100_NEAR_WINNER_LINE_EXCESS || !C100_GEOMETRY_COMPUTE
#error "R146 requires the complete frozen R140 geometry profile"
#endif
#include "c100_mandatory_cut.hpp"
#endif
#ifndef C100_HALF_BAND_BATCH
#define C100_HALF_BAND_BATCH 0
#endif
#if C100_HALF_BAND_BATCH != 0 && C100_HALF_BAND_BATCH != 1
#error "C100_HALF_BAND_BATCH must be 0 or 1"
#endif
// One fixed R186 integration; parent R170 has no batch front end.
#ifndef C100_BATCH_PREPARE
#define C100_BATCH_PREPARE C100_HALF_BAND_BATCH
#endif
#ifndef C100_BATCH_DESCRIPTOR
#define C100_BATCH_DESCRIPTOR C100_HALF_BAND_BATCH
#endif
#ifndef C100_BATCH_NORMALIZED
#define C100_BATCH_NORMALIZED C100_HALF_BAND_BATCH
#endif
#if C100_HALF_BAND_BATCH && (C100_BATCH_PREPARE != 1 || C100_BATCH_DESCRIPTOR != 1 || C100_BATCH_NORMALIZED != 1)
#error "R186 requires all three fixed batch stages"
#endif
#if !C100_HALF_BAND_BATCH && (C100_BATCH_PREPARE || C100_BATCH_DESCRIPTOR || C100_BATCH_NORMALIZED)
#error "Batch options on R186 require C100_HALF_BAND_BATCH=1"
#endif
#if C100_HALF_BAND_BATCH && (!C100_HORIZONTAL_HALF_BAND || !C100_HORIZONTAL_COEFF || \
    !C100_SHARED_TC_SUPPORTED || !C100_MANDATORY_CUT || !defined(__GNUC__) || \
    defined(__clang__) || __GNUC__ != 11 || __cplusplus != 201703L || !defined(__x86_64__))
#error "R186 requires original R170 half-band coefficients and GCC11/C++17 x86-64"
#endif
#if C100_BATCH_CORRECTION_PLAN && !C100_HALF_BAND_BATCH
#error "R188 requires the complete R186 half-band batch profile"
#endif
#define C100_BATCH_PREPARE_SUPPORTED C100_HALF_BAND_BATCH
#define C100_BATCH_DESCRIPTOR_SUPPORTED C100_HALF_BAND_BATCH
#ifndef C100_FIELD_PIPELINE
#define C100_FIELD_PIPELINE 0
#endif
#if C100_FIELD_PIPELINE != 0 && C100_FIELD_PIPELINE != 1
#error "C100_FIELD_PIPELINE must be 0 or 1"
#endif
#if C100_FIELD_PIPELINE && (!C100_BATCH_CORRECTION_PLAN || !defined(P49_SPLIT_CONSUME) || !defined(P43_PIPELINE))
#error "R194 requires the full R188 compact pipeline and split consume"
#endif
#if C100_COEFF16_BIASED && (!C100_HORIZONTAL_HALF_BAND || !C100_HORIZONTAL_COEFF || \
    !C100_SHARED_TC_SUPPORTED || !C100_HALF_BAND_BATCH || !C100_FIELD_PIPELINE)
#error "R212 requires the complete original R194 stored59/field profile"
#endif
#include "c100_target_donor_mode.hpp"
#if defined(__linux__)
#include <sys/mman.h>
#endif

#ifndef C100_BAND_Y
#define C100_BAND_Y 50
#endif
#if (C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET) && C100_BAND_Y < 50
#error "Physical endpoint bounds require an exact band at least 50 rows wide"
#endif
#if defined(C100_DISPATCH_TARGET)
#define C100_ISA_NAME "x86-64-v3"
#else
#define C100_ISA_NAME "x86-64"
#endif
#ifndef C100_INNER
#define C100_INNER 16
#endif
// Window margins of the startup band search. 16,20 matches the full-domain Dijkstra everywhere.
// Stored rows now end at |dx| 59, and 12,12 raises 9894 of 400M hub entries against 16,20 and lowers none.
#ifndef C100_MARGIN_X
#define C100_MARGIN_X 12
#endif
#ifndef C100_MARGIN_Y
#define C100_MARGIN_Y 12
#endif
#if C100_HORIZONTAL_HALF_BAND && (!C100_SHARED_TC_SUPPORTED || !C100_MANDATORY_CUT || C100_BAND_Y != 50 || C100_INNER != 16 || C100_MARGIN_X > 16 || C100_MARGIN_Y > 20)
#error "R168 requires the complete R158 shared-TC/mandatory-cut profile and frozen Y/inner/margins"
#endif
#if !defined(P38_FULL_DOMAIN) || !defined(P42_GEOMETRY_FACTS) || !defined(P43_DUAL_GEOMETRY) || \
    !defined(P44_NEAR_CERT) || !defined(P44_LINE_CERT) || !defined(P45_LOWER_BOUND) || \
    !defined(P45_LOWER_NOMINAL) || !defined(P38_DEFECT_G) || !defined(P49_DEFECT_ROW_COST)
#error "C100 kernel keeps the frozen P49 endpoint/certificate configuration"
#endif

namespace pango {
// std::allocator variant whose value-less construct() default-initialises:
// resize() of a vector of bytes then leaves the memory to be written later.
template <class T>
struct C100DefaultInitAllocator : std::allocator<T> {
    template <class U> struct rebind { using other = C100DefaultInitAllocator<U>; };
    C100DefaultInitAllocator() = default;
    template <class U> C100DefaultInitAllocator(const C100DefaultInitAllocator<U>&) noexcept {}
    template <class U> void construct(U* p) noexcept(std::is_nothrow_default_constructible<U>::value) { ::new (static_cast<void*>(p)) U; }
    template <class U, class... A> void construct(U* p, A&&... a) { ::new (static_cast<void*>(p)) U(std::forward<A>(a)...); }
};

// Linux only: ask for transparent huge pages on a large random-access table
// before its first touch (the default-initialising allocator leaves the pages
// untouched), to cut TLB misses of the random row / edge / far accesses.
// C100_NO_HUGEPAGE=1 disables it.  NOTE: added in the Windows round; not
// compiled or measured on Linux yet.  No-op on other systems.
inline void c100_hint_huge_pages(void* data, std::size_t bytes) {
#if defined(__linux__) && defined(MADV_HUGEPAGE)
    const std::uintptr_t huge = std::uintptr_t(1) << 21;
    const std::uintptr_t begin = (reinterpret_cast<std::uintptr_t>(data) + huge - 1) & ~(huge - 1);
    const std::uintptr_t end = (reinterpret_cast<std::uintptr_t>(data) + bytes) & ~(huge - 1);
    if (end > begin && std::getenv("C100_NO_HUGEPAGE") == nullptr)
        (void)madvise(reinterpret_cast<void*>(begin), end - begin, MADV_HUGEPAGE);
#else
    (void)data;
    (void)bytes;
#endif
}

class P32Kernel {
  public:
    static constexpr int kBandY = C100_BAND_Y, kBandX = C100_HORIZONTAL_HALF_BAND ? 59 : 119, kInner = C100_INNER;
    static constexpr int kQueryX = 119, kQueryCols = 2 * kQueryX + 1;
    static constexpr int kRows = 2 * kBandY + 1, kCols = 2 * kBandX + 1, kInnerSide = 2 * kInner + 1;
    static constexpr unsigned kHubs = 160, kRowBytes = 2 + kHubs, kInnerRowBytes = 2 * kHubs;
    static constexpr std::uint32_t kResolved = 0xffffffffU;
#if C100_HORIZONTAL_HALF_BAND
    static std::uint32_t finite_delay_sum(std::uint32_t a,std::uint32_t b) {
        if(a==kInfiniteDelay || b==kInfiniteDelay)return kInfiniteDelay;
        const std::uint64_t value=std::uint64_t(a)+b;
        return value>=kInfiniteDelay?kInfiniteDelay:static_cast<std::uint32_t>(value);
    }
    static std::uint32_t finite_geometry_value(std::uint32_t core,std::uint32_t additive,int correction) {
        if(core==kInfiniteDelay || additive==kInfiniteDelay)return kInfiniteDelay;
        const std::int64_t value=std::int64_t(core)+additive+correction;
        if(value<0)throw std::runtime_error("R168 negative corrected delay");
        return std::uint64_t(value)>=kInfiniteDelay?kInfiniteDelay:static_cast<std::uint32_t>(value);
    }
#endif

    struct PreparedAccess {
        std::uint32_t row = kResolved;            // physical row, bit31 edge, R168 bit30 extension; kResolved = complete value
        std::uint32_t additive_or_value = 0;
        std::uint32_t ray = 0;                    // far growth offset; deferred band: packed normalized source x/y
        std::uint32_t second_row = kResolved;     // band: contracted crossable-Block row; far: edge-base index
        std::uint32_t defect_detour = kInfiniteDelay;
        std::uint16_t tc = 0;
        std::uint16_t lower = 0;                  // P45 lower bound of the core distance, 0 = none
        std::uint16_t periods = 0;                // 12-row periods beyond the band edge
        std::uint16_t sref = 0;                   // far slope; deferred band: source class bits0..7, gate flags bits8/9
        std::uint32_t edge = 0;                   // far edge offset; deferred band: packed normalized target x/y
        std::uint32_t block = kNoBlock;           // Block-correction table entry (kNoBlock: sentinel 0)
    };
    // cross table (8,000) | strip table (4,800) | sentinel entry holding 0
    static constexpr std::uint32_t kBlockCross = 2 * 4 * 5 * 4 * 5 * 10, kBlockStrip = 2 * 2 * 2 * 3 * 5 * 4 * 10;
    static constexpr std::uint32_t kNoBlock = kBlockCross + kBlockStrip;
    static_assert(sizeof(PreparedAccess) == 36, "C100 bounded descriptor");

    P32Kernel(const Architecture& a, const std::filesystem::path& arch, const char* far_file) {
#if C100_MANDATORY_CUT && !R212_STRIP_HUB
        // Reject missing configuration or a wrong-size asset before band work.
        (void)C100MandatoryCut::required_path();
#endif
        const auto started = std::chrono::steady_clock::now();
        // Bind externally loaded trained models before parsing/allocating their
        // layouts. FNV diagnostics alone were not an integrity check in v14.
        c100identity::verify_models(far_file);
        const auto model_identity_done = std::chrono::steady_clock::now();
        std::cerr << "[c100] model_identity_sha256=verified model_identity_seconds="
                  << std::chrono::duration<double>(model_identity_done - started).count() << '\n';
        if (a.port_count() != 496 || a.search_state_port_count() != 208)
            throw std::runtime_error("C100 architecture dimensions");
        if (a.width() != 120 || a.height() != 550) throw std::runtime_error("C100 device size");
        load_defect(a);
        init_geometry(a);
        for (const auto& item : p32identity::arch_files)
            if (sha256_hex(sha256_file(arch / item.first)) != item.second)
                throw std::runtime_error("C100 architecture SHA mismatch");
        for (unsigned p = 0; p < 496; ++p) {
            const bool persistent = a.is_search_state_port(p);
            if (persistent && (!a.reverse_arcs_from(p).empty() || a.net_from(p) != nullptr))
                throw std::runtime_error("C100 canonical partition contract");
            if (!persistent && (!a.arcs_from(p).empty() || a.reverse_net_to(p) != nullptr))
                throw std::runtime_error("C100 terminal partition contract");
            if (const auto* n = a.net_from(p); n && (!a.is_search_state_port(n->target_port) || persistent))
                throw std::runtime_error("C100 Net endpoint contract");
            for (const auto& edge : a.arcs_from(p))
                if (!persistent || a.is_search_state_port(edge.target_port))
                    throw std::runtime_error("C100 Arc endpoint contract");
        }
        target_.fill(-1);
        unsigned s = 0, t = 0;
        for (unsigned p = 0; p < 496; ++p) {
            if (a.is_search_state_port(p)) {
                if (s >= 208 || p != p32identity::canonical[s]) throw std::runtime_error("C100 source order mismatch");
                source_[s++] = static_cast<std::uint16_t>(p);
            } else {
                target_[p] = static_cast<std::int16_t>(t++);
            }
        }
        if (s != 208 || t != 288) throw std::runtime_error("C100 endpoint map count");
        unsigned min_arc = 65535;
        for (unsigned p = 0; p < 496; ++p)
            for (const auto& edge : a.arcs_from(p)) min_arc = std::min(min_arc, unsigned(edge.delay));
        if (min_arc != 48) throw std::runtime_error("C100 Arc lower bound mismatch");
        // A direct same-cell Arc beats every other route: any alternative needs
        // at least two nonzero Nets and three Arcs (>= 3*48).
        const unsigned direct_arc_limit = 3 * min_arc;
        short_arc_certificate_.assign(208 * 288, 0);
        for (unsigned sc = 0; sc < 208; ++sc)
            for (const auto& edge : a.arcs_from(source_[sc])) {
                const int tc = target_[edge.target_port];
                if (tc < 0 || edge.delay > direct_arc_limit) continue;
                auto& best = short_arc_certificate_[sc * 288 + unsigned(tc)];
                if (!best || edge.delay < best) best = static_cast<std::uint8_t>(edge.delay);
            }
#if C100_P44_CERTS
        line_certificate_.load(a);
        near_certificate_.load(a);
#endif
        lower_bound_.load();
#if P45_NEAR_DIRECT
        lower_bound_.build_near([&](unsigned sc,int& dx,int& dy) {
            if(const auto* n=a.reverse_net_to(source_[sc])){dx=n->delta_x;dy=n->delta_y;}
        });
#endif
        p45_enabled_ = std::getenv("C100_P45_OFF") == nullptr;
        p44_near_enabled_ = std::getenv("C100_P44_NEAR_OFF") == nullptr;   // diagnostics only
        p44_line_enabled_ = std::getenv("C100_P44_LINE_OFF") == nullptr;
        build_core_graph(a);
#if C100_LASTNET_PROFILE
        lastnet_.load(a,std::filesystem::path(far_file).parent_path()/"lastnet.bin");
#if C100_LASTNET_COUNTERS
        lastnet_pair_counts_.assign(2773U*288U,0);
#endif
#if C100_LASTNET_COUNTERS || C100_LASTNET_ZERO_EFFECT
        std::array<unsigned,160> groups{};std::vector<std::pair<int,int>> moves;
        for(unsigned h=0;h<160;++h) {
            auto n=a.reverse_net_to(source_[graph_.src_of_hub[h]]);
            if(!n)throw std::runtime_error("last-Net mask hub has no incoming Net");
            auto move=std::make_pair(int(n->delta_x),int(n->delta_y));
            auto found=std::find(moves.begin(),moves.end(),move);
            if(found==moves.end()){groups[h]=unsigned(moves.size());moves.push_back(move);}else groups[h]=unsigned(found-moves.begin());
        }
        if(moves.size()!=16)throw std::runtime_error("last-Net mask group count");
        for(unsigned p=0;p<2773;++p)for(unsigned h=0;h<160;++h)if(lastnet_.row16(p)[h])lastnet_nonzero_masks_[p]|=std::uint16_t(1U<<groups[h]);
        for(unsigned t=0;t<288;++t)for(unsigned i=0;i<in_[t].count;++i)if(in_[t].delay[i]!=65535U)lastnet_target_masks_[t]|=std::uint16_t(1U<<groups[in_[t].hub[i]]);
        for(auto mask:lastnet_target_masks_)if(!mask)throw std::runtime_error("last-Net target has no hub Arc");
#endif
#endif
#if C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET
        path_endpoints_.load(a);
#endif
#if C100_ENDPOINT_STATE_GATE
        endpoint_state_gate_.load(a);
        std::cerr << "[c100-state-gate] raw_bytes=" << endpoint_state_gate_.raw_bytes() << '\n';
#endif
#if defined(__GNUC__) || defined(__clang__)
        __builtin_cpu_init();
        row_avx2_ = __builtin_cpu_supports("avx2") != 0 && std::getenv("C100_ROW_SCALAR") == nullptr;
#endif
        prepare_far_layout(far_file);  // class map -> merged far blocks (edge bytes + growth records)
#if C100_HORIZONTAL_HALF_BAND
        // A compact arena cannot be consumed by the legacy physical-offset
        // path. Reject unsupported configurations before solving or querying.
        if(!shared_tc_active_)throw std::runtime_error("R168 requires active shared TC (AVX2, FAR3, no logic accumulator)");
        std::cerr<<"[c100-r168] horizontal_half_band=1 query_radius="<<kQueryX
                 <<" stored_radius="<<kBandX<<" extension_phase=10 anchors=40..49,50..59 numerical_not_bound=1\n";
#endif
#if C100_NEAR_WINNER_STATE
        // Both the active donor and its scalar-reference batch planner read
        // proposals. Public QA uses presence semantics, including value "0".
        const bool proposal_required=R212_TARGET_DONOR_BATCH_REPAIR ||
            std::getenv("R212_TARGET_LOCAL_NOOP_VERIFY_PUBLIC")!=nullptr;
        if(shared_tc_active_ && geo_fast_) {
            const auto reverse=[&](int x,int y,int dx,int dy){return geo_reverse(x,y,dx,dy);};
            near_winner_state_.initialize(a,source_,target_,graph_.src_of_hub,in_,reverse);
            if(proposal_required)local_proposal_order_.initialize();
        }
#endif
        build_band();                  // peak: arena + logic accumulators
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        // BandSolver and packing scratch are gone; this precedes C16/crossing.
        finish_far_edge_coeff_record_layout();
#endif
#if C100_NEAR_WINNER_STATE
        local_proposal_order_.finish();
        const auto& local_order=near_winner_state_.local_group_order();
        const auto& target_index=near_winner_state_.local_target_order();
        std::cerr<<"[r212-local-group-index] ready="<<(local_order.ready()&&target_index.ready())
            <<" order_bytes="<<local_order.order_bytes()<<" index_bytes="<<target_index.index_bytes()
            <<" object_bytes="<<(local_order.retained_bytes()+target_index.retained_bytes())
            <<" line_total="<<local_order.line_total()<<" finite_without_line="<<C100LocalGroupOrder::kFiniteWithoutLine
            <<" groups=16 order_rows=525 first_metadata_bytes=0 support_metadata_bytes=0\n";
#if !C100_MAIN_PACKED10
        verify_target_local_noop_public(); // Only the explicitly enabled first primary DEV run.
#endif
        std::cerr<<"[r212-local-group-startup] source_sha="<<R212_LOCAL_GROUP_SOURCE_SHA
            <<" proposal_required="<<unsigned(proposal_required)
            <<" proposal_bytes="<<local_proposal_order_.table_bytes()
            <<" proposal_capacity_bytes="<<local_proposal_order_.table_capacity_bytes()
            <<" proposal_scratch_peak="<<local_proposal_order_.scratch_peak_bytes()
            <<" proposal_capture_window_cpu_seconds="<<local_proposal_order_.constructor_cpu_seconds()
            <<" proposal_vector_updates="<<shared_tc_stats_.local_proposal_vector_updates
            <<" local_span_x="<<near_winner_state_.local_span_x()<<" local_span_y="<<near_winner_state_.local_span_y()
            <<" first_metadata_bytes=0 support_metadata_bytes=0 new_solver=0\n";
#endif
#if C100_HORIZONTAL_COEFF
        // All anchor rows now exist and the solver/pack temporaries have
        // been released. Coefficients never depend on loaded FAR growth.
        build_horizontal_coefficients();
#endif
#if C100_MAIN_PACKED10 && C100_NEAR_WINNER_STATE
        verify_target_local_noop_public(); // coefficient/exception owners are now ready
#endif
#if C100_CROSSING_TRANSFER && !R212_G_STAY
        crossing_.load(a,graph_,arch,std::filesystem::path(far_file).parent_path()/"threshold_seed.bin",row_avx2_);
        if(std::getenv("C100_CROSSING_SHA")) {
            const auto sha=crossing_.identity_sha256();
            std::cerr<<"[c100-crossing-identity] Fstar="<<sha[0]<<" G="<<sha[1]<<" Fmeta="<<sha[2]<<" Gmeta="<<sha[3]<<" small="<<sha[4]<<'\n';
        }
#endif
#if C100_THRESHOLD_EVENT
        // build_band() has returned and freed its solver/logic accumulators.
        // All threshold seed checks and generation count in normal startup.
        threshold_.load(a,graph_,arch,std::filesystem::path(far_file).parent_path()/"threshold_seed.bin",row_avx2_);
        if(std::getenv("C100_THRESHOLD_SHA"))
            std::cerr<<"[c100-threshold-identity] table="<<threshold_.canonical_sha256()<<" phi="<<threshold_.potential_sha256()<<" metadata="<<threshold_.metadata_sha256()<<'\n';
#endif
        const auto far_started = std::chrono::steady_clock::now();
        load_far(far_file);            // loaded after the accumulators are released
        load_block((std::filesystem::path(far_file).parent_path() / "block.bin").string());
#if C100_VERTICAL_PORT_STATE
        vertical_port_state_.load(a);
#endif
#if C100_MANDATORY_CUT
        if(!geo_fast_ || !shared_tc_active_)
            throw std::runtime_error("R146 requires active certified R140 geometry/shared TC");
#if !R212_STRIP_HUB
        mandatory_cut_.load(a);
#endif
#endif
        if (std::getenv("C100_FARBLK_SHA") != nullptr) {
            std::cerr << "[c100] farblk_sha256=" << sha256_hex(sha256_bytes(farblk_.data(), farblk_.size()))
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                      << " runtime_layout=" << (far_edge_coeff_record_mode_?"packed504_core_record":"merged330_legacy")
                      << " disk_record_format=C100FAR3_unchanged"
#endif
                      ;
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_)std::cerr << " packed504_sha256=" << sha256_hex(sha256_bytes(
                reinterpret_cast<const std::uint8_t*>(far_edge_coeff_record_.data()),4U*far_edge_coeff_record_.size()));
#endif
            std::cerr << std::endl;
        }
        const auto far_done = std::chrono::steady_clock::now();
        const double seconds = std::chrono::duration<double>(far_done - started).count();
        std::cerr << "[c100] band_y=" << kBandY << " inner=" << kInner << " margin=" << C100_MARGIN_X << "x" << C100_MARGIN_Y
                  << " arena_bytes=" << kernel_arena_size() << " far_block_bytes=" << farblk_.size() << " palette_bytes=" << 2 * far3_pal_.size()
                  << " band_seconds=" << band_seconds_ << " band_path=" << band_path_
                  << " solve=" << phase_[0] << " pack_rows=" << phase_[1] << " pack_edges=" << phase_[2]
                  << " logic_acc=" << phase_[3] << " logic_pack=" << phase_[4] << " far_load=" << std::chrono::duration<double>(far_done - far_started).count()
                  << " kernel_seconds=" << seconds << " isa=" << C100_ISA_NAME << '\n';
#if C100_SHARED_TC
        report_shared_tc();
#endif
#if C100_MAIN_PACKED10
        report_main_packed10("constructor_complete");
#endif
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        report_far_edge_coeff_record("constructor_complete");
#endif
#if C100_VERTICAL_PORT_STATE
        std::cerr << "[c100-r137] vertical_port_state=1 retained_bytes=" << sizeof(vertical_port_state_)
                  << " source_entries=" << vertical_port_state_.source_entries()
                  << " target_entries=" << vertical_port_state_.target_entries()
                  << " blocks=" << vertical_port_state_.blocks()
                  << " max_core_lookups=" << C100VerticalPortState::max_core_lookups
                  << " approximate_middle=1\n";
#endif
#if C100_VERTICAL_KEEP_BASE
        std::cerr << "[c100-r138] vertical_keep_base=1 full_prepare_evaluate=1 new_table_bytes=0"
                  << " min_required_abs_dy=" << vertical_port_state_.min_required_abs_dy() << '\n';
#endif
#if C100_NEAR_WINNER_STATE
        const auto& near_stats=near_winner_state_.stats();
        std::cerr << "[c100-r139] near_winner_state=1 active=" << unsigned(near_winner_state_.active())
                  << " initialized=" << unsigned(near_winner_state_.initialized())
                  << " witness_slots=" << near_stats.slots << " real_witnesses=" << near_stats.real
                  << " direct_witnesses=" << near_stats.direct << " tied_slots=" << near_stats.tied
                  << " net_groups=" << near_winner_state_.groups()
                  << " retained_bytes=" << near_winner_state_.retained_bytes()
                  << " construction_payload_bound=" << near_winner_state_.construction_payload_bound()
                  << " radius=2 max_last_candidates=40 numerical_not_bound=1\n";
#if C100_NEAR_WINNER_LINE_EXCESS
        const auto& line_stats=near_winner_state_.line_mask_stats();
        std::cerr << "[c100-r140] near_winner_line_excess=1 mask_element_bytes="
                  << C100NearWinnerState::kMaskElementBytes
                  << " mask_cells=" << line_stats.cells << " reverse_groups=" << line_stats.groups
                  << " normal_groups=" << line_stats.normal << " normal_line_groups=" << line_stats.line
                  << " gate_line_calls_max=1 single_mask=1 numerical_not_bound=1\n";
#endif
#endif
    }

    void initialize_fused_ports(const Architecture& a) {
        source_class_by_port_.fill(-1);
        for (unsigned c = 0; c < source_.size(); ++c) source_class_by_port_[source_[c]] = static_cast<std::int16_t>(c);
        for (unsigned p = 0; p < 496; ++p)
            if (const auto* n = a.net_from(static_cast<std::uint16_t>(p)))
                source_class_by_port_[p] = source_class_by_port_[n->target_port];
        peeled_target_class_.fill(-1);
        final_source_port_.fill(0xffffU);
        for (unsigned p = 0; p < 496; ++p)
            if (const auto* n = a.reverse_net_to(static_cast<std::uint16_t>(p))) {
                peeled_target_class_[p] = target_[n->source_port];
                final_source_port_[p] = n->source_port;
            }
#if C100_BATCH_PREPARE_SUPPORTED
        initialize_batch_prepare();
#if R212_INNER_FLOOR
        prepare_inner_floor();
#endif
#endif
#if R212_STRIP_HUB
        initialize_strip_hub(a);
#endif
#if R212_BAND_HUB
        initialize_band_hub(a);
#endif
    }

#if C100_LASTNET_COUNTERS
    ~P32Kernel() {
        static constexpr const char* names[]={"prepare","prepare_resolved","describe_band","describe_far",
            "evaluate","evaluate_resolved","evaluate_band","evaluate_far","profile_missing",
            "inner_single","inner_both","outer_single","outer_both","correction_negative","correction_zero","correction_positive",
            "G","samecell_direct","scalar_folds","u8_success_single","u8_success_both","u8_fallback_single","u8_fallback_both",
            "u8_penalty_only_fallback_single","u8_penalty_only_fallback_both","all_last_hubs_absent",
            "zero_effect_inner_single","zero_effect_inner_both","zero_effect_outer_single","zero_effect_outer_both"};
        static_assert(sizeof(names)/sizeof(names[0])==LN_COUNT,"counter names");
        std::cerr<<"[c100-lastnet-counts] {";
        for(unsigned i=0;i<LN_COUNT;++i){if(i)std::cerr<<',';std::cerr<<'\"'<<names[i]<<"\":"<<lastnet_counts_[i];}
        std::cerr<<"}\n";
        if(const char* path=std::getenv("C100_LASTNET_PAIR_COUNTS")) {
            std::ofstream f(path,std::ios::binary);const std::uint32_t dimensions[2]={2773,288};
            f.write("C1LNPAIR",8);f.write(reinterpret_cast<const char*>(dimensions),sizeof(dimensions));
            f.write(reinterpret_cast<const char*>(lastnet_pair_counts_.data()),std::streamsize(lastnet_pair_counts_.size()*8));
            if(!f)std::cerr<<"[c100-lastnet-counts] pair output failed\n";
        }
    }
#endif

#include "c100_local_group_runtime.inc"

    // Same endpoint semantics as the P49 full-domain geometry path.
private:
    fast43::Runtime* fast43_runtime_=nullptr; // owned by original main, no second Arch
public:
    static_assert(C100_CORE==1 && C100_COEFF16_BIASED==1 && C100_FIELD_PIPELINE==1 && C100_BATCH_CORRECTION_PLAN==1 && C100_BATCH_NORMALIZED==1 && C100_VERTICAL_KEEP_BASE==1, "frozen R212 batch/scalar macros");
    void attach_fast43(fast43::Runtime&runtime){
        if(fast43_runtime_)throw std::runtime_error("Fast43 attached twice");
        fast43_runtime_=&runtime;
    }
    bool prepare_geometry_endpoints(const Architecture& a, const EndpointFacts& s, const EndpointFacts& t,
                                    PreparedAccess& access) const {
#if C100_LASTNET_COUNTERS
        ++lastnet_counts_[LN_PREPARE];
#endif
        const bool raw_near = std::abs(s.x - t.x) <= 1 && std::abs(s.y - t.y) <= 1;
        access = PreparedAccess{};
#if R212_INNER_FLOOR
        inner_floor_last_.reached=false;
#endif
        const auto resolved = [&](std::uint32_t value) {
#if C100_LASTNET_COUNTERS
            ++lastnet_counts_[LN_PREPARE_RESOLVED];
#endif
            access.additive_or_value = value; return true;
        };
        if (s.node == t.node) return resolved(0);
#if C100_GEOMETRY_COMPUTE
        const auto words = geo_fast_ ? geometry_words(s, t) : a.endpoint_geometry_words(s, t);
#else
        const auto words = a.endpoint_geometry_words(s, t);
#endif
        const bool initial_net = target_[s.port] >= 0;
        int sx = s.x, sy = s.y;
        unsigned additive = 0;
        if (initial_net) {
            if (words.first == kInvalidNode) return resolved(kInfiniteDelay);
            sx = static_cast<int>(words.first & 127U);
            sy = static_cast<int>((words.first >> 7U) & 1023U);
            additive = words.first >> 17U;
        }
        const int mapped_source = source_class_by_port_[s.port];
        if (mapped_source < 0 || mapped_source >= 208) return false;
        const unsigned sc = static_cast<unsigned>(mapped_source);
        // A real first Net may be the entire path.
        if (initial_net && sx == t.x && sy == t.y && source_[sc] == t.port) return resolved(additive);
        int tx = t.x, ty = t.y, tc = target_[t.port];
        if (tc < 0) {
            if (words.last == kInvalidNode) return resolved(kInfiniteDelay);
            tx = static_cast<int>(words.last & 127U);
            ty = static_cast<int>((words.last >> 7U) & 1023U);
            const unsigned fee = words.last >> 17U;
            // A mandatory last Net with empty prefix must not pay the source Net twice.
            if (tx == s.x && ty == s.y && final_source_port_[t.port] == s.port) return resolved(fee);
            tc = peeled_target_class_[t.port];
            if (tc < 0) return false;
            additive += fee;
        }
#if C100_BATCH_NORMALIZED
        return prepare_normalized_endpoints(a,s,t,sc,tc,sx,sy,tx,ty,additive,raw_near,kInfiniteDelay,access);
    }
    // R177 continuation over the unchanged R170 correction body. A Line hint
    // replaces only the same pure geometry lookup, never a model decision.
    bool prepare_normalized_endpoints(const Architecture& a,const EndpointFacts& s,const EndpointFacts& t,
                                     unsigned sc,int tc,int sx,int sy,int tx,int ty,
                                     unsigned additive,bool raw_near,unsigned line_hint,PreparedAccess& access,
                                     const TargetLocalLinePlan* saved_target_plan=nullptr)const {
#if R212_STRIP_HUB
        if(fast43::Runtime::gate(sx,sy,tx,ty)){
            const unsigned strip_line=line_hint!=kInfiniteDelay?line_hint:a.line_crossing_delay(sx,sy,tx,ty);
            access=PreparedAccess{};
            auto strip_lane=strip_hub_lane(sc,unsigned(tc),sx,sy,tx,ty,additive+strip_line);
            access.additive_or_value=strip_hub_value(strip_lane);
            return true;
#else
        if(fast43_runtime_&&fast43::Runtime::gate(sx,sy,tx,ty)){
            fast43::Observation observed;
            // No batch value was computed for this lane. This is its one original
            // scalar body, preserving the real short-circuited B/V/C observations.
            if(!prepare_normalized_endpoints_body<true>(a,t,sc,tc,sx,sy,tx,ty,additive,raw_near,line_hint,access,&observed))return false;
            const auto original=evaluate(access); // resolved is a read; ordinary B evaluates once
            if(observed.B<0)observed.B=original; // same old route30/31/32 completion
            const unsigned tp=target_[t.port]<0?final_source_port_[t.port]:t.port;
            unsigned multi_count=0;std::uint32_t multi_lower=0;
            if(observed.C<0){
                const auto cut=mandatory_cut_.multi_lower(unsigned(sy)*120U+unsigned(sx),source_[sc],
                    unsigned(ty)*120U+unsigned(tx),tp,additive);
                if(!cut.has_lower||cut.lower!=cut.all_cut_lower)throw std::runtime_error("Fast43 multi K0 contract");
                multi_count=cut.count;multi_lower=cut.all_cut_lower;
            }
            const auto corrected=fast43_runtime_->finish(s,t,source_[sc],tp,sx,sy,tx,ty,additive,original,observed,multi_count,multi_lower);
            access=PreparedAccess{};access.additive_or_value=corrected;return true;
#endif
        }
#if R212_OMIT_TARGET_LOCAL_LINE
        // Keep the original full scalar body, including its early returns.
        // A saved parent batch plan is intentionally unused in reference mode.
        (void)saved_target_plan;
        return prepare_normalized_endpoints_body<false>(a,t,sc,tc,sx,sy,tx,ty,additive,raw_near,line_hint,access,nullptr);
#else
        bool last_stage_reached=false;
        if(!prepare_normalized_endpoints_body<false>(a,t,sc,tc,sx,sy,tx,ty,additive,raw_near,line_hint,access,nullptr,&last_stage_reached))return false;
        // The donor TargetLast stage is after all earlier correction returns.
        // A saved positive plan cannot move a correction across that boundary.
        if(!last_stage_reached){
            target_local_line_counts_.saved_plan_stage_bypasses+=saved_target_plan&&saved_target_plan->needed();
            return true;
        }
        const auto plan=saved_target_plan?*saved_target_plan:
            target_local_line_plan(a,sc,unsigned(tc),sx,sy,tx,ty,false);
        if(!plan.needed())return true; // proposal255 is still needed for kind1.
        target_local_line_counts_.baseline_numeric+=access.row!=kResolved;
        target_local_line_counts_.baseline_resolved_reads+=access.row==kResolved;
        const auto original=evaluate(access); // The one P evaluation, or a resolved read.
        const auto corrected=apply_target_local_line(a,sc,unsigned(tc),sx,sy,tx,ty,additive,original,plan);
        trace_target_local_line(a,s,t,plan,original,corrected);
        access=PreparedAccess{};access.additive_or_value=corrected;
        return true;
#endif
    }
    template<bool Observe>
    bool prepare_normalized_endpoints_body(const Architecture& a,const EndpointFacts& t,
                                     unsigned sc,int tc,int sx,int sy,int tx,int ty,
                                     unsigned additive,bool raw_near,unsigned line_hint,PreparedAccess& access,
                                     [[maybe_unused]] fast43::Observation* observed,bool* last_stage=nullptr)const {
        if(last_stage)*last_stage=false;
        const auto resolved=[&](std::uint32_t value) {access.additive_or_value=value;return true;};
#endif
#if C100_MANDATORY_CUT && !R212_STRIP_HUB
        const int cut_block=mandatory_cut_.eligible(sx,sy,tx,ty);
        if(cut_block>=0) {
#if R212_DISTRIBUTION_COUNTS
            ++distribution_diag::single_cut;
#endif
            // Complete inherited baseline B0, with the actual Line and original
            // raw-near flag. Neither evaluate_core nor a row value replaces it.
            PreparedAccess baseline;
#if C100_BATCH_NORMALIZED
            const unsigned baseline_line=line_hint!=kInfiniteDelay?line_hint:a.line_crossing_delay(sx,sy,tx,ty);
#else
            const unsigned baseline_line=a.line_crossing_delay(sx,sy,tx,ty);
#endif
            if(!prepare_core(sc,tc,sx,sy,tx,ty,tx-sx,ty-sy,additive,baseline_line,baseline,raw_near))
                return false;
            const auto baseline_value=evaluate(baseline);
            if constexpr(Observe)observed->B=baseline_value;
            const unsigned source_coordinate=unsigned(sy)*120U+unsigned(sx);
            const unsigned target_coordinate=unsigned(ty)*120U+unsigned(tx);
            const unsigned target_port=target_[t.port]<0 ? final_source_port_[t.port] : t.port;
            const auto lower=mandatory_cut_.lower(unsigned(cut_block),source_coordinate,source_[sc],
                                                  target_coordinate,target_port,additive);
            if constexpr(Observe)observed->C=lower;
            const auto finish=[&](std::uint32_t value) {
                access=PreparedAccess{};
                return resolved(value);
            };
            // Here normalized |dy| >= 51, so R139/R140 radius-2 recomposition
            // cannot run. Parent R140 is min(B0,P+C), or B0 if no pair exists.
            // Thus parent <= B0, and L >= B0 proves max(parent,L) == L.
            if(lower>=baseline_value){
#if R212_DISTRIBUTION_COUNTS
                ++distribution_diag::single_early;distribution_diag::single_early_equal+=lower==baseline_value;
#endif
                return finish(lower);}
            const auto core=[&](unsigned first,unsigned last,int dx,int dy) {
                PreparedAccess middle;
                describe_core(first,last,dx,dy,middle);
                return evaluate_core(middle);
            };
            const auto forward=[&](int x,int y,int dx,int dy){return geo_forward(x,y,dx,dy);};
            const auto reverse=[&](int x,int y,int dx,int dy){return geo_reverse(x,y,dx,dy);};
            const auto line=[&](int x,int y,int xx,int yy){return a.line_crossing_delay(x,y,xx,yy);};
            std::uint32_t composed=0,value=baseline_value;
            const bool r137_returned=vertical_port_state_.predict(sc,unsigned(tc),sx,sy,tx,ty,core,forward,reverse,line,composed,0);
            if(r137_returned) {
                if(std::uint64_t(additive)+composed>=kInfiniteDelay)
                    throw std::runtime_error("R137 composed delay overflow");
                if constexpr(Observe)observed->V=additive+composed;
                value=std::min(baseline_value,additive+composed);
            }
#if R212_DISTRIBUTION_COUNTS
            distribution_diag::effect_count(0,r137_returned,baseline_value,std::max(value,lower));
#endif
            return finish(std::max(value,lower));
        }
#endif
#if C100_VERTICAL_PORT_STATE
        if(geo_fast_
#if C100_VERTICAL_KEEP_BASE
           && unsigned(std::abs(ty-sy))>=vertical_port_state_.min_required_abs_dy()
#endif
          ) {
            const auto core = [&](unsigned first,unsigned last,int dx,int dy) {
                PreparedAccess middle;
                describe_core(first,last,dx,dy,middle);
                return evaluate_core(middle);
            };
            const auto forward = [&](int x,int y,int dx,int dy) { return geo_forward(x,y,dx,dy); };
            const auto reverse = [&](int x,int y,int dx,int dy) { return geo_reverse(x,y,dx,dy); };
            const auto line = [&](int x,int y,int xx,int yy) { return a.line_crossing_delay(x,y,xx,yy); };
            std::uint32_t composed=0;
            if(vertical_port_state_.predict(sc,unsigned(tc),sx,sy,tx,ty,core,forward,reverse,line,composed)) {
                if(std::uint64_t(additive)+composed>=kInfiniteDelay)
                    throw std::runtime_error("R137 composed delay overflow");
#if C100_VERTICAL_KEEP_BASE
                // Keep the entire inherited R130 path, including its resolved
                // cases and signed geometry correction; never reconstruct it.
                PreparedAccess baseline;
#if C100_BATCH_NORMALIZED
                const unsigned baseline_line=line_hint!=kInfiniteDelay?line_hint:a.line_crossing_delay(sx,sy,tx,ty);
#else
                const unsigned baseline_line=a.line_crossing_delay(sx,sy,tx,ty);
#endif
                if(!prepare_core(sc,tc,sx,sy,tx,ty,tx-sx,ty-sy,additive,baseline_line,baseline,raw_near))
                    return false;
                const auto baseline_value=evaluate(baseline);
            if constexpr(Observe)observed->B=baseline_value;
                if constexpr(Observe)observed->V=additive+composed;
#if R212_DISTRIBUTION_COUNTS
                distribution_diag::effect_count(1,true,baseline_value,std::min(baseline_value,additive+composed));
#endif
                return resolved(std::min(baseline_value,additive+composed));
#else
                return resolved(additive+composed);
#endif
            }
#if R212_DISTRIBUTION_COUNTS
            // A false return leaves the original fallback path unchanged.
            distribution_diag::effect_count(1,false,0,0);
#endif
        }
#endif
#if C100_BATCH_NORMALIZED
        const unsigned line=line_hint!=kInfiniteDelay?line_hint:a.line_crossing_delay(sx,sy,tx,ty);
#else
        const unsigned line = a.line_crossing_delay(sx, sy, tx, ty);
#endif
#if C100_NEAR_WINNER_STATE
        if(!prepare_core(sc,tc,sx,sy,tx,ty,tx-sx,ty-sy,additive,line,access,raw_near))return false;
#if R212_INNER_FLOOR
        if(access.row!=kResolved) {
            if(c100sharedtc::inner(tx-sx,ty-sy))inner_floor_last_={sc,unsigned(tc),sx,sy,tx,ty,additive,true};
            else access.additive_or_value=finite_delay_sum(access.additive_or_value,pocket_raise(sc,unsigned(tc),sx,sy,tx,ty));
        }
#endif
#if C100_NEAR_WINNER_LINE_EXCESS
        const auto winner_line=[&](int x,int y,int xx,int yy){return a.line_crossing_delay(x,y,xx,yy);};
#endif
        if(access.row!=kResolved && geo_fast_ &&
           near_winner_state_.should_recompose(sc,unsigned(tc),tx-sx,ty-sy,tx,ty
#if C100_NEAR_WINNER_LINE_EXCESS
                                               ,winner_line
#endif
                                               )) {
            const auto reverse=[&](int x,int y,int dx,int dy){return geo_reverse(x,y,dx,dy);};
            std::uint32_t words[40];
            prefetch(access);
            near_winner_state_.prefetch_recompose(sc,sx,sy,tx,ty,in_[unsigned(tc)],reverse,
                [&](unsigned first,unsigned last,int dx,int dy){prefetch_shared_tc_row(row_offset(first,dx,dy),last);},words);
            const auto baseline=evaluate(access);
            const auto prefix=[&](unsigned first,unsigned last,int dx,int dy) {
                // The helper checks the complete prefix domain before lookup.
                return row_value(row_offset(first,dx,dy),last);
            };
            const auto fee=[&](int x,int y,int xx,int yy){return a.line_crossing_delay(x,y,xx,yy);};
            std::uint32_t value=baseline;
            near_winner_state_.recompose(sc,unsigned(tc),sx,sy,tx,ty,additive,baseline,in_[unsigned(tc)],
                                         words,prefix,fee,value);
            // A positive gate already evaluated the complete baseline. Even
            // a numerical/domain fallback can reuse it without a second fold.
            access=PreparedAccess{};
            return resolved(value);
        }
#if C100_BATCH_NORMALIZED
        // Exact donor TargetLast stage, after all earlier correction returns.
        if(last_stage)*last_stage=true;
#endif
        return true;
#else
        return prepare_core(sc, tc, sx, sy, tx, ty, tx - sx, ty - sy, additive, line, access, raw_near);
#endif
    }

#if R212_INNER_FLOOR
#include "c100_inner_floor.inc"
public:
#endif
    // True when prepare computes the endpoint Net words itself (the stream then
    // skips P49's geometry-table prefetch).
    [[nodiscard]] bool geometry_computed() const { return geo_fast_; }
#if R212_STRIP_HUB
#include "c100_strip_hub.inc"
#endif
#if C100_BATCH_PREPARE_SUPPORTED
#include "c100_batch_prepare.inc"
#endif

    // Legacy PreparedQuery entry: only the certified geometry representation is supported.
    bool prepare(const Architecture& a, const PreparedQuery& q, PreparedAccess& access) const {
        if (!a.geometry_net_active()) throw std::runtime_error("C100 requires the geometry endpoint facts");
        const auto make = [&](std::uint32_t node) {
            EndpointFacts f;
            f.node = node;
            f.cell = a.cell_from_node(node);
            f.port = a.port_from_node(node);
            const auto xy = a.coordinates(node);
            f.x = xy.first; f.y = xy.second;
            return f;
        };
        return prepare_geometry_endpoints(a, make(q.source), make(q.target), access);
    }

    void prefetch(const PreparedAccess& access) const {
#if defined(__GNUC__) || defined(__clang__)
        if (access.row == kResolved) return;
        __builtin_prefetch(block_.data() + access.block, 0, 1);
        if (access.periods) {
#if C100_HORIZONTAL_HALF_BAND
            if(c100sharedtc::extended(access.row)) {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                if(far_edge_coeff_record_mode_) {__builtin_prefetch(far_edge_coeff_record_.data()+access.edge,0,1);return;}
#endif
                prefetch_shared_tc_row(access.row,access.tc);
                __builtin_prefetch(far_record_data()+access.ray,0,1);
                return;
            }
#endif
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_) {__builtin_prefetch(far_edge_coeff_record_.data()+access.edge,0,1);return;}
            else
#endif
            __builtin_prefetch(farblk_.data() + access.edge, 0, 1);
            __builtin_prefetch(far_record_data() + access.ray, 0, 1);
            return;
        }
#if C100_SHARED_TC_SUPPORTED
        if(shared_tc_active_) {
            prefetch_shared_tc_row(access.row,access.tc);
            if(access.second_row!=kResolved)prefetch_shared_tc_row(access.second_row,access.tc);
#if P45_NEAR_DIRECT
            if(access.ray&&access.defect_detour==kInfiniteDelay)lower_bound_.prefetch_near(access.ray-1U);
#endif
            return;
        }
#endif
        // Rows are not line aligned (162 / 320 bytes): also touch the line of
        // the last byte, otherwise it is missed for most row offsets.
        const auto* row = arena_.data() + access.row;
        __builtin_prefetch(row, 0, 1);
        __builtin_prefetch(row + 64, 0, 1);
        __builtin_prefetch(row + 128, 0, 1);
        if (access.row >= inner_begin_) {
            __builtin_prefetch(row + 192, 0, 1);
            __builtin_prefetch(row + 256, 0, 1);
            __builtin_prefetch(row + kInnerRowBytes - 1, 0, 1);
        } else {
            __builtin_prefetch(row + kRowBytes - 1, 0, 1);
        }
        if (access.second_row != kResolved) {
            const auto* second = arena_.data() + access.second_row;
            __builtin_prefetch(second, 0, 1);
            __builtin_prefetch(second + 64, 0, 1);
            __builtin_prefetch(second + 128, 0, 1);
            __builtin_prefetch(second + kRowBytes - 1, 0, 1);
        }
#if C100_LASTNET_PROFILE
#if C100_LASTNET_ZERO_EFFECT
        if(access.ray&kLastNetZeroEffectFlag)return;
#endif
        if(access.ray!=C100LastNetProfile::none) {
            if(access.row<inner_begin_) {
                const auto* p=lastnet_.row8(access.ray);
                __builtin_prefetch(p,0,1);__builtin_prefetch(p+64,0,1);__builtin_prefetch(p+128,0,1);__builtin_prefetch(p+159,0,1);
            } else {
                const auto* p=lastnet_.row16(access.ray);
                for(unsigned h=0;h<160;h+=32)__builtin_prefetch(p+h,0,1);
            }
        }
#endif
#else
        (void)access;
#endif
    }

    // Call only after a prepare function returned true.
#if C100_LASTNET_ISOLATE && (defined(__GNUC__) || defined(__clang__))
    __attribute__((always_inline))
#endif
    std::uint32_t evaluate(const PreparedAccess& access) const {
#if C100_LASTNET_COUNTERS
        ++lastnet_counts_[LN_EVALUATE];
        ++lastnet_counts_[access.row==kResolved?LN_EVAL_RESOLVED:access.periods?LN_EVAL_FAR:LN_EVAL_BAND];
#endif
        if (access.row == kResolved) return access.additive_or_value;
#if C100_LASTNET_PROFILE
        if(!access.periods) {
#if C100_LASTNET_COUNTERS
            count_lastnet_descriptor(access);
#endif
#if C100_LASTNET_ZERO_EFFECT
            if(access.ray&kLastNetZeroEffectFlag)return evaluate_lastnet_zero_effect(access);
#endif
            return evaluate_lastnet(access);
        }
#endif
#if (C100_THRESHOLD_EVENT || C100_CROSSING_TRANSFER) && !R212_G_STAY
        if(!access.periods&&access.defect_detour!=kInfiniteDelay) {
            // Same v15 value, P45 floor and signed Block correction. Evaluate
            // the expensive contracted row once and retain it as stay cap.
            const auto plain=row_value(access.row,access.tc);
#if C100_HORIZONTAL_HALF_BAND
            const auto stay=finite_delay_sum(row_value(access.second_row,access.tc),292U);
            const auto core=std::max(std::min(stay,finite_delay_sum(plain,access.defect_detour)),std::uint32_t(access.lower));
#else
            const auto stay=row_value(access.second_row,access.tc)+292U;
            const auto core=std::max(std::min(stay,plain+access.defect_detour),std::uint32_t(access.lower));
#endif
#if C100_HORIZONTAL_HALF_BAND
            const auto old_value=finite_geometry_value(core,access.additive_or_value,int(block_[access.block]));
#else
            const auto old_value=core+access.additive_or_value+std::uint32_t(std::int32_t(block_[access.block]));
#endif
            const int sx=int(access.ray&127U),sy=int((access.ray>>7U)&1023U);
            const int tx=int(access.edge&127U),ty=int((access.edge>>7U)&1023U);
#if C100_CROSSING_TRANSFER
            return crossing_.correct(access.sref,access.tc,tx-sx,sy,ty,access.additive_or_value,stay,old_value);
#else
            return threshold_.correct(access.sref,access.tc,tx-sx,sy,ty,access.additive_or_value,stay,old_value);
#endif
        }
#endif
        // signed Block correction (0 for the sentinel); unsigned wrap-around is
        // intended (|c| <= 127, the corrected total stays positive)
#if C100_HORIZONTAL_HALF_BAND
        const std::uint32_t value=finite_geometry_value(evaluate_core(access),access.additive_or_value,int(block_[access.block]));
#else
        const std::uint32_t value = evaluate_core(access) + access.additive_or_value +
                                    static_cast<std::uint32_t>(std::int32_t(block_[access.block]));
#endif
#if C100_PATH_DEFERRED && (C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET)
        if (!access.periods && (access.sref & 0x300U)) {
            const int sx = int(access.ray & 127U), sy = int((access.ray >> 7U) & 1023U);
            const int tx = int(access.edge & 127U), ty = int((access.edge >> 7U) & 1023U);
            const auto additive = access.additive_or_value - path_line_fee(sx,sy,tx,ty);
            return apply_path_bounds(access.sref & 255U,access.tc,sx,sy,tx,ty,additive,value,
                                     (access.sref & 0x100U) != 0,(access.sref & 0x200U) != 0);
        }
#endif
        return value;
    }
    std::uint32_t evaluate_core(const PreparedAccess& access) const {
        if (access.periods) {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_) {
                const auto word=far_edge_coeff_record_[access.edge]; // one u32 supplies both values
                return finite_delay_sum(edge_coeff_loaded_core(access.row,access.tc,word),growth(word>>16U,access.periods,access.sref));
            }
#endif
            std::uint32_t edge_core;
#if C100_HORIZONTAL_HALF_BAND
            if(c100sharedtc::extended(access.row))edge_core=shared_tc_row_value(access.row,access.tc);
            else
#endif
#if C100_SHARED_TC_SUPPORTED
            if(shared_tc_active_) {
                // Generated edge bytes are complete normalized q, including255.
                // second_row is still an edge-base index, never a BAND token.
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                if(far_edge_coeff_record_mode_)edge_core=far_edge_coeff_record_[access.edge]&65535U; // u32 element J
                else
#endif
                edge_core=std::uint32_t(edge_base_[access.second_row])+shared_tc_min_arc_[access.tc]+farblk_[access.edge];
            } else
#endif
            {
                const unsigned code = farblk_[access.edge];
                edge_core = code != 255U ? std::uint32_t(edge_base_[access.second_row]) + code + 48U
                                        : row_value(access.row, access.tc);
            }
            std::uint16_t record;
            std::memcpy(&record, far_record_data() + access.ray, 2);
#if C100_HORIZONTAL_HALF_BAND
            return finite_delay_sum(edge_core,growth(record,access.periods,access.sref));
#else
            return edge_core + growth(record, access.periods, access.sref);
#endif
        }
        std::uint32_t core = row_value(access.row, access.tc);
        {
            if (access.defect_detour != kInfiniteDelay) {
#if C100_HORIZONTAL_HALF_BAND
                const std::uint32_t cross=finite_delay_sum(row_value(access.second_row,access.tc),292U);
                core=std::min(cross,finite_delay_sum(core,access.defect_detour));
#else
                const std::uint32_t cross = row_value(access.second_row, access.tc) + 292U;
                core = std::min(cross, core + access.defect_detour);
#endif
            }
            core = std::max<std::uint32_t>(core, access.lower);
#if P45_NEAR_DIRECT
            if(access.ray&&access.defect_detour==kInfiniteDelay)
                core=std::max(core,lower_bound_.near_floor(access.ray-1U,int(access.edge)));
#endif
        }
        return core;
    }

    bool predict(const Architecture& a, const PreparedQuery& q, std::uint32_t& result) const {
        PreparedAccess access;
        if (!prepare(a, q, access)) return false;
        result = evaluate(access);
        return true;
    }

    // Research hook: exact band / fitted far core value without certificates.
    [[nodiscard]] std::uint32_t core_only(unsigned sc, unsigned tc, int dx, int dy) const {
        PreparedAccess access;
        describe_core(sc, tc, dx, dy, access);
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        if(far_edge_coeff_record_mode_ && access.periods)return evaluate_core(access);
#endif
        std::uint32_t core = row_value(access.row, access.tc);
        if (access.periods) {
#if C100_SHARED_TC_SUPPORTED
            if(!shared_tc_active_)
#endif
            {
            const unsigned code = farblk_[access.edge];
            if (code != 255U && std::uint32_t(edge_base_[access.second_row]) + code + 48U != core)
                throw std::runtime_error("C100 edge table differs from the band row");
            }
            std::uint16_t record;
            std::memcpy(&record, far_record_data() + access.ray, 2);
#if C100_HORIZONTAL_HALF_BAND
            core=finite_delay_sum(core,growth(record,access.periods,access.sref));
#else
            core += growth(record, access.periods, access.sref);
#endif
        }
        return core;
    }

  private:
    struct InList {
        std::uint8_t count = 0;
        std::uint8_t hub[40] = {};
        std::uint16_t delay[40] = {};
    };
    struct DefectBlockBand { std::int16_t lower = 0, upper = -1; };

    // ---- computed endpoint Net geometry (C100_GEOMETRY_COMPUTE) ----
    // Packed like P49's geometry words: x | y << 7 | fee << 17, kInvalidNode if none.
    std::uint32_t geo_forward(int x, int y, int dx, int dy) const {
        int tx = x + dx, ty = y + dy;
        for (unsigned guard = 0; guard <= geo_blocks_; ++guard) {
            if (unsigned(tx) >= 120U || unsigned(ty) >= 550U) return kInvalidNode;
            const unsigned flags = geo_cell_[unsigned(ty) * 120U + unsigned(tx)];
            if (!(flags & 2U)) break;                                   // not inside a Block
            if (dx == 0 || !(flags & 4U)) return kInvalidNode;          // only horizontal jumps exist
            tx += dx > 0 ? int(geo_hb_width_[unsigned(ty)]) : -int(geo_hb_width_[unsigned(ty)]);
        }
        if (unsigned(tx) >= 120U || unsigned(ty) >= 550U || !(geo_cell_[unsigned(ty) * 120U + unsigned(tx)] & 1U))
            return kInvalidNode;
        const int x0 = std::min(x, tx), x1 = std::max(x, tx), y0 = std::min(y, ty), y1 = std::max(y, ty);
        std::uint32_t fee = geo_vpre()[unsigned(x1)] - geo_vpre()[unsigned(x0)] + geo_hpre()[unsigned(y1)] - geo_hpre()[unsigned(y0)];
        if (y == ty && geo_hb_width_[unsigned(y)] && x0 <= geo_hb_right_[unsigned(y)] && x1 >= geo_hb_left_[unsigned(y)])
            fee += geo_hb_delay_[unsigned(y)];
        return unsigned(tx) | (unsigned(ty) << 7U) | (fee << 17U);
    }
    // Origin of the Net with delta (dx, dy) that lands on (tx, ty).
    std::uint32_t geo_reverse(int tx, int ty, int dx, int dy) const {
        const std::uint32_t landing = unsigned(tx) | (unsigned(ty) << 7U);
        std::uint32_t found = kInvalidNode;
        const auto attempt = [&](int ox, int oy) {
            if (unsigned(ox) >= 120U || unsigned(oy) >= 550U || !(geo_cell_[unsigned(oy) * 120U + unsigned(ox)] & 1U)) return;
            const std::uint32_t w = geo_forward(ox, oy, dx, dy);
            if (w != kInvalidNode && (w & 0x1ffffU) == landing)
                found = unsigned(ox) | (unsigned(oy) << 7U) | (w & ~0x1ffffU);
        };
#if defined(C100_REVERSE_DIRECT) && C100_REVERSE_DIRECT
        // Ordinary landing: its ordinary origin already determines the same
        // forward Net and exact Line/Block fee. Keep the original shifted
        // origin replay for Block landings. Exhaustive words checked in QA.
        if ((geo_cell_[unsigned(ty) * 120U + unsigned(tx)] & 3U) == 1U) {
            const int ox = tx - dx, oy = ty - dy;
            if (unsigned(ox) < 120U && unsigned(oy) < 550U &&
                (geo_cell_[unsigned(oy) * 120U + unsigned(ox)] & 1U)) {
                const int x0 = std::min(ox, tx), x1 = std::max(ox, tx);
                const int y0 = std::min(oy, ty), y1 = std::max(oy, ty);
                std::uint32_t fee = geo_vpre()[unsigned(x1)] - geo_vpre()[unsigned(x0)] +
                                    geo_hpre()[unsigned(y1)] - geo_hpre()[unsigned(y0)];
                if (oy == ty && geo_hb_width_[unsigned(oy)] &&
                    x0 <= geo_hb_right_[unsigned(oy)] && x1 >= geo_hb_left_[unsigned(oy)])
                    fee += geo_hb_delay_[unsigned(oy)];
                found = unsigned(ox) | (unsigned(oy) << 7U) | (fee << 17U);
            }
        } else
#endif
        attempt(tx - dx, ty - dy);
        if (dy == 0 && geo_hb_width_[unsigned(ty)]) {
            const int w = int(geo_hb_width_[unsigned(ty)]);
            attempt(tx - dx - (dx > 0 ? w : -w), ty);
        }
        return found;
    }
    Architecture::EndpointGeometryWords geometry_words(const EndpointFacts& s, const EndpointFacts& t) const {
        Architecture::EndpointGeometryWords pair;
        if (geo_fhas_[s.port]) pair.first = geo_forward(s.x, s.y, geo_fdx_[s.port], geo_fdy_[s.port]);
        if (geo_rhas_[t.port]) pair.last = geo_reverse(t.x, t.y, geo_rdx_[t.port], geo_rdy_[t.port]);
        return pair;
    }
    void init_geometry(const Architecture& a) {
#if C100_GEOMETRY_COMPUTE
        geo_fast_ = false;
        if (!a.geometry_net_active() || a.width() != 120 || a.height() != 550 || a.port_count() != 496) return;
        geo_blocks_ = unsigned(a.block_gaps().size());
        geo_cell_.assign(std::size_t(120) * 550, 0);
        for (std::size_t c = 0; c < geo_cell_.size(); ++c)
            if (a.cell_exists(c)) geo_cell_[c] |= 1U;
        geo_hb_width_.fill(0);
        for (const auto& b : a.block_gaps()) {
            if (b.vertical_crossable) return;                           // not modelled: keep P49's table
            for (int y = b.lower; y <= b.upper; ++y)
                for (int x = b.left; x <= b.right; ++x) {
                    if (x < 0 || y < 0 || x >= 120 || y >= 550) return;
                    geo_cell_[std::size_t(y) * 120 + std::size_t(x)] |= std::uint8_t(b.horizontal_crossable ? 6U : 2U);
                }
            if (b.horizontal_crossable)
                for (int y = b.lower; y <= b.upper; ++y) {
                    if (geo_hb_width_[unsigned(y)]) return;                 // two crossable Blocks in one row
                    geo_hb_width_[unsigned(y)] = std::uint8_t(b.right - b.left + 1);
                    geo_hb_left_[unsigned(y)] = b.left;
                    geo_hb_right_[unsigned(y)] = b.right;
                    geo_hb_delay_[unsigned(y)] = b.horizontal_cross_delay;
                }
        }
        geo_line_prefix_.fill(0);
        std::array<std::uint32_t, 121> vsite{};
        std::array<std::uint32_t, 551> hsite{};
        for (const auto& line : a.line_gaps()) {
            if (line.vertical) vsite[unsigned(line.site)] += line.delay;
            else hsite[unsigned(line.site)] += line.delay;
        }
        for (unsigned i = 0; i < 120; ++i) geo_vpre()[i + 1] = geo_vpre()[i] + vsite[i];
        for (unsigned i = 0; i < 550; ++i) geo_hpre()[i + 1] = geo_hpre()[i] + hsite[i];
        geo_fhas_.fill(0);
        geo_rhas_.fill(0);
        for (unsigned p = 0; p < 496; ++p) {
            if (const auto* n = a.net_from(static_cast<std::uint16_t>(p))) {
                geo_fhas_[p] = 1; geo_fdx_[p] = static_cast<std::int8_t>(n->delta_x); geo_fdy_[p] = static_cast<std::int8_t>(n->delta_y);
                if (n->delta_x != 0 && n->delta_y != 0) return;             // only axis-parallel Nets are modelled
            }
            if (const auto* n = a.reverse_net_to(static_cast<std::uint16_t>(p))) {
                geo_rhas_[p] = 1; geo_rdx_[p] = static_cast<std::int8_t>(n->delta_x); geo_rdy_[p] = static_cast<std::int8_t>(n->delta_y);
                if (n->delta_x != 0 && n->delta_y != 0) return;
            }
        }
        geo_fast_ = true;
        if (std::getenv("C100_VERIFY_GEOMETRY") != nullptr) {
            // every cell x every port with a Net: computed words == P49's table words
            std::uint64_t checked = 0, mismatches = 0;
            for (std::size_t c = 0; c < geo_cell_.size(); ++c) {
                if (!(geo_cell_[c] & 1U)) continue;
                for (unsigned p = 0; p < 496; ++p) {
                    if (!geo_fhas_[p] && !geo_rhas_[p]) continue;
                    EndpointFacts e;
                    e.cell = c; e.port = static_cast<std::uint16_t>(p);
                    e.x = int(c % 120); e.y = int(c / 120);
                    e.node = static_cast<std::uint32_t>(c * 496 + p);
                    const auto table = a.endpoint_geometry_words(e, e);
                    const auto mine = geometry_words(e, e);
                    ++checked;
                    if (table.first != mine.first || table.last != mine.last) ++mismatches;
                }
            }
            std::cerr << "[c100-geometry] verified cell x port words=" << checked << " mismatches=" << mismatches << std::endl;
            if (mismatches) geo_fast_ = false;
        }
#else
        (void)a;
#endif
    }

    // ---- crossable-Block geometry (unchanged P38/P49 contract) ----
    unsigned defect_yline(int a, int b) const {
        const unsigned first = defect_yline_prefix_[static_cast<unsigned>(a)];
        const unsigned second = defect_yline_prefix_[static_cast<unsigned>(b)];
        return first < second ? second - first : first - second;
    }
    unsigned reference_defect_detour(int sy, int ty) const {
        const DefectBlockBand* selected = nullptr;
        for (const auto& block : defect_block_bands_)
            if (block.lower <= sy && sy <= block.upper && block.lower <= ty && ty <= block.upper) { selected = &block; break; }
        if (!selected) return kInfiniteDelay;
        unsigned detour = kInfiniteDelay;
        const unsigned direct_line = defect_yline(sy, ty);
        for (const int bypass_y : {int(selected->lower) - 1, int(selected->upper) + 1}) {
            if (bypass_y < 0 || bypass_y >= 550) continue;
            const int extra = std::abs(sy - bypass_y) + std::abs(ty - bypass_y) - std::abs(ty - sy);
            const unsigned routed_line = defect_yline(sy, bypass_y) + defect_yline(bypass_y, ty);
            if (extra < 0 || routed_line < direct_line) throw std::runtime_error("C100 reference detour contract");
            detour = std::min(detour, (125U * static_cast<unsigned>(extra) + 6U) / 12U + routed_line - direct_line);
        }
        if (detour == kInfiniteDelay) throw std::runtime_error("C100 reference bypass domain");
        return detour;
    }
    unsigned row_defect_detour(int sy, int ty) const {
        const auto first = defect_row_cost_[unsigned(sy)], second = defect_row_cost_[unsigned(ty)];
        if (!(first >> 16) || ((first ^ second) >> 16)) return kInfiniteDelay;
        return std::min(first & 65535U, second & 65535U);
    }
    void load_defect(const Architecture& a) {
        unsigned defect_blocks = 0;
        for (const auto& block : a.block_gaps()) {
            if (!block.horizontal_crossable) continue;
            if (defect_blocks >= defect_block_bands_.size() || block.left != 76 || block.right != 89 ||
                block.horizontal_cross_delay != 292 || block.vertical_crossable)
                throw std::runtime_error("C100 crossable Block contract");
            if (block.upper - block.lower > kBandY)
                throw std::runtime_error("C100 crossable Block taller than the exact band");
            defect_block_bands_[defect_blocks++] = {block.lower, block.upper};
        }
        if (defect_blocks != defect_block_bands_.size() || a.line_crossing_delay(76, 0, 90, 0) != 0)
            throw std::runtime_error("C100 crossable corridor contract");
        for (unsigned y = 0; y < defect_yline_prefix_.size(); ++y) {
            const auto value = a.line_crossing_delay(100, 0, 100, static_cast<int>(y));
            if (value > std::numeric_limits<std::uint16_t>::max() || (y && value < defect_yline_prefix_[y - 1]))
                throw std::runtime_error("C100 horizontal Line prefix contract");
            defect_yline_prefix_[y] = static_cast<std::uint16_t>(value);
        }
        for (unsigned y = 0; y < 550; ++y) {
            unsigned band = 0;
            for (unsigned i = 0; i < defect_block_bands_.size(); ++i) {
                const auto& block = defect_block_bands_[i];
                if (block.lower <= int(y) && int(y) <= block.upper) {
                    if (band) throw std::runtime_error("C100 overlapping crossable bands");
                    band = i + 1;
                }
            }
            if (band) {
                const auto detour = reference_defect_detour(int(y), int(y));
                if (detour >= 65536U) throw std::runtime_error("C100 row detour width");
                defect_row_cost_[y] = (band << 16) | detour;
            }
        }
        for (int sy = 0; sy < 550; ++sy)
            for (int ty = 0; ty < 550; ++ty)
                if (row_defect_detour(sy, ty) != reference_defect_detour(sy, ty))
                    throw std::runtime_error("C100 row detour exhaustive equivalence");
    }

    // ---- core graph ----
    void build_core_graph(const Architecture& a) {
        std::array<std::int16_t, 496> class_of_port;
        class_of_port.fill(-1);
        for (unsigned sc = 0; sc < 208; ++sc) class_of_port[source_[sc]] = static_cast<std::int16_t>(sc);
        graph_.n_src = 208; graph_.n_tgt = 288;
        graph_.hub_of_src.assign(208, 0xffffU);
        for (unsigned sc = 0; sc < 208; ++sc)
            if (a.reverse_net_to(source_[sc]) != nullptr) {
                graph_.hub_of_src[sc] = static_cast<std::uint16_t>(graph_.src_of_hub.size());
                graph_.src_of_hub.push_back(static_cast<std::uint16_t>(sc));
            }
        graph_.n_hub = static_cast<unsigned>(graph_.src_of_hub.size());
        if (graph_.n_hub != kHubs) throw std::runtime_error("C100 hub count");
        graph_.edge_begin.assign(1, 0);
        for (unsigned sc = 0; sc < 208; ++sc) {
            std::map<std::tuple<unsigned, int, int>, unsigned> best;
            for (const auto& edge : a.arcs_from(source_[sc])) {
                const auto* net = a.net_from(edge.target_port);
                if (!net) continue;
                const int landing = class_of_port[net->target_port];
                if (landing < 0 || graph_.hub_of_src[unsigned(landing)] == 0xffffU)
                    throw std::runtime_error("C100 Net landing contract");
                const auto key = std::make_tuple(unsigned(graph_.hub_of_src[unsigned(landing)]),
                                                 int(net->delta_x), int(net->delta_y));
                const auto found = best.find(key);
                if (found == best.end() || edge.delay < found->second) best[key] = edge.delay;
            }
            for (const auto& [key, delay] : best)
                graph_.edges.push_back({static_cast<std::uint16_t>(std::get<0>(key)),
                                        static_cast<std::int16_t>(std::get<1>(key)),
                                        static_cast<std::int16_t>(std::get<2>(key)),
                                        static_cast<std::uint16_t>(delay)});
            graph_.edge_begin.push_back(static_cast<std::uint32_t>(graph_.edges.size()));
        }
        in_.assign(288, InList{});
        dense_delay_.assign(std::size_t(288) * kHubs, 0x7f00U);
        dense_delay8_.assign(std::size_t(288) * kHubs, 255U);
        for (unsigned p = 0; p < 496; ++p) {
            const int tc = target_[p];
            if (tc < 0) continue;
            std::map<unsigned, unsigned> best;
            for (const auto& edge : a.reverse_arcs_from(static_cast<std::uint16_t>(p))) {
                const int sc = class_of_port[edge.target_port];       // reverse Arc stores the source port
                if (sc < 0) throw std::runtime_error("C100 reverse Arc contract");
                const unsigned hub = graph_.hub_of_src[unsigned(sc)];
                if (hub == 0xffffU) continue;                          // same-cell logic Arc: direct certificate
                const auto found = best.find(hub);
                if (found == best.end() || edge.delay < found->second) best[hub] = edge.delay;
            }
            if (best.empty() || best.size() > 40) throw std::runtime_error("C100 target fan-in");
            auto& list = in_[unsigned(tc)];
            for (const auto& [hub, delay] : best) {
                list.hub[list.count] = static_cast<std::uint8_t>(hub);
                list.delay[list.count] = static_cast<std::uint16_t>(delay);
                ++list.count;
            }
            for (unsigned i = 0; i < list.count; ++i)
                dense_delay_[std::size_t(tc) * kHubs + list.hub[i]] = list.delay[i];
            for (unsigned i = 0; i < list.count; ++i) {
                if (list.delay[i] >= 255U) throw std::runtime_error("C100 Arc delay exceeds the byte lane");
                dense_delay8_[std::size_t(tc) * kHubs + list.hub[i]] = static_cast<std::uint8_t>(list.delay[i]);
            }
            // Neutral padding: value + 0xffff can never be the minimum while a
            // real Arc exists (all band values are below 0x10000 - 0x10000/2).
            while (list.count % 4) {
                list.hub[list.count] = list.hub[0];
                list.delay[list.count] = 0xffffU;
                ++list.count;
            }
        }
    }

#if C100_SHARED_TC_SUPPORTED
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
#include "c100_far_edge_coeff_record_layout.inc"
#endif
    void initialize_shared_tc(bool far3_layout) {
        if(shared_tc_active_)return;
        if(!row_avx2_ || !far3_layout || far_classes_!=C100_FAR_CLASSES || far_block_bytes_!=c100sharedtc::kFarBlockBytes ||
           (farblk_.size()!=c100sharedtc::kFarBytes
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            && !farblk_.empty()
#endif
           ) || kBandX!=c100sharedtc::kBandX || kBandY!=50 || kInner!=16 ||
           C100_MARGIN_X>16 || C100_MARGIN_Y>20 || std::getenv("C100_LOGIC_BY_ACC")!=nullptr)return;
        if(in_.size()!=c100sharedtc::kTargets ||
           dense_delay8_.size()!=std::size_t(c100sharedtc::kTargets)*kHubs ||
           dense_delay_.size()!=std::size_t(c100sharedtc::kTargets)*kHubs)return;
        std::array<std::uint8_t,kHubs> expected;
        for(unsigned tc=0;tc<c100sharedtc::kTargets;++tc) {
            const auto& list=in_[tc];
            if(!list.count || list.count>40U || list.count%4U)return;
            expected.fill(255U);unsigned minimum=255U;
            for(unsigned i=0;i<list.count;++i) {
                const unsigned d=list.delay[i];if(d==65535U)continue;
                const unsigned h=list.hub[i];
                if(h>=kHubs || d<48U || d>=255U || expected[h]!=255U)return;
                expected[h]=static_cast<std::uint8_t>(d);minimum=std::min(minimum,d);
            }
            if(minimum==255U)return;
            for(unsigned h=0;h<kHubs;++h) {
                const auto index=std::size_t(tc)*kHubs+h;
                if(dense_delay8_[index]!=expected[h] ||
                   dense_delay_[index]!=(expected[h]==255U?0x7f00U:unsigned(expected[h])))return;
            }
            shared_tc_min_arc_[tc]=static_cast<std::uint16_t>(minimum);
        }
        // All small-table checks precede representation activation. Use real
        // byte and uint16 objects for the two producers, with no full model copy.
        std::vector<std::uint8_t>(c100sharedtc::kOuterScratchBytes).swap(shared_tc_outer_scratch_);
        std::vector<std::uint16_t>(c100sharedtc::kInnerScratchValues).swap(shared_tc_inner_scratch_);
        shared_tc_stats_.outer_scratch_bytes=shared_tc_outer_scratch_.capacity();
        shared_tc_stats_.inner_scratch_bytes=2U*shared_tc_inner_scratch_.capacity();
        shared_tc_stats_.small_payload_bytes=shared_tc_stats_.outer_scratch_bytes+shared_tc_stats_.inner_scratch_bytes+
            sizeof(shared_tc_min_arc_)+sizeof(shared_tc_stats_)+sizeof(shared_tc_active_)+
            sizeof(shared_tc_outer_scratch_)+sizeof(shared_tc_inner_scratch_)+c100sharedtc::kLocalPayloadReserve;
        if(shared_tc_stats_.small_payload_bytes>c100sharedtc::kSmallPayloadLimit)
            throw std::runtime_error("C100 shared TC small payload budget");
        shared_tc_active_=true;
    }
    std::uint8_t* kernel_arena_data() {
#if C100_MAIN_PACKED10
        return reinterpret_cast<std::uint8_t*>(main_packed10_arena_.data());
#else
        return arena_.data();
#endif
    }
    const std::uint8_t* kernel_arena_data()const {
#if C100_MAIN_PACKED10
        return reinterpret_cast<const std::uint8_t*>(main_packed10_arena_.data());
#else
        return arena_.data();
#endif
    }
    std::size_t kernel_arena_size()const {
#if C100_MAIN_PACKED10
        return c100mainpacked10::kArenaBytes; // only initialized main/inner region, not future staging
#else
        return arena_.size();
#endif
    }
#if C100_MAIN_PACKED10
    std::uint16_t horizontal_coefficient_code(std::uint32_t token,unsigned tc)const {
#if C100_COMPACT77_C16
        if(far_edge_coeff_record_mode_) {
            if(c100farec556::coefficient_edge_row(c100farec556::logical_row(token)))
                return std::uint16_t(far_edge_coeff_record_[c100farec556::coefficient_word(token,tc)]);
            return horizontal_coefficients_[c100farec556::compact_index(token,tc)];
        }
#endif
        return horizontal_coefficients_[c100sharedtc::coefficient_index(token,tc)];
    }
#include "c100_main_packed10_runtime.inc"
#endif
    const std::uint8_t* shared_tc_edge_byte(std::uint32_t index,unsigned tc)const {
        const std::size_t group=index/c100sharedtc::kColumns;
        const unsigned x=index%c100sharedtc::kColumns;
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        if(far_edge_coeff_record_staging_)return far_edge_q_.data()+c100farec556::q_index(group,tc,x);
#endif
        return farblk_.data()+(group*c100sharedtc::kTargets+tc)*far_block_bytes_+edge_off_[x];
    }
    std::uint32_t shared_tc_edge_value(std::uint32_t index,unsigned tc)const {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        if(far_edge_coeff_record_mode_)return far_edge_coeff_record_[c100farec556::absolute_index(index,tc)]&65535U;
#endif
        return std::uint32_t(edge_base_[index])+shared_tc_min_arc_[tc]+*shared_tc_edge_byte(index,tc);
    }
#if C100_HORIZONTAL_HALF_BAND
    std::uint32_t shared_tc_stored_value(std::uint32_t token,unsigned tc)const {
#else
    std::uint32_t shared_tc_row_value(std::uint32_t token,unsigned tc)const {
#endif
        // Called only for a nonresolved row; shared classification must precede
        // the physical inner threshold because the high bit is not an address.
        if(c100sharedtc::shared(token)) {
            const auto index=c100sharedtc::shared_index(token);
            return shared_tc_edge_value(index,tc);
        }
        const auto* row=kernel_arena_data()+token;
#if R212_INNER_FLOOR
        if(token>=inner_begin_&&inner_floor_ready_)return c100sharedtc::read_u16(inner_floor_word_at(token,tc));
#endif
        if(token>=inner_begin_)return c100sharedtc::read_u16(row+2U*tc);
#if C100_MAIN_PACKED10
        return main_packed10_ready_?c100mainpacked10::read(row,tc):
            c100mainpacked10::read_aligned(main_packed10_arena_.data()+token/4U,tc);
#else
        return c100sharedtc::read_u16(row)+shared_tc_min_arc_[tc]+row[2U+tc];
#endif
    }
#if C100_COEFF16_BIASED
#include "c100_coeff16_biased.inc"
#elif C100_HORIZONTAL_COEFF
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    std::uint64_t build_horizontal_main_coefficients(std::uint32_t* out,
                                                    const std::uint8_t* low,const std::uint8_t* high)const {
        const auto low_base=_mm256_set1_epi32(int(c100sharedtc::read_u16(low)));
        const auto high_base=_mm256_set1_epi32(int(c100sharedtc::read_u16(high)));
        const auto zero=_mm256_setzero_si256(),limit=_mm256_set1_epi32(65535);
        const auto escape=_mm256_set1_epi32(-65536); // 0xffff0000
        auto counts=zero;
        static_assert(c100sharedtc::kTargets%8U==0,"complete coefficient vectors");
        for(unsigned tc=0;tc<c100sharedtc::kTargets;tc+=8) {
            const auto arc=_mm256_cvtepu16_epi32(_mm_loadu_si128(
                reinterpret_cast<const __m128i*>(shared_tc_min_arc_.data()+tc)));
            const auto lo=_mm256_add_epi32(_mm256_add_epi32(low_base,arc),_mm256_cvtepu8_epi32(
                _mm_loadl_epi64(reinterpret_cast<const __m128i*>(low+2U+tc))));
            const auto hi=_mm256_add_epi32(_mm256_add_epi32(high_base,arc),_mm256_cvtepu8_epi32(
                _mm_loadl_epi64(reinterpret_cast<const __m128i*>(high+2U+tc))));
            // Real outer values <=65534+254+255, so signed32 comparison and
            // subtraction are exact; they cannot be the uint32 INF sentinel.
            const auto slope=_mm256_max_epi32(_mm256_sub_epi32(hi,lo),zero);
            const auto bad=_mm256_cmpgt_epi32(hi,limit);
            const auto packed=_mm256_or_si256(_mm256_slli_epi32(slope,16),hi);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(out+tc),_mm256_blendv_epi8(packed,escape,bad));
            counts=_mm256_sub_epi32(counts,bad);
        }
        alignas(32) std::uint32_t escaped[8];
        _mm256_store_si256(reinterpret_cast<__m256i*>(escaped),counts);
        std::uint64_t count=0;
        for(const auto value:escaped)count+=value;
        return count;
    }
    void build_horizontal_coefficients() {
        const auto started=std::chrono::steady_clock::now();
        horizontal_coefficients_.resize(c100sharedtc::kCoefficientValues);
        c100_hint_huge_pages(horizontal_coefficients_.data(),c100sharedtc::kCoefficientBytes);
        std::uint64_t escaped=0;
        for(unsigned sc=0;sc<c100sharedtc::kSources;++sc)
            for(int dy=-c100sharedtc::kBandY;dy<=c100sharedtc::kBandY;++dy)
                for(unsigned negative=0;negative<2U;++negative)
                    for(unsigned phase=0;phase<10U;++phase) {
                        const int sign=negative?-1:1;
                        const auto low=c100sharedtc::row_token(sc,sign*int(40U+phase),dy);
                        const auto high=c100sharedtc::row_token(sc,sign*int(50U+phase),dy);
                        auto* out=horizontal_coefficients_.data()+
                            std::size_t(c100sharedtc::coefficient_row(sc,dy,negative,phase))*c100sharedtc::kTargets;
                        if(!c100sharedtc::edge(dy)) {
                            // Anchor |dx|>=40 excludes inner rows. Both are
                            // contiguous 290-byte main rows with all288 tc.
                            escaped+=build_horizontal_main_coefficients(out,kernel_arena_data()+low,kernel_arena_data()+high);
                        } else {
                            const auto li=c100sharedtc::shared_index(low),hi=c100sharedtc::shared_index(high);
                            for(unsigned tc=0;tc<c100sharedtc::kTargets;++tc) {
                                const auto lo=shared_tc_edge_value(li,tc);
                                const auto hv=shared_tc_edge_value(hi,tc);
                                const auto packed=c100sharedtc::pack_coefficient(lo,hv);
                                out[tc]=packed;
                                escaped+=unsigned(packed==c100sharedtc::kCoefficientEscape);
                            }
                        }
                    }
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
        std::cerr<<"[c100-r170] horizontal_coeff=1 rows="<<c100sharedtc::kCoefficientRows
                 <<" values="<<horizontal_coefficients_.size()<<" coefficient_bytes="<<c100sharedtc::kCoefficientBytes
                 <<" allocated_bytes="<<4U*horizontal_coefficients_.capacity()<<" escapes="<<escaped
                 <<" coefficient_seconds="<<seconds<<" descriptor_bytes="<<sizeof(PreparedAccess)<<'\n';
    }
#endif
#if C100_HORIZONTAL_HALF_BAND
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
    // Supplied low16 is already loaded. Escape reads only the original stored L/H anchors.
    std::uint32_t edge_coeff_loaded_core(std::uint32_t token,unsigned tc,std::uint32_t word)const {
        const auto code=std::uint16_t(word);
        if(!c100sharedtc::extended(token))return code;
        if(code!=c100sharedtc::kCoefficient16Escape)return c100sharedtc::coefficient16_value(code,token&7U);
        const auto e=c100sharedtc::extension(token);
        return c100sharedtc::extend_value(shared_tc_stored_value(e.low,tc),shared_tc_stored_value(e.high,tc),e.steps);
    }
#endif
    std::uint32_t shared_tc_row_value(std::uint32_t token,unsigned tc)const {
        if(!c100sharedtc::extended(token))return shared_tc_stored_value(token,tc);
#if C100_MAIN_PACKED10
        return main_packed10_extension_value(token,tc);
#else
#if C100_HORIZONTAL_COEFF
        const auto packed=horizontal_coefficients_[c100sharedtc::coefficient_index(token,tc)];
#if C100_COEFF16_BIASED
        if(packed!=c100sharedtc::kCoefficient16Escape)
            return c100sharedtc::coefficient16_value(packed,token&7U);
#else
        if(packed!=c100sharedtc::kCoefficientEscape)
            return c100sharedtc::coefficient_value(packed,token&7U);
#endif
#endif
        const auto e=c100sharedtc::extension(token);
        return c100sharedtc::extend_value(shared_tc_stored_value(e.low,tc),shared_tc_stored_value(e.high,tc),e.steps);
#endif
    }
    void prefetch_shared_tc_stored_row(std::uint32_t token,unsigned tc)const {
#else
    void prefetch_shared_tc_row(std::uint32_t token,unsigned tc)const {
#endif
#if defined(__GNUC__) || defined(__clang__)
        if(token==kResolved)return;
        if(c100sharedtc::shared(token)) {
            const auto index=c100sharedtc::shared_index(token);
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_) {
                __builtin_prefetch(far_edge_coeff_record_.data()+c100farec556::absolute_index(index,tc),0,1);
                return;
            }
#endif
#if C100_UNIFIED_COST_OWNER
            __builtin_prefetch(edge_base_.data()+2U*index,0,1);
#else
            __builtin_prefetch(edge_base_.data()+index,0,1);
#endif
            __builtin_prefetch(shared_tc_edge_byte(index,tc),0,1);
        } else {
            const auto* row=kernel_arena_data()+token;
            if(token>=inner_begin_) {
#if R212_INNER_FLOOR
                __builtin_prefetch(inner_floor_ready_?inner_floor_word_at(token,tc):row+2U*tc,0,1);
#else
                __builtin_prefetch(row+2U*tc,0,1);
#endif
            } else {
#if C100_MAIN_PACKED10
                __builtin_prefetch(row+tc+(tc>>2U),0,1);
#else
                __builtin_prefetch(row,0,1);
                __builtin_prefetch(row+2U+tc,0,1);
#endif
            }
        }
#else
        (void)token;(void)tc;
#endif
    }
#if C100_HORIZONTAL_HALF_BAND
    void prefetch_shared_tc_row(std::uint32_t token,unsigned tc)const {
        if(!c100sharedtc::extended(token)) {prefetch_shared_tc_stored_row(token,tc);return;}
#if C100_HORIZONTAL_COEFF
#if defined(__GNUC__) || defined(__clang__)
#if C100_UNIFIED_COST_OWNER
#if C100_COMPACT77_C16
        if(far_edge_coeff_record_mode_) {
            if(c100farec556::coefficient_edge_row(c100farec556::logical_row(token)))
                __builtin_prefetch(far_edge_coeff_record_.data()+c100farec556::coefficient_word(token,tc),0,1);
            else __builtin_prefetch(horizontal_coefficients_.data()+2U*c100farec556::compact_index(token,tc),0,1);
            return;
        }
#endif
        __builtin_prefetch(horizontal_coefficients_.data()+2U*c100sharedtc::coefficient_index(token,tc),0,1);
#else
        __builtin_prefetch(horizontal_coefficients_.data()+c100sharedtc::coefficient_index(token,tc),0,1);
#endif
#endif
#else
        const auto e=c100sharedtc::extension(token);
        prefetch_shared_tc_stored_row(e.low,tc);
        prefetch_shared_tc_stored_row(e.high,tc);
#endif
    }
#endif
    template<class RowFn>
    void pack_shared_tc_source(unsigned sc,RowFn& row) {
        static_assert(kColsPad==c100sharedtc::kReadColumns,"R130 original solver read width");
        alignas(16) std::uint16_t base[kColsPad];
        auto* clipped=shared_tc_outer_scratch_.data();
        auto* outer=clipped+c100sharedtc::kClipBytes;
        for(int dy=-kBandY;dy<=kBandY;++dy) {
            std::fill(base,base+kColsPad,std::uint16_t(0xffffU));
            for(unsigned h=0;h<kHubs;++h)accumulate(base,row(h,dy),0,kColsPad);
            const bool edge=c100sharedtc::edge(dy);
            for(unsigned x=0;x<c100sharedtc::kColumns;++x) {
                if(base[x]==65535U)throw std::runtime_error("C100 band cell unreachable");
                if(edge) {
                    ++shared_tc_stats_.edge_base_checks;
                    shared_tc_stats_.edge_base_max=std::max(shared_tc_stats_.edge_base_max,std::uint64_t(base[x]));
                    if(std::uint32_t(base[x])+302U>=65535U)
                        throw std::runtime_error("C100 shared TC edge base premise sc="+std::to_string(sc)+
                            " dy="+std::to_string(dy)+" x="+std::to_string(int(x)-kBandX)+" base="+std::to_string(base[x]));
                }
            }
            for(unsigned h=0;h<kHubs;++h) {
                const auto* values=row(h,dy);
                auto* codes=clipped+std::size_t(h)*c100sharedtc::kPaddedX;
                for(unsigned x=0;x<c100sharedtc::kReadColumns;x+=16)
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(codes+x),saturated_code(values+x,base+x,0));
                // Original read240/pad256 has one extra vector; R168 reads
                // all128 slots and must not write a padding vector past128.
                for(unsigned x=c100sharedtc::kReadColumns;x<c100sharedtc::kPaddedX;x+=16)
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(codes+x),_mm_set1_epi8(-1));
            }
            c100sharedtc::construct_outer(outer,clipped,in_.data(),shared_tc_min_arc_.data(),shared_tc_stats_);
            if(edge) {
                const unsigned sign=dy<0?1U:0U,phase=unsigned(std::abs(dy)-c100sharedtc::kEdgeFirst);
                const auto first=edge_index(sc,sign,phase,0);
                for(unsigned x=0;x<c100sharedtc::kColumns;++x)edge_base_[first+x]=base[x];
                for(unsigned tc=0;tc<c100sharedtc::kTargets;++tc) {
                    const auto* values=outer+std::size_t(tc)*c100sharedtc::kPaddedX;
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                    if(far_edge_coeff_record_staging_) {
                        const auto group=std::size_t(first)/c100sharedtc::kColumns;
                        std::memcpy(far_edge_q_.data()+c100farec556::q_index(group,tc,0),values,c100sharedtc::kColumns);
                    } else
#endif
                    {
                    auto* destination=farblk_.data()+far_block_index(sc,sign,phase,tc)*far_block_bytes_;
                    for(unsigned x=0;x<c100sharedtc::kColumns;++x)destination[edge_off_[x]]=values[x];
                    }
                }
                shared_tc_stats_.shared_rows+=c100sharedtc::kColumns;
                shared_tc_stats_.outer_stored_values+=std::uint64_t(c100sharedtc::kColumns)*c100sharedtc::kTargets;
            } else {
#if C100_MAIN_PACKED10
                pack_main_packed10_row_group(sc,dy,base,outer);
#else
                // Tile the target-major producer into query-major rows. Each
                //16x16 byte transpose reuses the existing exact SSE2 helper.
                // The final load includes padding, but only real columns
                // are stored, and inner shadow rows stay absent.
                static_assert(c100sharedtc::kTargets%16==0,"complete target tiles");
                for(unsigned x0=0;x0<c100sharedtc::kColumns;x0+=16) {
                    std::uint8_t* destinations[16]{};
                    const unsigned count=std::min(16U,c100sharedtc::kColumns-x0);
                    for(unsigned lane=0;lane<count;++lane) {
                        const unsigned x=x0+lane;const int dx=int(x)-kBandX;
                        if(c100sharedtc::inner(dx,dy)) {++shared_tc_stats_.shadow_rows;continue;}
                        destinations[lane]=kernel_arena_data()+c100sharedtc::main_offset(sc,dx,dy);
                        c100sharedtc::write_u16(destinations[lane],base[x]);
                        ++shared_tc_stats_.main_rows;
                        shared_tc_stats_.outer_stored_values+=c100sharedtc::kTargets;
                    }
                    for(unsigned tc=0;tc<c100sharedtc::kTargets;tc+=16) {
                        __m128i block[16];
                        for(unsigned lane=0;lane<16;++lane)
                            block[lane]=_mm_loadu_si128(reinterpret_cast<const __m128i*>(
                                outer+std::size_t(tc+lane)*c100sharedtc::kPaddedX+x0));
                        transpose16x16_u8(block);
                        for(unsigned lane=0;lane<count;++lane)
                            if(destinations[lane])_mm_storeu_si128(reinterpret_cast<__m128i*>(
                                destinations[lane]+2U+tc),block[lane]);
                    }
                }
#endif
            }
            if(dy>=-kInner && dy<=kInner) {
                constexpr unsigned first_x=kBandX-kInner;
                auto* tile=shared_tc_inner_scratch_.data();
                const auto inner_row=[&](unsigned h){return row(h,dy)+first_x;};
#if C100_NEAR_WINNER_STATE
                if(local_proposal_order_.captures(dy)){
                    c100sharedtc::construct_inner<true>(tile,base+first_x,in_.data(),inner_row,shared_tc_stats_,local_proposal_order_.scratch());
                    local_proposal_order_.capture(sc,dy,in_.data());
                }else
#endif
                c100sharedtc::construct_inner(tile,base+first_x,in_.data(),inner_row,shared_tc_stats_);
#if C100_NEAR_WINNER_STATE
                if(dy>=-C100NearWinnerState::kRadius && dy<=C100NearWinnerState::kRadius)
                    near_winner_state_.capture(sc,dy,tile,in_.data(),
                        [&](unsigned h){return row(h,dy)+first_x;});
#endif
                // The48 input lanes fit the read width (start103 originally,
                // start43 in R168). Only33 output columns are retained.
                static_assert(first_x+c100sharedtc::kInnerPaddedX<=c100sharedtc::kReadColumns,"inner read coverage");
                for(unsigned x=0;x<c100sharedtc::kInnerSide;++x) {
                    auto* destination=kernel_arena_data()+c100sharedtc::inner_offset(sc,int(x)-kInner,dy);
                    for(unsigned tc=0;tc<c100sharedtc::kTargets;++tc)
                        c100sharedtc::write_u16(destination+2U*tc,tile[std::size_t(tc)*c100sharedtc::kInnerPaddedX+x]);
                    ++shared_tc_stats_.inner_rows;
                }
            }
        }
    }
    void finish_shared_tc_build() {
        const auto& s=shared_tc_stats_;
        if(s.main_rows!=c100sharedtc::kProducerMainRows || s.shared_rows!=c100sharedtc::kSharedRows ||
           s.inner_rows!=c100sharedtc::kInnerRows || s.shadow_rows!=c100sharedtc::kInnerRows ||
           s.edge_base_checks!=c100sharedtc::kSharedRows ||
           s.outer_values!=std::uint64_t(c100sharedtc::kOuterSlots)*c100sharedtc::kTargets ||
           s.outer_padded_values!=std::uint64_t(208)*101*288*c100sharedtc::kPaddedX ||
           s.outer_stored_values!=std::uint64_t(c100sharedtc::kProducerMainRows+c100sharedtc::kSharedRows)*288 ||
           s.inner_values!=std::uint64_t(c100sharedtc::kInnerRows)*288 ||
           s.inner_padded_values!=std::uint64_t(208)*33*288*48 || s.inner_init_vectors!=std::uint64_t(208)*33*288*3)
            throw std::runtime_error("C100 shared TC construction coverage");
#if C100_NEAR_WINNER_STATE
        near_winner_state_.finish();
#endif
        // Release actual allocations, not just their element counts, before
        // build_band returns and the crossing/FAR loader workspaces are created.
        std::vector<std::uint8_t>().swap(shared_tc_outer_scratch_);
        std::vector<std::uint16_t>().swap(shared_tc_inner_scratch_);
    }
#endif
#if C100_SHARED_TC
    void report_shared_tc()const {
#if C100_SHARED_TC_SUPPORTED
        const auto& s=shared_tc_stats_;
        const std::size_t live=shared_tc_outer_scratch_.capacity()+2U*shared_tc_inner_scratch_.capacity();
        const std::size_t small=shared_tc_active_?s.small_payload_bytes:
            sizeof(shared_tc_min_arc_)+sizeof(shared_tc_stats_)+sizeof(shared_tc_active_)+
            sizeof(shared_tc_outer_scratch_)+sizeof(shared_tc_inner_scratch_);
        std::cerr<<"[c100-r130] shared_tc="<<unsigned(shared_tc_active_)<<" profile_supported=1 row_avx2="<<unsigned(row_avx2_)
                 <<" main_rows="<<s.main_rows<<" shared_rows="<<s.shared_rows<<" inner_rows="<<s.inner_rows
                 <<" shadow_rows="<<s.shadow_rows<<" outer_slots="<<s.main_rows+s.shared_rows+s.shadow_rows
                 <<" outer_values="<<s.outer_values<<" outer_padded_values="<<s.outer_padded_values
                 <<" outer_relax="<<s.outer_relax<<" outer_stored_values="<<s.outer_stored_values
                 <<" inner_values="<<s.inner_values<<" inner_padded_values="<<s.inner_padded_values
                 <<" inner_relax="<<s.inner_relax<<" inner_init_vectors="<<s.inner_init_vectors
                 <<" edge_base_checks="<<s.edge_base_checks<<" edge_base_max="<<s.edge_base_max
                 <<" arena_bytes="<<kernel_arena_size()<<" far_bytes="<<farblk_.size()<<" edge_base_bytes="<<2U*edge_base_.size()
                 <<" main_bytes="<<inner_begin_<<" inner_bytes="<<kernel_arena_size()-inner_begin_-64U
                 <<" inner_begin="<<inner_begin_<<" minima_bytes="<<sizeof(shared_tc_min_arc_)
                 <<" outer_scratch_bytes="<<s.outer_scratch_bytes<<" inner_scratch_bytes="<<s.inner_scratch_bytes
                 <<" local_payload_reserve="<<(shared_tc_active_?c100sharedtc::kLocalPayloadReserve:0)
                 <<" scratch_live_bytes="<<live<<" scratch_released="<<unsigned(shared_tc_active_ && live==0)
                 <<" small_payload_bytes="<<small<<'\n';
#else
        std::cerr<<"[c100-r130] shared_tc=0 profile_supported=0 row_avx2="<<unsigned(row_avx2_)
                 <<" main_rows=0 shared_rows=0 inner_rows=0 shadow_rows=0 outer_slots=0"
                 <<" outer_values=0 outer_padded_values=0 outer_relax=0 outer_stored_values=0"
                 <<" inner_values=0 inner_padded_values=0 inner_relax=0 inner_init_vectors=0 edge_base_checks=0 edge_base_max=0"
                 <<" arena_bytes="<<kernel_arena_size()<<" far_bytes="<<farblk_.size()<<" edge_base_bytes="<<2U*edge_base_.size()
                 <<" main_bytes="<<inner_begin_<<" inner_bytes="<<kernel_arena_size()-inner_begin_-64U<<" inner_begin="<<inner_begin_
                 <<" minima_bytes=0 outer_scratch_bytes=0 inner_scratch_bytes=0 local_payload_reserve=0"
                 <<" scratch_live_bytes=0 scratch_released=0 small_payload_bytes=0\n";
#endif
    }
#endif

    // ---- exact band ----
    static std::size_t band_row_index(unsigned sc, int dx, int dy) {
        return (std::size_t(sc) * kRows + unsigned(dy + kBandY)) * kCols + unsigned(dx + kBandX);
    }
    std::uint32_t row_offset(unsigned sc, int dx, int dy) const {
#if C100_SHARED_TC_SUPPORTED
        if(shared_tc_active_)return c100sharedtc::row_token(sc,dx,dy);
#endif
        if (unsigned(dx + kInner) <= unsigned(2 * kInner) && unsigned(dy + kInner) <= unsigned(2 * kInner))
            return static_cast<std::uint32_t>(inner_begin_ + ((std::size_t(sc) * kInnerSide + unsigned(dy + kInner)) *
                                                              kInnerSide + unsigned(dx + kInner)) * kInnerRowBytes);
        return static_cast<std::uint32_t>(band_row_index(sc, dx, dy) * kRowBytes);
    }
    // Pack one source class: hub-row minimum (u16) + saturated 8-bit offsets for
    // the whole band, and full 16-bit rows in the inner square.
    // Vector-rounded reads beyond the stored dx range lie in the solver
    // margin (or row padding) and are never stored as model columns.
    static constexpr int kColsPad = (kCols + 15) / 16 * 16;
    template <class RowFn>
    void pack_source(unsigned sc, RowFn&& row) {
#if C100_SHARED_TC_SUPPORTED
        if(shared_tc_active_) {
            pack_shared_tc_source(sc,row);
            return;
        }
#endif
        alignas(16) std::uint16_t base[kColsPad];
        __m128i block[16];
        for (int dy = -kBandY; dy <= kBandY; ++dy) {
            std::fill(base, base + kColsPad, std::uint16_t(0xffffU));
            for (unsigned h = 0; h < kHubs; ++h) accumulate(base, row(h, dy), 0, kColsPad);
            std::uint8_t* out = kernel_arena_data() + band_row_index(sc, -kBandX, dy) * kRowBytes;
            for (int x = 0; x < kCols; ++x) {
                if (base[x] == 0xffffU) throw std::runtime_error("C100 band cell unreachable");
                out[std::size_t(x) * kRowBytes] = static_cast<std::uint8_t>(base[x] & 255U);
                out[std::size_t(x) * kRowBytes + 1] = static_cast<std::uint8_t>(base[x] >> 8U);
            }
            // delta = min(value - base, 255): 16 hubs x 16 columns per transpose
            for (unsigned h0 = 0; h0 < kHubs; h0 += 16)
                for (int x0 = 0; x0 < kCols; x0 += 16) {
                    for (unsigned i = 0; i < 16; ++i) block[i] = saturated_code(row(h0 + i, dy) + x0, base + x0, 0);
                    transpose16x16_u8(block);
                    const int n = std::min(16, kCols - x0);
                    for (int j = 0; j < n; ++j)
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + std::size_t(x0 + j) * kRowBytes + 2 + h0), block[j]);
                }
            if (dy >= -kInner && dy <= kInner) {
                for (unsigned h = 0; h < kHubs; ++h) {
                    const std::uint16_t* values = row(h, dy) + (kBandX - kInner);
                    for (int x = 0; x < kInnerSide; ++x) {
                        std::uint8_t* cell = kernel_arena_data() + inner_begin_ +
                            ((std::size_t(sc) * kInnerSide + unsigned(dy + kInner)) * kInnerSide + unsigned(x)) *
                                kInnerRowBytes + 2U * h;
                        cell[0] = static_cast<std::uint8_t>(values[x] & 255U);
                        cell[1] = static_cast<std::uint8_t>(values[x] >> 8U);
                    }
                }
            }
        }
    }
    // 16x16 byte transpose (SSE2): r[i][j] -> r[j][i].
    static void transpose16x16_u8(__m128i r[16]) {
        __m128i a[16], b[16];
        for (int i = 0; i < 8; ++i) {
            a[2 * i] = _mm_unpacklo_epi8(r[2 * i], r[2 * i + 1]);
            a[2 * i + 1] = _mm_unpackhi_epi8(r[2 * i], r[2 * i + 1]);
        }
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 2; ++j) {
                b[4 * i + 2 * j] = _mm_unpacklo_epi16(a[4 * i + j], a[4 * i + 2 + j]);
                b[4 * i + 2 * j + 1] = _mm_unpackhi_epi16(a[4 * i + j], a[4 * i + 2 + j]);
            }
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 4; ++j) {
                a[8 * i + 2 * j] = _mm_unpacklo_epi32(b[8 * i + j], b[8 * i + 4 + j]);
                a[8 * i + 2 * j + 1] = _mm_unpackhi_epi32(b[8 * i + j], b[8 * i + 4 + j]);
            }
        for (int j = 0; j < 8; ++j) {
            r[2 * j] = _mm_unpacklo_epi64(a[j], a[8 + j]);
            r[2 * j + 1] = _mm_unpackhi_epi64(a[j], a[8 + j]);
        }
    }
    // min(value - base - bias, 255) as bytes for 16 lanes (value >= base + bias
    // or saturated); SSE2 only.
    static __m128i saturated_code(const std::uint16_t* value, const std::uint16_t* base, unsigned bias) {
        const __m128i b = _mm_set1_epi16(static_cast<short>(bias)), cap = _mm_set1_epi16(255);
        __m128i lo = _mm_subs_epu16(_mm_subs_epu16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(value)),
                                                   _mm_loadu_si128(reinterpret_cast<const __m128i*>(base))), b);
        __m128i hi = _mm_subs_epu16(_mm_subs_epu16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(value + 8)),
                                                   _mm_loadu_si128(reinterpret_cast<const __m128i*>(base + 8))), b);
        lo = _mm_sub_epi16(lo, _mm_subs_epu16(lo, cap));
        hi = _mm_sub_epi16(hi, _mm_subs_epu16(hi, cap));
        return _mm_packus_epi16(lo, hi);
    }
    // acc = min(acc, src + w) for 16-bit distances; 0xffff (unreached) saturates.
    static void accumulate_shifted(std::uint16_t* acc, const std::uint16_t* src, unsigned w, int count) {
        const __m128i weight = _mm_set1_epi16(static_cast<short>(w));
        int x = 0;
        for (; x + 8 <= count; x += 8) {
            const __m128i cand = _mm_adds_epu16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src + x)), weight);
            const __m128i old = _mm_loadu_si128(reinterpret_cast<const __m128i*>(acc + x));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(acc + x), _mm_sub_epi16(old, _mm_subs_epu16(old, cand)));
        }
        for (; x < count; ++x) acc[x] = static_cast<std::uint16_t>(std::min(unsigned(acc[x]), std::min(0xffffU, unsigned(src[x]) + w)));
    }
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    static void accumulate_shifted_avx2(std::uint16_t* acc, const std::uint16_t* src, unsigned w, int count) {
        const __m256i weight = _mm256_set1_epi16(static_cast<short>(w));
        int x = 0;
        for (; x + 16 <= count; x += 16) {
            const __m256i cand = _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + x)), weight);
            const __m256i old = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(acc + x));
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(acc + x), _mm256_min_epu16(old, cand));
        }
        for (; x < count; ++x) acc[x] = static_cast<std::uint16_t>(std::min(unsigned(acc[x]), std::min(0xffffU, unsigned(src[x]) + w)));
    }
    // Start-up packing minimum: AVX2 when available (identical values).
    void accumulate(std::uint16_t* acc, const std::uint16_t* src, unsigned w, int count) const {
        if (row_avx2_) accumulate_shifted_avx2(acc, src, w, count);
        else accumulate_shifted(acc, src, w, count);
    }
    static std::size_t edge_index(unsigned sc, unsigned sign, unsigned phase, unsigned x) {
        return ((std::size_t(sc) * 2 + sign) * 12 + phase) * kCols + x;
    }
    // Target-level core values of the 24 band-edge rows used by far queries:
    // one byte (value - row minimum - 48, 255 = use the hub row) per
    // (source class, sign, phase, dx, target class), stored in the merged far
    // block of (sc, sign, phase, tc) at edge_off_[dx].  The row minimum is kept
    // separately (u16).  Values are the exact band values.
    template <class RowFn>
    void pack_edges(unsigned sc, RowFn&& row) {
        alignas(16) std::uint16_t base[kColsPad];
        alignas(16) std::uint16_t best[kColsPad];
        std::vector<std::uint8_t>& codes = edge_codes_;      // [tc][kColsPad]
        codes.resize(std::size_t(288) * kColsPad);
        for (unsigned sign = 0; sign < 2; ++sign)
            for (unsigned phase = 0; phase < 12; ++phase) {
                const int dy = (sign ? -1 : 1) * int(kBandY - 11 + int(phase));
                std::fill(base, base + kColsPad, std::uint16_t(0xffffU));
                for (unsigned h = 0; h < kHubs; ++h) accumulate(base, row(h, dy), 0, kColsPad);
                const std::size_t e0 = edge_index(sc, sign, phase, 0);
                for (int x = 0; x < kCols; ++x) edge_base_[e0 + unsigned(x)] = base[x];
                // code = min(best - base - 48, 255); best >= base + 48 (every Arc >= 48)
                for (unsigned tc = 0; tc < 288; ++tc) {
                    const InList& list = in_[tc];
                    std::fill(best, best + kColsPad, std::uint16_t(0xffffU));
                    for (unsigned i = 0; i < list.count; ++i) {
                        if (list.delay[i] == 0xffffU) continue;          // padding
                        accumulate(best, row(list.hub[i], dy), list.delay[i], kColsPad);
                    }
                    for (int x0 = 0; x0 < kColsPad; x0 += 16)
                        _mm_storeu_si128(reinterpret_cast<__m128i*>(codes.data() + std::size_t(tc) * kColsPad + x0),
                                         saturated_code(best + x0, base + x0, 48));
                }
                for (unsigned tc = 0; tc < 288; ++tc) {
                    std::uint8_t* dst = farblk_.data() + far_block_index(sc, sign, phase, tc) * far_block_bytes_;
                    const std::uint8_t* src = codes.data() + std::size_t(tc) * kColsPad;
                    for (int x = 0; x < kCols; ++x) dst[edge_off_[unsigned(x)]] = src[x];
                }
            }
    }
    void build_band() {
        const auto started = std::chrono::steady_clock::now();
        const std::size_t band_bytes =
#if C100_SHARED_TC_SUPPORTED
            shared_tc_active_ ? c100sharedtc::kMainBytes :
#endif
            std::size_t(208) * kRows * kCols * kRowBytes;
        const std::size_t inner_bytes =
#if C100_SHARED_TC_SUPPORTED
            shared_tc_active_ ? c100sharedtc::kInnerBytes :
#endif
            std::size_t(208) * kInnerSide * kInnerSide * kInnerRowBytes;
        if (band_bytes + inner_bytes + 64 >= 0xffffffffULL) throw std::runtime_error("C100 arena range");
        inner_begin_ = band_bytes;
        // Every byte that is ever read is written by the packers below; only
        // the 64-byte tails are cleared (they are hashed by C100_ARENA_SHA).
#if C100_MAIN_PACKED10
        if(band_bytes+inner_bytes+64U!=c100mainpacked10::kArenaBytes || arena_.capacity())
            throw std::runtime_error("main_packed10 fixed arena shape/legacy owner");
#if C100_UNIFIED_COST_OWNER
        if(main_packed10_arena_.size()!=c100unified::kOwnerWords)throw std::runtime_error("unified owner not bound before band");
#else
        main_packed10_arena_.resize(c100mainpacked10::kArenaWords);
#endif
        main_packed10_anchors_.resize(c100mainpacked10::kAnchorBytes);
        c100_hint_huge_pages(main_packed10_anchors_.data(),main_packed10_anchors_.size());
        std::fill(main_packed10_anchors_.end()-64U,main_packed10_anchors_.end(),std::uint8_t(0));
        main_packed10_anchor_peak_=main_packed10_anchors_.capacity();
#else
        arena_.resize(band_bytes + inner_bytes + 64);
#endif
        c100_hint_huge_pages(kernel_arena_data(), kernel_arena_size());
        std::memset(kernel_arena_data() + band_bytes + inner_bytes, 0, 64);
#if C100_UNIFIED_COST_OWNER
        edge_base_.bind(kernel_arena_data()+c100unified::kBaseOrigin,c100unified::kBaseBytes/2U);
        edge_base_.fill(0xffffU);
#else
        edge_base_.assign(edge_index(208, 0, 0, 0) + 8, 0xffffU);
#endif
        c100::BandSolver solver(graph_, kBandX, kBandY, C100_MARGIN_X, C100_MARGIN_Y);
        band_path_ = solver.path_name();
        // Logic source classes are generated by the same exact search (default).
        // Alternative (C100_LOGIC_BY_ACC=1): they have no incoming Arc, so their
        // tables are one Bellman step over the I-port tables (min over first
        // hops of Arc delay + table shifted by the Net displacement; the window
        // margin 16 covers every |Net| <= 12).  Both give a byte-identical
        // arena (C100_ARENA_SHA=1); the search is ~0.2 s slower but avoids the
        // 371 MB accumulators, which set the start-up memory peak.
        const bool logic_by_search = std::getenv("C100_LOGIC_BY_ACC") == nullptr;
        std::vector<unsigned> logic;
        std::vector<int> logic_slot(208, -1);
        for (unsigned sc = 0; sc < 208; ++sc)
            if (graph_.hub_of_src[sc] == 0xffffU) { logic_slot[sc] = int(logic.size()); logic.push_back(sc); }
        struct Pred { unsigned slot; int dx, dy; unsigned w; };
        std::vector<std::vector<Pred>> preds(kHubs);
        for (unsigned sc : logic)
            for (auto k = graph_.edge_begin[sc]; k < graph_.edge_begin[sc + 1]; ++k) {
                const auto& e = graph_.edges[k];
                if (std::abs(e.dx) > C100_MARGIN_X || std::abs(e.dy) > C100_MARGIN_Y)
                    throw std::runtime_error("C100 logic shift exceeds the search margin");
                preds[e.hub].push_back({unsigned(logic_slot[sc]), e.dx, e.dy, e.w});
            }
        const std::size_t plane = std::size_t(kRows) * kCols;
        std::vector<std::uint16_t> acc;
        if (!logic_by_search) acc.assign(logic.size() * kHubs * plane + kColsPad, 0xffffU);   // padded row reads
        for (unsigned sc = 0; sc < 208; ++sc) {
            const bool is_hub = graph_.hub_of_src[sc] != 0xffffU;
            if (!is_hub && !logic_by_search) continue;
            auto t0 = std::chrono::steady_clock::now();
            const auto lap = [&](int k) {
                const auto t1 = std::chrono::steady_clock::now();
                phase_[k] += std::chrono::duration<double>(t1 - t0).count();
                t0 = t1;
            };
            solver.solve(sc);
            lap(0);
            pack_source(sc, [&](unsigned h, int dy) { return solver.row(h, dy); });
            if (verify_pack_) verify_packed_rows(sc, [&](unsigned h, int dy) { return solver.row(h, dy); });
            lap(1);
#if C100_SHARED_TC_SUPPORTED
            if(!shared_tc_active_)
#endif
                pack_edges(sc, [&](unsigned h, int dy) { return solver.row(h, dy); });
            lap(2);
            if (!is_hub || logic_by_search) continue;
            for (const auto& p : preds[graph_.hub_of_src[sc]]) {
                std::uint16_t* base = acc.data() + std::size_t(p.slot) * kHubs * plane;
                for (unsigned h = 0; h < kHubs; ++h)
                    for (int dy = -kBandY; dy <= kBandY; ++dy)
                        accumulate_shifted(base + (std::size_t(h) * kRows + unsigned(dy + kBandY)) * kCols,
                                           solver.row(h, dy - p.dy) - p.dx, p.w, kCols);
            }
            lap(3);
        }
        if (!logic_by_search) {
            const auto logic_started = std::chrono::steady_clock::now();
            for (unsigned i = 0; i < logic.size(); ++i) {
                const std::uint16_t* base = acc.data() + std::size_t(i) * kHubs * plane;
                const auto rowfn = [&](unsigned h, int dy) {
                    return base + (std::size_t(h) * kRows + unsigned(dy + kBandY)) * kCols;
                };
                pack_source(logic[i], rowfn);
                pack_edges(logic[i], rowfn);
            }
            std::vector<std::uint16_t>().swap(acc);
            phase_[4] = std::chrono::duration<double>(std::chrono::steady_clock::now() - logic_started).count();
        }
        band_seconds_ = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        if (std::getenv("C100_ARENA_SHA") != nullptr)
            std::cerr << "[c100] arena_sha256=" << sha256_hex(sha256_bytes(kernel_arena_data(), kernel_arena_size())) << std::endl;
        if (std::getenv("C100_EDGE_SHA") != nullptr) {
            // edge bytes in [sc][sign][phase][dx][tc] order (the former edge table layout)
            std::uint64_t h = 1469598103934665603ULL;
            for (std::size_t g = 0; g < std::size_t(208) * 2 * 12; ++g)
                for (int x = 0; x < kCols; ++x)
                    for (unsigned tc = 0; tc < 288; ++tc)
                        h = (h ^
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                            (far_edge_coeff_record_staging_?far_edge_q_[c100farec556::q_index(g,tc,unsigned(x))]:
#endif
                            farblk_[(g * 288 + tc) * far_block_bytes_ + edge_off_[unsigned(x)]]
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                            )
#endif
                            ) * 1099511628211ULL;
            std::cerr << "[c100] edge_fnv64=" << h << " edge_base_sha256="
                      << sha256_hex(sha256_bytes(reinterpret_cast<const std::uint8_t*>(edge_base_.data()), 2 * edge_base_.size()))
                      << std::endl;
        }
        std::vector<std::uint8_t>().swap(edge_codes_);
#if C100_SHARED_TC_SUPPORTED
        if(shared_tc_active_)finish_shared_tc_build();
#if C100_MAIN_PACKED10
        report_main_packed10("producer_complete");
#endif
#endif
        if (verify_pack_)
            std::cerr << "[c100] verify_pack checked=" << verify_checked_ << " mismatches=" << verify_mismatch_
                      << " under=" << verify_under_ << " max_abs_error=" << verify_max_error_ << std::endl;
    }
    // Diagnostic (C100_VERIFY_PACK=1): compare the packed-row target value
    // with the exact target value from the solver rows for every band cell
    // and target class; counts are printed at the end of start-up.
    template <class RowFn>
    void verify_packed_rows(unsigned sc, RowFn&& row) {
        for (int dy = -kBandY; dy <= kBandY; ++dy)
            for (int dx = -kBandX; dx <= kBandX; ++dx) {
                const std::uint32_t offset = row_offset(sc, dx, dy);
                for (unsigned tc = 0; tc < 288; ++tc) {
                    const InList& list = in_[tc];
                    std::uint32_t exact = 0xffffffffU;
                    for (unsigned i = 0; i < list.count; ++i)
                        if (list.delay[i] != 0xffffU)
                            exact = std::min<std::uint32_t>(exact, std::uint32_t(row(list.hub[i], dy)[dx + kBandX]) + list.delay[i]);
                    const std::uint32_t packed = row_value(offset, tc);
                    ++verify_checked_;
                    if (packed != exact) {
                        ++verify_mismatch_;
                        verify_max_error_ = std::max<std::uint64_t>(verify_max_error_, packed > exact ? packed - exact : exact - packed);
                        if (packed < exact) ++verify_under_;
                    }
                }
            }
    }
    // Minimum over the target's incoming hub Arcs.  Lists are padded to a
    // multiple of four with neutral entries (delay 0xffff), so the loop keeps
    // four independent minima.
    std::uint32_t row_value(std::uint32_t offset, unsigned tc) const {
#if C100_SHARED_TC_SUPPORTED
        // Preserve the nonresolved-row API precondition; in particular never
        // mask kResolved into an apparent shared edge index.
        if(shared_tc_active_ && offset!=kResolved)return shared_tc_row_value(offset,tc);
#endif
        if (row_avx2_) return row_value_avx2(offset, tc);
        return row_value_scalar(offset, tc);
    }
    // Dense form: all 160 hubs, delay 0x7f00 for hubs without an Arc into tc
    // (can never win: real row values + delays stay far below it).
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    std::uint32_t row_value_avx2(std::uint32_t offset, unsigned tc) const {
        const std::uint8_t* row = kernel_arena_data() + offset;
        if (offset < inner_begin_) {
            // Byte lanes: offsets (<= 255) + delays (< 255, 255 = no Arc), saturating.
            // A minimum below 255 cannot involve saturation, so it equals the
            // 16-bit result; otherwise fall through to the 16-bit path.
            const std::uint8_t* d8 = dense_delay8_.data() + std::size_t(tc) * kHubs;
            __m256i b8 = _mm256_set1_epi8(-1);
            for (unsigned k = 0; k < kHubs; k += 32) {
                const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(row + 2 + k));
                const __m256i d = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(d8 + k));
                b8 = _mm256_min_epu8(b8, _mm256_adds_epu8(v, d));
            }
            __m128i m8 = _mm_min_epu8(_mm256_castsi256_si128(b8), _mm256_extracti128_si256(b8, 1));
            m8 = _mm_min_epu8(m8, _mm_srli_si128(m8, 8));
            const __m128i m16 = _mm_cvtepu8_epi16(m8);
            const std::uint32_t small = std::uint32_t(_mm_extract_epi16(_mm_minpos_epu16(m16), 0));
            if (small < 255U) return small + (std::uint32_t(row[0]) | (std::uint32_t(row[1]) << 8U));
        }
        const std::uint16_t* delay = dense_delay_.data() + std::size_t(tc) * kHubs;
        __m256i best = _mm256_set1_epi16(-1);
        if (offset < inner_begin_) {
            for (unsigned k = 0; k < kHubs; k += 16) {
                const __m256i v = _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(row + 2 + k)));
                const __m256i d = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(delay + k));
                best = _mm256_min_epu16(best, _mm256_add_epi16(v, d));
            }
        } else {
            for (unsigned k = 0; k < kHubs; k += 16) {
                const __m256i v = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(row + 2 * k));
                const __m256i d = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(delay + k));
                best = _mm256_min_epu16(best, _mm256_adds_epu16(v, d));
            }
        }
        const __m128i m = _mm_min_epu16(_mm256_castsi256_si128(best), _mm256_extracti128_si256(best, 1));
        const std::uint32_t value = std::uint32_t(_mm_extract_epi16(_mm_minpos_epu16(m), 0));
        if (offset < inner_begin_) return value + (std::uint32_t(row[0]) | (std::uint32_t(row[1]) << 8U));
        return value;
    }
    std::uint32_t row_value_scalar(std::uint32_t offset, unsigned tc) const {
        const InList& list = in_[tc];
        const std::uint8_t* row = kernel_arena_data() + offset;
        std::uint32_t m0 = 0xffffffffU, m1 = 0xffffffffU, m2 = 0xffffffffU, m3 = 0xffffffffU;
        if (offset < inner_begin_) {
            const std::uint8_t* hubs = row + 2;
            for (unsigned i = 0; i < list.count; i += 4) {
                m0 = std::min<std::uint32_t>(m0, std::uint32_t(hubs[list.hub[i]]) + list.delay[i]);
                m1 = std::min<std::uint32_t>(m1, std::uint32_t(hubs[list.hub[i + 1]]) + list.delay[i + 1]);
                m2 = std::min<std::uint32_t>(m2, std::uint32_t(hubs[list.hub[i + 2]]) + list.delay[i + 2]);
                m3 = std::min<std::uint32_t>(m3, std::uint32_t(hubs[list.hub[i + 3]]) + list.delay[i + 3]);
            }
            return std::min(std::min(m0, m1), std::min(m2, m3)) + (std::uint32_t(row[0]) | (std::uint32_t(row[1]) << 8U));
        }
        const auto value16 = [row](unsigned hub) {
            return std::uint32_t(row[2U * hub]) | (std::uint32_t(row[2U * hub + 1U]) << 8U);
        };
        for (unsigned i = 0; i < list.count; i += 4) {
            m0 = std::min<std::uint32_t>(m0, value16(list.hub[i]) + list.delay[i]);
            m1 = std::min<std::uint32_t>(m1, value16(list.hub[i + 1]) + list.delay[i + 1]);
            m2 = std::min<std::uint32_t>(m2, value16(list.hub[i + 2]) + list.delay[i + 2]);
            m3 = std::min<std::uint32_t>(m3, value16(list.hub[i + 3]) + list.delay[i + 3]);
        }
        return std::min(std::min(m0, m1), std::min(m2, m3));
    }

#if C100_LASTNET_PROFILE
    static constexpr std::uint32_t kLastNetZeroEffectFlag=0x80000000U;
#if C100_LASTNET_COUNTERS || C100_LASTNET_ZERO_EFFECT
    bool lastnet_zero_effect(unsigned profile,unsigned tc)const {
        return !(lastnet_nonzero_masks_[profile]&lastnet_target_masks_[tc]);
    }
#endif
#if C100_LASTNET_COUNTERS
    enum {LN_PREPARE,LN_PREPARE_RESOLVED,LN_DESCRIBE_BAND,LN_DESCRIBE_FAR,
        LN_EVALUATE,LN_EVAL_RESOLVED,LN_EVAL_BAND,LN_EVAL_FAR,LN_PROFILE_MISSING,
        LN_INNER_SINGLE,LN_INNER_BOTH,LN_OUTER_SINGLE,LN_OUTER_BOTH,LN_C_NEG,LN_C_ZERO,LN_C_POS,
        LN_G,LN_DIRECT,LN_SCALAR,LN_U8_SINGLE_OK,LN_U8_BOTH_OK,LN_U8_SINGLE_FALLBACK,LN_U8_BOTH_FALLBACK,
        LN_U8_SINGLE_PEN_ONLY,LN_U8_BOTH_PEN_ONLY,LN_ALL_ABSENT,
        LN_ZERO_INNER_SINGLE,LN_ZERO_INNER_BOTH,LN_ZERO_OUTER_SINGLE,LN_ZERO_OUTER_BOTH,LN_COUNT};
    mutable std::array<std::uint64_t,LN_COUNT> lastnet_counts_{};
    mutable std::vector<std::uint64_t> lastnet_pair_counts_;
    void count_lastnet_descriptor(const PreparedAccess& access)const {
        const int correction=int(block_[access.block]);
        ++lastnet_counts_[correction<0?LN_C_NEG:correction>0?LN_C_POS:LN_C_ZERO];
        if(access.defect_detour!=kInfiniteDelay)++lastnet_counts_[LN_G];
        if(access.edge!=65535U)++lastnet_counts_[LN_DIRECT];
        const unsigned profile=access.ray&~kLastNetZeroEffectFlag;
        if(profile==C100LastNetProfile::none){++lastnet_counts_[LN_PROFILE_MISSING];return;}
        const bool both=correction>0||access.defect_detour!=kInfiniteDelay;
        ++lastnet_counts_[access.row>=inner_begin_?(both?LN_INNER_BOTH:LN_INNER_SINGLE):(both?LN_OUTER_BOTH:LN_OUTER_SINGLE)];
        ++lastnet_pair_counts_[profile*288U+access.tc];
        if(lastnet_zero_effect(profile,access.tc))
            ++lastnet_counts_[access.row>=inner_begin_?(both?LN_ZERO_INNER_BOTH:LN_ZERO_INNER_SINGLE):(both?LN_ZERO_OUTER_BOTH:LN_ZERO_OUTER_SINGLE)];
    }
#endif
    struct LastNetMin {std::uint32_t plain,penalty;};
    LastNetMin lastnet_scalar(std::uint32_t offset,unsigned tc,unsigned profile,bool both)const {
#if C100_LASTNET_COUNTERS
        ++lastnet_counts_[LN_SCALAR];
#endif
        const auto* row=kernel_arena_data()+offset;const auto* penalty=lastnet_.row16(profile);const auto& list=in_[tc];
        std::uint32_t plain=kInfiniteDelay,best=kInfiniteDelay;
        const bool inner=offset>=inner_begin_;const std::uint32_t base=inner?0U:std::uint32_t(row[0])|(std::uint32_t(row[1])<<8U);
        for(unsigned i=0;i<list.count;++i) {
            if(list.delay[i]==65535U)continue;unsigned h=list.hub[i];
            std::uint32_t v=inner?(std::uint32_t(row[2*h])|(std::uint32_t(row[2*h+1])<<8U)):std::uint32_t(row[2+h]);
            v+=base+list.delay[i];if(both)plain=std::min(plain,v);
            if(penalty[h]!=65535U)best=std::min(best,v+penalty[h]);
        }
        return {plain,best};
    }
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    LastNetMin lastnet_avx2(std::uint32_t offset,unsigned tc,unsigned profile,bool both)const {
        const auto* row=kernel_arena_data()+offset;const bool inner=offset>=inner_begin_;
        const std::uint32_t base=inner?0U:std::uint32_t(row[0])|(std::uint32_t(row[1])<<8U);
        if(!inner) {
            const auto* delay=dense_delay8_.data()+std::size_t(tc)*kHubs;const auto* penalty=lastnet_.row8(profile);
            __m256i plain=_mm256_set1_epi8(-1),best=plain;
            for(unsigned h=0;h<160;h+=32) {
                auto v=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(row+2+h));
                auto d=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(delay+h));
                auto p=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(penalty+h));
                auto sum=_mm256_adds_epu8(v,d);if(both||C100_LASTNET_COUNTERS)plain=_mm256_min_epu8(plain,sum);
                best=_mm256_min_epu8(best,_mm256_adds_epu8(sum,p));
            }
            const auto reduce=[](__m256i x)->std::uint32_t {
                auto m=_mm_min_epu8(_mm256_castsi256_si128(x),_mm256_extracti128_si256(x,1));m=_mm_min_epu8(m,_mm_srli_si128(m,8));
                return std::uint32_t(_mm_extract_epi16(_mm_minpos_epu16(_mm_cvtepu8_epi16(m)),0));
            };
            auto b=reduce(best),a=both?reduce(plain):0U;
#if C100_LASTNET_COUNTERS
            const auto plain_for_diagnostic=reduce(plain);
            if(b>=255U&&plain_for_diagnostic<255U)++lastnet_counts_[both?LN_U8_BOTH_PEN_ONLY:LN_U8_SINGLE_PEN_ONLY];
            ++lastnet_counts_[b<255U&&(!both||a<255U)?(both?LN_U8_BOTH_OK:LN_U8_SINGLE_OK):(both?LN_U8_BOTH_FALLBACK:LN_U8_SINGLE_FALLBACK)];
#endif
            if(b<255U&&(!both||a<255U))return {a+base,b+base};
        }
        const auto* delay=dense_delay_.data()+std::size_t(tc)*kHubs;const auto* penalty=lastnet_.row16(profile);
        __m256i plain=_mm256_set1_epi16(-1),best=plain;
        for(unsigned h=0;h<160;h+=16) {
            auto v=inner?_mm256_loadu_si256(reinterpret_cast<const __m256i*>(row+2*h)):
                         _mm256_cvtepu8_epi16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(row+2+h)));
            auto d=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(delay+h));
            auto p=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(penalty+h));
            // Both absent-Arc and impossible-last-Net lanes must be INF.
            // Saturating addition alone is insufficient for absent Arcs.
            auto absent=_mm256_cmpeq_epi16(d,_mm256_set1_epi16(0x7f00));
            auto sum=_mm256_or_si256(_mm256_adds_epu16(v,d),absent);
            if(both)plain=_mm256_min_epu16(plain,sum);
            best=_mm256_min_epu16(best,_mm256_adds_epu16(sum,p));
        }
        const auto reduce=[](__m256i x)->std::uint32_t {
            auto m=_mm_min_epu16(_mm256_castsi256_si128(x),_mm256_extracti128_si256(x,1));
            return std::uint32_t(_mm_extract_epi16(_mm_minpos_epu16(m),0));
        };
        auto p=reduce(best),a=both?reduce(plain):0U;
        return {a==65535U?kInfiniteDelay:a+base,p==65535U?kInfiniteDelay:p+base};
    }
#if C100_LASTNET_ZERO_EFFECT
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((always_inline))
#endif
    std::uint32_t evaluate_lastnet_zero_effect(const PreparedAccess& access)const {
        // Empty mask intersection certifies zero penalty on every real Arc
        // lane, including absence of impossible-last-Net lanes. Keep the same
        // frozen row-value contract as the baseline; do not return old early.
        const auto plain=row_value(access.row,access.tc);
        auto penalty=plain;
        if(access.edge!=65535U)penalty=std::min(penalty,access.edge);
        auto old_core=plain;
        if(access.defect_detour!=kInfiniteDelay)
            old_core=std::min(row_value(access.second_row,access.tc)+292U,old_core+access.defect_detour);
        old_core=std::max(old_core,std::uint32_t(access.lower));
        const auto old_value=old_core+access.additive_or_value+
            std::uint32_t(std::int32_t(block_[access.block]));
        if(penalty==kInfiniteDelay)return old_value;
        return std::max(old_value,penalty+access.additive_or_value);
    }
#endif
#if C100_LASTNET_ISOLATE && (defined(__GNUC__) || defined(__clang__))
    __attribute__((noinline))
#endif
    std::uint32_t evaluate_lastnet(const PreparedAccess& access)const {
        const int correction=int(block_[access.block]);
        const auto original=[&](){return evaluate_core(access)+access.additive_or_value+std::uint32_t(std::int32_t(correction));};
        if(access.ray==C100LastNetProfile::none)return original();
        const bool both=correction>0||access.defect_detour!=kInfiniteDelay;
        auto minima=row_avx2_?lastnet_avx2(access.row,access.tc,access.ray,both):lastnet_scalar(access.row,access.tc,access.ray,both);
        if(access.edge!=65535U)minima.penalty=std::min(minima.penalty,access.edge);
        // No legal incoming hub: preserve inherited exceptional behavior.
        // Do not add mandatory/Line fees to an INF sentinel.
        if(minima.penalty==kInfiniteDelay) {
#if C100_LASTNET_COUNTERS
            ++lastnet_counts_[LN_ALL_ABSENT];
#endif
            return original();
        }
        if(!both) {
            const int corrected_lower=int(access.lower)+correction;
            auto result=minima.penalty;if(corrected_lower>0)result=std::max(result,std::uint32_t(corrected_lower));
            return result+access.additive_or_value;
        }
        auto old_core=minima.plain;
        if(access.defect_detour!=kInfiniteDelay)old_core=std::min(row_value(access.second_row,access.tc)+292U,old_core+access.defect_detour);
        old_core=std::max(old_core,std::uint32_t(access.lower));
        const auto old_value=old_core+access.additive_or_value+std::uint32_t(std::int32_t(correction));
        return std::max(old_value,minima.penalty+access.additive_or_value);
    }
#endif

    // ---- Block-geometry residual correction (tools/blockfit.py, C100BLK3) ----
    static int block_ymb(int y) { return (y % 100) / 25; }
    static int block_db(int x) {
        const int d = std::max(0, x <= 75 ? 75 - x : x - 90);
        static constexpr int edges[5] = {0, 2, 5, 12, 30};
        int b = 0;
        while (b + 1 < 5 && edges[b + 1] <= d) ++b;
        return b;
    }
    static int block_dyb(int dy) {
        const int a = dy < 0 ? -dy : dy;
        static constexpr int edges[5] = {0, 13, 51, 151, 401};
        int b = 0;
        while (b + 1 < 5 && edges[b + 1] <= a) ++b;
        return b * 2 + (dy > 0 ? 1 : 0);
    }
    // Entry of block_ (cross table, strip table, or the 0 sentinel).  Both
    // candidate indices are computed and selected without branches; the
    // bucket components come from lookup tables built by load_block().
    std::uint32_t block_index(int sx, int sy, int tx, int ty) const {
        const unsigned c = block_side_[unsigned(sx)] * 3U + block_side_[unsigned(tx)];   // class of the query
        return unsigned(block_sx_[c][unsigned(sx)]) + block_sy_[c][block_ycode_[unsigned(sy)]] +
               unsigned(block_tx_[c][unsigned(tx)]) + block_ty_[c][block_ycode_[unsigned(ty)]] +
               block_dy_lut_[unsigned(ty - sy + 549)];
    }
    void load_block(const std::string& path) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) throw std::runtime_error("C100 block asset open: " + path);
        const auto size = static_cast<std::uint64_t>(f.tellg());
        f.seekg(0);
        char magic[8];
        std::uint32_t fields[4];
        f.read(magic, 8);
        f.read(reinterpret_cast<char*>(fields), sizeof(fields));
        if (!f || std::memcmp(magic, "C100BLK3", 8) != 0 || fields[0] != 3 || fields[1] != kBlockCross || fields[2] != kBlockStrip ||
            size != 24 + std::uint64_t(fields[1]) + fields[2])
            throw std::runtime_error("C100 block asset layout");
        block_.assign(std::size_t(fields[1]) + fields[2] + 64, 0);       // entry kNoBlock stays 0
        f.read(reinterpret_cast<char*>(block_.data()), static_cast<std::streamsize>(fields[1] + fields[2]));
        if (!f) throw std::runtime_error("C100 block asset read");
        std::uint64_t checksum = 1469598103934665603ULL;
        for (std::size_t i = 0; i < std::size_t(fields[1]) + fields[2]; ++i)
            checksum = (checksum ^ std::uint8_t(block_[i])) * 1099511628211ULL;
        // Class-indexed addends of the table index (strides of tools/blockfit.py):
        // cross dims (side 2, ym_s 4, db_s 5, ym_t 4, db_t 5, dyb 10),
        // strip dims (role 2, xin 2, yin 2, oside 3, odb 5, ym_o 4, dyb 10).
        for (int x = 0; x < 120; ++x) block_side_[unsigned(x)] = static_cast<std::uint8_t>(x < 76 ? 0 : x > 89 ? 2 : 1);
        for (int y = 0; y < 550; ++y)
            block_ycode_[unsigned(y)] = static_cast<std::uint8_t>(block_ymb(y) * 2 + std::min(49, std::max(0, y % 100 - 50)) / 25);
        for (unsigned ss = 0; ss < 3; ++ss)
            for (unsigned ts = 0; ts < 3; ++ts) {
                const unsigned c = ss * 3 + ts;
                const bool cross = (ss ^ ts) == 2, strip_s = ss == 1, strip_t = !strip_s && ts == 1;
                for (int x = 0; x < 120; ++x) {
                    const unsigned side = block_side_[unsigned(x)], db = side == 1 ? 0U : unsigned(block_db(x));
                    const unsigned xin = side == 1 ? unsigned(x - 76) / 7U : 0U, other = side * 200U + db * 40U;
                    unsigned sxv = 0, txv = 0;
                    if (cross) { sxv = (ss == 0 ? 4000U : 0U) + db * 200U; txv = db * 10U; }
                    else if (strip_s) { sxv = kBlockCross + 2400U + xin * 1200U; txv = other; }
                    else if (strip_t) { sxv = kBlockCross + other; txv = xin * 1200U; }
                    else { sxv = kNoBlock; txv = 0; }
                    block_sx_[c][unsigned(x)] = static_cast<std::uint16_t>(sxv);
                    block_tx_[c][unsigned(x)] = static_cast<std::uint16_t>(txv);
                }
                for (unsigned code = 0; code < 8; ++code) {
                    const unsigned ym = code / 2, yin = code % 2;
                    unsigned syv = 0, tyv = 0;
                    if (cross) { syv = ym * 1000U; tyv = ym * 50U; }
                    else if (strip_s) { syv = yin * 600U; tyv = ym * 10U; }
                    else if (strip_t) { syv = ym * 10U; tyv = yin * 600U; }
                    block_sy_[c][code] = static_cast<std::uint16_t>(syv);
                    block_ty_[c][code] = static_cast<std::uint16_t>(tyv);
                }
            }
        if (kNoBlock + 10 > block_.size()) throw std::runtime_error("C100 block sentinel");
        for (int dy = -549; dy <= 549; ++dy) block_dy_lut_[dy + 549] = static_cast<std::uint8_t>(block_dyb(dy));
        std::cerr << "[c100-block] cross=" << fields[1] << " strip=" << fields[2] << " fnv64=" << checksum << '\n';
    }

    // ---- merged far blocks ----
    // One block per (sc, sign, phase, tc): for each far x class in turn its
    // 2-byte growth record, then the edge bytes of its member dx.
    static std::size_t far_block_index(unsigned sc, unsigned sign, unsigned phase, unsigned tc) {
        return ((std::size_t(sc) * 2 + sign) * 12 + phase) * 288 + tc;
    }
    void prepare_far_layout(const char* path) {
        if (!path) throw std::runtime_error("C100 far asset path missing");
        std::ifstream f(path, std::ios::binary);
        std::uint8_t header[64], class_block[256] = {0};
        f.read(reinterpret_cast<char*>(header), 64);
        if (!f) throw std::runtime_error("C100 far asset header");
        std::uint32_t fields[12];
        std::memcpy(fields, header + 8, sizeof(fields));
        const bool v3 = std::memcmp(header, "C100FAR3", 8) == 0, v2 = std::memcmp(header, "C100FAR2", 8) == 0;
        const bool v1 = std::memcmp(header, "C100FAR1", 8) == 0;
        if (!v1 && !v2 && !v3) throw std::runtime_error("C100 far asset header");
        const int xn = int(fields[2]), zones = int(fields[3]);
        const unsigned classes = v3 ? fields[5] : fields[9];
        if (xn < 0 || xn > 40 || zones < 1 || zones > 8 || classes != unsigned(2 * xn + 1 + 20 * zones))
            throw std::runtime_error("C100 far asset layout");
        if (v2 || v3) {
            f.read(reinterpret_cast<char*>(class_block), 256);
            if (!f) throw std::runtime_error("C100 far class block");
        }
        std::vector<std::vector<unsigned>> members(classes);
#if C100_HORIZONTAL_HALF_BAND
        std::vector<unsigned> full_members(classes,0);
#endif
        for (int i = 0; i < kQueryCols; ++i) {
            const int dx = i - kQueryX, ax = std::abs(dx);
            unsigned c;
            if (!v1) {
                c = class_block[i];
            } else if (ax <= xn) {
                c = unsigned(dx + xn);
            } else {
                const int zone = std::min(zones - 1, (ax - xn - 1) * zones / (119 - xn));
                c = unsigned(2 * xn + 1 + ((zone * 2 + (dx > 0 ? 1 : 0)) * 10 + ax % 10));
            }
            if (c >= classes) throw std::runtime_error("C100 far class map");
            far_class_[i] = static_cast<std::uint16_t>(c);
#if C100_HORIZONTAL_HALF_BAND
            ++full_members[c];
            if(ax<=kBandX)members[c].push_back(unsigned(dx+kBandX));
#else
            members[c].push_back(unsigned(i));
#endif
        }
        far_classes_ = classes;
        rec_off_.assign(classes, 0);
        unsigned off = 0;
        for (unsigned c = 0; c < classes; ++c) {
#if C100_HORIZONTAL_HALF_BAND
            // Outer classes may have no retained edge members, but their
            // growth records remain required by full-domain queries.
            if(!full_members[c])throw std::runtime_error("C100 far class map has an empty class");
#else
            if (members[c].empty()) throw std::runtime_error("C100 far class map has an empty class");
#endif
            rec_off_[c] = static_cast<std::uint16_t>(off);
            off += 2;
            for (const unsigned i : members[c]) edge_off_[i] = static_cast<std::uint16_t>(off++);
        }
        far_block_bytes_ = (off + 1U) & ~1U;
        const std::size_t blocks = far_block_index(208, 0, 0, 0);
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        // Eligibility is metadata-only here: no legacy474MB owner on the true path.
        initialize_shared_tc(v3);
        if(shared_tc_active_) {
            far_edge_coeff_record_classes_=c100farec556::make_layout(far_class_.data(),far_classes_);
#if C100_UNIFIED_COST_OWNER
            main_packed10_arena_.resize(c100unified::kOwnerWords);
            c100_hint_huge_pages(main_packed10_arena_.data(),c100unified::kOwnerBytes);
            far_edge_q_.bind(kernel_arena_data()+c100unified::kQOrigin,c100unified::kQBytes);
#else
            far_edge_q_.resize(c100farec556::kTemporaryBytes);
#endif
            std::fill(far_edge_q_.begin()+c100farec556::kValues,far_edge_q_.end(),std::uint8_t(0));
            far_edge_coeff_record_staging_=true;
            far_edge_coeff_record_q_capacity_peak_=far_edge_q_.capacity();
        } else
#endif
        {
#if C100_UNIFIED_COST_OWNER
            throw std::runtime_error("unified owner requires active shared TC before allocation");
#else
            farblk_.resize(blocks * far_block_bytes_ + 64);
#endif
            c100_hint_huge_pages(farblk_.data(), farblk_.size());
            std::memset(farblk_.data() + blocks * far_block_bytes_, 0, 64);
            if (far_block_bytes_ != off)                           // the pad byte of every legacy block
                for (std::size_t b = 0; b < blocks; ++b) farblk_[b * far_block_bytes_ + off] = 0;
        }
#if C100_SHARED_TC_SUPPORTED
        // Uses metadata already parsed by this original loader. No new model
        // read or full-size allocation is needed to choose the representation.
        initialize_shared_tc(v3);
#endif
    }
    // 8x8 transpose of 16-bit lanes (SSE2): r[i][j] -> r[j][i].
    static void transpose8x8_u16(__m128i r[8]) {
        const __m128i a0 = _mm_unpacklo_epi16(r[0], r[1]), a1 = _mm_unpackhi_epi16(r[0], r[1]);
        const __m128i a2 = _mm_unpacklo_epi16(r[2], r[3]), a3 = _mm_unpackhi_epi16(r[2], r[3]);
        const __m128i a4 = _mm_unpacklo_epi16(r[4], r[5]), a5 = _mm_unpackhi_epi16(r[4], r[5]);
        const __m128i a6 = _mm_unpacklo_epi16(r[6], r[7]), a7 = _mm_unpackhi_epi16(r[6], r[7]);
        const __m128i b0 = _mm_unpacklo_epi32(a0, a2), b1 = _mm_unpackhi_epi32(a0, a2);
        const __m128i b2 = _mm_unpacklo_epi32(a1, a3), b3 = _mm_unpackhi_epi32(a1, a3);
        const __m128i b4 = _mm_unpacklo_epi32(a4, a6), b5 = _mm_unpackhi_epi32(a4, a6);
        const __m128i b6 = _mm_unpacklo_epi32(a5, a7), b7 = _mm_unpackhi_epi32(a5, a7);
        r[0] = _mm_unpacklo_epi64(b0, b4); r[1] = _mm_unpackhi_epi64(b0, b4);
        r[2] = _mm_unpacklo_epi64(b1, b5); r[3] = _mm_unpackhi_epi64(b1, b5);
        r[4] = _mm_unpacklo_epi64(b2, b6); r[5] = _mm_unpackhi_epi64(b2, b6);
        r[6] = _mm_unpacklo_epi64(b3, b7); r[7] = _mm_unpackhi_epi64(b3, b7);
    }
    // Decoded records of one (sc, sign) slab, file order [class][tc][phase],
    // into their blocks: transposed to [tc][phase][class] in 8x8 tiles first
    // (scratch: per_class * classes values), then each block takes its
    // classes' records left to right.
    void scatter_far_slab(std::size_t slab, const std::uint16_t* rec, std::vector<std::uint16_t>& scratch) {
        const std::size_t per_class = std::size_t(288) * 12;           // t = tc * 12 + phase; multiple of 8
        const unsigned classes = far_classes_;
        scratch.resize(per_class * classes);
        std::uint16_t* tr = scratch.data();                             // [t][class]
        unsigned c0 = 0;
        for (; c0 + 8 <= classes; c0 += 8)
            for (std::size_t t0 = 0; t0 < per_class; t0 += 8) {
                __m128i r[8];
                for (unsigned i = 0; i < 8; ++i)
                    r[i] = _mm_loadu_si128(reinterpret_cast<const __m128i*>(rec + (c0 + i) * per_class + t0));
                transpose8x8_u16(r);
                for (unsigned j = 0; j < 8; ++j)
                    _mm_storeu_si128(reinterpret_cast<__m128i*>(tr + (t0 + j) * classes + c0), r[j]);
            }
        for (; c0 < classes; ++c0)
            for (std::size_t t = 0; t < per_class; ++t) tr[t * classes + c0] = rec[c0 * per_class + t];
        for (unsigned phase = 0; phase < 12; ++phase)
            for (unsigned tc = 0; tc < 288; ++tc) {
                const auto bi=(slab*12U+phase)*288U+tc;
                const std::uint16_t* src = tr + (std::size_t(tc) * 12 + phase) * classes;
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
                if(far_edge_coeff_record_mode_) {
                    // Every stored duplicate and every orphan is written and checked
                    // at this original natural decoder boundary. No growth mirror.
                    c100farec556::scatter_block(far_edge_coeff_record_.data()+bi*c100farec556::kWordsPerBlock,
                        src,far_edge_coeff_record_classes_);
                    ++far_edge_coeff_record_blocks_;
                    far_edge_coeff_record_stored_records_+=c100farec556::kColumns;
                    far_edge_coeff_record_extension_records_+=c100farec556::kExtensionKeys;
                } else
#endif
                {
                    std::uint8_t* block=farblk_.data()+bi*far_block_bytes_;
                    for(unsigned c=0;c<classes;++c)std::memcpy(block+rec_off_[c],src+c,2);
                }
            }
    }

    const std::uint8_t* far_record_data()const {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        if(far_edge_coeff_record_mode_)return reinterpret_cast<const std::uint8_t*>(far_edge_coeff_record_.data());
#endif
        return farblk_.data();
    }

    // ---- fitted far growth ----
    void load_far(const char* path) {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        if(far_edge_coeff_record_mode_) {
            if(!farblk_.empty() || farblk_.capacity() || edge_base_.capacity() || far_edge_q_.capacity())
                throw std::runtime_error("fusion504 retained split/legacy owner");
            if(far_block_bytes_!=c100farec556::kStride || far_classes_!=C100_FAR_CLASSES ||
               far_edge_coeff_record_.size()!=c100farec556::kStorageWords)
                throw std::runtime_error("fusion504 final storage");
            for(unsigned c=0;c<far_classes_;++c)
                if(rec_off_[c]!=far_edge_coeff_record_classes_.record_offsets[c])throw std::runtime_error("fusion504 record offset");
        } else if(shared_tc_active_ && (farblk_.size()!=c100sharedtc::kFarBytes ||
                  far_block_bytes_!=c100sharedtc::kFarBlockBytes || edge_base_.size()!=c100sharedtc::kSharedRows+8U)) {
            throw std::runtime_error("fusion504 fallback final legacy storage");
        }
#endif
        if (!path) throw std::runtime_error("C100 far asset path missing");
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f) throw std::runtime_error("C100 far asset open");
        const auto size = static_cast<std::uint64_t>(f.tellg());
        f.seekg(0);
        std::uint8_t header[64];
        f.read(reinterpret_cast<char*>(header), 64);
        std::uint32_t fields[12];
        std::memcpy(fields, header + 8, sizeof(fields));
        std::uint64_t rays = 0;
        std::memcpy(&rays, header + 56, 8);
        if (std::memcmp(header, "C100FAR3", 8) == 0) {
            load_far3(path, size, header);
            return;
        }
        // C100FAR1: uniform |dx| zones; C100FAR2: explicit class map (239 x u8)
        // and zone bounds in a 256-byte block after the header.
        const bool v2 = std::memcmp(header, "C100FAR2", 8) == 0;
        if (!f || (!v2 && std::memcmp(header, "C100FAR1", 8) != 0) || fields[0] != (v2 ? 2U : 1U) ||
            fields[1] != unsigned(kBandY) || fields[10] != 208 || fields[11] != 288)
            throw std::runtime_error("C100 far asset header");
        std::uint8_t class_block[256] = {0};
        if (v2) {
            f.read(reinterpret_cast<char*>(class_block), 256);
            if (!f) throw std::runtime_error("C100 far class block");
        }
        const std::uint64_t data_offset = v2 ? 64 + 256 : 64;
        far_xn_ = int(fields[2]); far_zones_ = int(fields[3]);
        far_k1_ = fields[4]; far_k2_ = fields[5];
        far_bias1_ = int(fields[6]); far_bias2_ = int(fields[7]); far_shift_ = fields[8];
        if (far_classes_ != fields[9]) throw std::runtime_error("C100 far class count differs from the prepared layout");
        far_classes_ = fields[9];
        if (far_xn_ < 0 || far_xn_ > 40 || far_zones_ < 1 || far_zones_ > 8 || far_k1_ < 1 || far_k2_ <= far_k1_ ||
            far_k2_ > 40 || far_shift_ > 3 || far_classes_ != unsigned(2 * far_xn_ + 1 + 20 * far_zones_) ||
            rays != std::uint64_t(208) * 2 * far_classes_ * 288 * 12 || size != data_offset + 3 * rays ||
            rays + 8 >= 0x7fffffffULL)
            throw std::runtime_error("C100 far asset layout");
        // Pack the three stored planes into one 16-bit record per ray
        // (g1 6 bits, g2 6 bits, slope 4 bits); every code is range-checked.
        // The stored bytes are hashed while streaming (identity is reported).
        // One (sc, sign) slab at a time, scattered into the far blocks.
        const std::size_t slab_rays = std::size_t(far_classes_) * 288 * 12;
        std::vector<std::uint16_t> slab_buf(slab_rays + 8, 0), slab_scratch;
        // One pass: the three planes are read side by side (one stream each)
        // and packed into g1 | g2 << 6 | slope << 12 with SSE2.
        std::ifstream planes[3];
        for (unsigned k = 0; k < 3; ++k) {
            planes[k].open(path, std::ios::binary);
            planes[k].seekg(static_cast<std::streamoff>(data_offset + k * rays));
            if (!planes[k]) throw std::runtime_error("C100 far asset plane");
        }
        const std::size_t kChunk = slab_rays;
        std::vector<std::uint8_t> chunk(3 * kChunk + 64);
        std::uint64_t h[3] = {1469598103934665603ULL, 1469598103934665603ULL, 1469598103934665603ULL};
        const __m128i zero = _mm_setzero_si128();
        for (std::uint64_t done = 0; done < rays;) {
            const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, rays - done));
            for (unsigned k = 0; k < 3; ++k) {
                planes[k].read(reinterpret_cast<char*>(chunk.data() + k * kChunk), static_cast<std::streamsize>(want));
                if (!planes[k]) throw std::runtime_error("C100 far asset read");
            }
            const std::uint8_t* a = chunk.data();
            const std::uint8_t* b = chunk.data() + kChunk;
            const std::uint8_t* c = chunk.data() + 2 * kChunk;
            std::uint16_t* out = slab_buf.data();
            __m128i bad = zero;
            std::size_t i = 0;
            for (; i + 16 <= want; i += 16) {
                const __m128i va = _mm_loadu_si128(reinterpret_cast<const __m128i*>(a + i));
                const __m128i vb = _mm_loadu_si128(reinterpret_cast<const __m128i*>(b + i));
                const __m128i vc = _mm_loadu_si128(reinterpret_cast<const __m128i*>(c + i));
                // range: g1, g2 < 64 (top two bits clear), slope < 16 (top four bits clear)
                bad = _mm_or_si128(bad, _mm_or_si128(_mm_and_si128(_mm_or_si128(va, vb), _mm_set1_epi8(char(0xC0))),
                                                     _mm_and_si128(vc, _mm_set1_epi8(char(0xF0)))));
                const __m128i lo = _mm_or_si128(_mm_or_si128(_mm_unpacklo_epi8(va, zero), _mm_slli_epi16(_mm_unpacklo_epi8(vb, zero), 6)),
                                                _mm_slli_epi16(_mm_unpacklo_epi8(vc, zero), 12));
                const __m128i hi = _mm_or_si128(_mm_or_si128(_mm_unpackhi_epi8(va, zero), _mm_slli_epi16(_mm_unpackhi_epi8(vb, zero), 6)),
                                                _mm_slli_epi16(_mm_unpackhi_epi8(vc, zero), 12));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), lo);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i + 8), hi);
            }
            if (_mm_movemask_epi8(_mm_cmpeq_epi8(bad, zero)) != 0xffff)
                throw std::runtime_error("C100 far code exceeds the packed record");
            for (; i < want; ++i) {
                if (a[i] >= 64U || b[i] >= 64U || c[i] >= 16U) throw std::runtime_error("C100 far code exceeds the packed record");
                out[i] = static_cast<std::uint16_t>(a[i] | (unsigned(b[i]) << 6U) | (unsigned(c[i]) << 12U));
            }
            for (std::size_t j = 0; j + 8 <= want; j += 8) {      // three independent FNV chains
                std::uint64_t wa, wb, wc;
                std::memcpy(&wa, a + j, 8); std::memcpy(&wb, b + j, 8); std::memcpy(&wc, c + j, 8);
                h[0] = (h[0] ^ wa) * 1099511628211ULL;
                h[1] = (h[1] ^ wb) * 1099511628211ULL;
                h[2] = (h[2] ^ wc) * 1099511628211ULL;
            }
            if (want != slab_rays) throw std::runtime_error("C100 far slab");
            scatter_far_slab(std::size_t(done / slab_rays), slab_buf.data(), slab_scratch);
            done += want;
        }
        const auto rotl = [](std::uint64_t v, unsigned r) { return (v << r) | (v >> (64U - r)); };
        far_checksum_ = h[0] ^ rotl(h[1], 21) ^ rotl(h[2], 42);
        std::vector<unsigned> used(far_classes_, 0);
        for (int i = 0; i < kQueryCols; ++i) {
            const int dx = i - kQueryX, ax = std::abs(dx);
            unsigned expect;
            if (v2) {
                expect = class_block[i];
            } else if (ax <= far_xn_) {
                expect = unsigned(dx + far_xn_);
            } else {
                const int zone = std::min(far_zones_ - 1, (ax - far_xn_ - 1) * far_zones_ / (119 - far_xn_));
                expect = unsigned(2 * far_xn_ + 1 + ((zone * 2 + (dx > 0 ? 1 : 0)) * 10 + ax % 10));
            }
            if (far_class_[i] != expect) throw std::runtime_error("C100 far class map differs from the prepared layout");
            if (far_class_[i] >= far_classes_) throw std::runtime_error("C100 far class map");
            ++used[far_class_[i]];
        }
        for (unsigned c = 0; c < far_classes_; ++c)
            if (!used[c]) throw std::runtime_error("C100 far class map has an empty class");
        // Exact floor division by the two knot spans through 40-bit reciprocals,
        // verified for the complete numerator range used by growth().
        const unsigned span1 = far_k1_, span2 = far_k2_ - far_k1_;
        far_inv1_ = ((std::uint64_t(1) << 40) + span1 - 1) / span1;
        far_inv2_ = ((std::uint64_t(1) << 40) + span2 - 1) / span2;
        for (std::uint64_t x = 0; x < (std::uint64_t(1) << 20); ++x)
            if (((x * far_inv1_) >> 40) != x / span1 || ((x * far_inv2_) >> 40) != x / span2)
                throw std::runtime_error("C100 far reciprocal");
        std::cerr << "[c100-far] classes=" << far_classes_ << " k1=" << far_k1_ << " k2=" << far_k2_
                  << " shift=" << far_shift_ << " fnv64x3=" << far_checksum_ << '\n';
    }
    // C100FAR3 (tools/farbuild3.cpp): J = 3 knots and a tail slope per ray,
    // as a palette index (one byte per ray, 255 = escape to a 2-byte stream);
    // see the format note in farbuild3.cpp.
    void load_far3(const char* path, std::uint64_t size, const std::uint8_t* header) {
        std::uint32_t fields[12];
        std::memcpy(fields, header + 8, sizeof(fields));
        std::uint64_t rays = 0;
        std::memcpy(&rays, header + 56, 8);
        far_xn_ = int(fields[2]); far_zones_ = int(fields[3]);
        const unsigned knots = fields[4];
        if (far_classes_ != fields[5]) throw std::runtime_error("C100 far class count differs from the prepared layout");
        far_classes_ = fields[5];
        const unsigned palette = fields[8];
        const std::uint64_t escapes = fields[9], edge_slope_bytes = fields[10];
        const std::uint64_t palette_bytes = std::uint64_t(palette) * (knots + 1);
        const std::uint64_t data_offset = 64 + 256 + 64 + palette_bytes;
        if (fields[0] != 3U || fields[1] != unsigned(kBandY) || fields[6] != 208 || fields[7] != 288 || knots != 3 ||
            far_xn_ < 0 || far_xn_ > 40 || far_zones_ < 1 || far_zones_ > 8 ||
            far_classes_ != unsigned(2 * far_xn_ + 1 + 20 * far_zones_) || palette < 1 || palette > 65536 ||
            rays != std::uint64_t(208) * 2 * far_classes_ * 288 * 12 || escapes > rays ||
            size != data_offset + rays + 2 * escapes + edge_slope_bytes || rays + 8 >= 0x7fffffffULL)
            throw std::runtime_error("C100 far3 asset layout");
        std::ifstream f(path, std::ios::binary);
        f.seekg(64);
        std::uint8_t class_block[256], model[64];
        f.read(reinterpret_cast<char*>(class_block), 256);
        f.read(reinterpret_cast<char*>(model), 64);
        std::vector<std::uint8_t> codes(static_cast<std::size_t>(palette_bytes));
        f.read(reinterpret_cast<char*>(codes.data()), static_cast<std::streamsize>(codes.size()));
        if (!f) throw std::runtime_error("C100 far3 header blocks");
        const unsigned k1 = model[0], k2 = model[1], k3 = model[2];
        const int q[3] = {model[16], model[17], model[18]};
        far3_sref_[0] = model[32]; far3_sref_[1] = model[33];
        if (!(k1 >= 1 && k1 < k2 && k2 < k3 && k3 <= 40) || q[0] < 1 || q[1] < 1 || q[2] < 1 ||
            far3_sref_[0] < 100 || far3_sref_[0] > 160 || far3_sref_[1] < 100 || far3_sref_[1] > 160)
            throw std::runtime_error("C100 far3 model block");
        far3_k_[0] = k1; far3_k_[1] = k2; far3_k_[2] = k3;
        const unsigned lo[4] = {0, k1, k2, k3}, span[4] = {k1, k2 - k1, k3 - k2, 1};
        // palette entry: U1, U2, U3 (cumulative excess at the knots), U3 + tail slope code
        far3_pal_.assign(std::size_t(palette) * 4 + 8, 0);
        int max_step = 0;
        for (unsigned i = 0; i < palette; ++i) {
            const std::uint8_t* c = codes.data() + std::size_t(i) * 4;
            const int u1 = q[0] * (int(c[0]) - 128), u2 = u1 + q[1] * (int(c[1]) - 128), u3 = u2 + q[2] * (int(c[2]) - 128);
            const int u4 = u3 + (int(c[3]) - 128);
            const int u[4] = {u1, u2, u3, u4};
            int prev = 0;
            for (int j = 0; j < 4; ++j) {
                if (u[j] < -30000 || u[j] > 30000) throw std::runtime_error("C100 far3 palette range");
                max_step = std::max(max_step, std::abs(u[j] - prev) * int(j < 3 ? span[j] : 42 - k3));
                far3_pal_[std::size_t(i) * 4 + j] = static_cast<std::int16_t>(u[j]);
                prev = u[j];
            }
        }
        // floor((dU*(n-lo) + span/2) / span) = ((that + kBias*span) * inv >> 40) - kBias,
        // exact for every numerator in [0, 2^20) (checked below).
        if (max_step + 64 >= int(kFar3Bias)) throw std::runtime_error("C100 far3 step range");
        for (int j = 0; j < 4; ++j) {
            far3_lo_[j] = lo[j];
            far3_add_[j] = span[j] / 2 + kFar3Bias * span[j];
            far3_inv_[j] = ((std::uint64_t(1) << 40) + span[j] - 1) / span[j];
            for (std::uint64_t x = 0; x < (std::uint64_t(1) << 20); ++x)
                if (((x * far3_inv_[j]) >> 40) != x / span[j]) throw std::runtime_error("C100 far3 reciprocal");
        }
        // Index bytes and the escape stream are read side by side.  Each block of
        // 16 index bytes is widened with SSE2, then its escape lanes (255) are
        // patched from the escape stream in lane order.
        // One (sc, sign) slab at a time, scattered into the far blocks.
        const std::size_t slab_rays = std::size_t(far_classes_) * 288 * 12;
        std::vector<std::uint16_t> slab_buf(slab_rays + 8, 0), slab_scratch;
        std::ifstream index_in(path, std::ios::binary), escape_in(path, std::ios::binary);
        index_in.seekg(static_cast<std::streamoff>(data_offset));
        escape_in.seekg(static_cast<std::streamoff>(data_offset + rays));
        if (!index_in || !escape_in) throw std::runtime_error("C100 far3 streams");
        const std::size_t kChunk = slab_rays;
        std::vector<std::uint8_t> bytes(kChunk + 16), esc(2 * kChunk + 16, 0);
        std::size_t esc_have = 0;                    // valid escape bytes in esc[0, esc_have)
        std::uint64_t escapes_left = escapes;        // escapes not yet read from the file
        std::uint64_t used_escapes = 0;
        std::uint64_t h[2] = {1469598103934665603ULL, 1469598103934665603ULL};
        std::uint64_t he[4] = {1469598103934665603ULL, 1469598103934665603ULL, 1469598103934665603ULL, 1469598103934665603ULL};
        std::uint64_t escape_number = 0;
        unsigned max_index = 0, max_byte = 0;
        for (std::uint64_t done = 0; done < rays;) {
            const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, rays - done));
            index_in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(want));
            if (!index_in) throw std::runtime_error("C100 far3 read");
            // top up the escape buffer to cover the worst case of this chunk
            const std::size_t room = 2 * want - std::min(esc_have, 2 * want);
            const std::size_t take = static_cast<std::size_t>(std::min<std::uint64_t>(room / 2, escapes_left)) * 2;
            if (take) {
                escape_in.read(reinterpret_cast<char*>(esc.data() + esc_have), static_cast<std::streamsize>(take));
                if (!escape_in) throw std::runtime_error("C100 far3 escape read");
                for (std::size_t j = 0; j < take; j += 2, ++escape_number) {
                    const unsigned unit = (unsigned(esc[esc_have + j]) << 8) | esc[esc_have + j + 1];
                    auto& lane = he[escape_number & 3U];
                    lane = (lane ^ unit) * 1099511628211ULL;
                }
                esc_have += take; escapes_left -= take / 2;
            }
            std::uint16_t* out = slab_buf.data();
            std::size_t pos = 0;
            unsigned top = 0;                        // largest escaped index
            const __m128i all_ones = _mm_set1_epi8(char(0xFF)), zero = _mm_setzero_si128();
            __m128i byte_max = zero;
            std::size_t i = 0;
            for (; i + 16 <= want; i += 16) {
                const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes.data() + i));
                byte_max = _mm_max_epu8(byte_max, v);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), _mm_unpacklo_epi8(v, zero));
                _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i + 8), _mm_unpackhi_epi8(v, zero));
                for (unsigned m = unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(v, all_ones))); m; m &= m - 1U) {
                    const unsigned value = 255U + ((unsigned(esc[pos]) << 8) | esc[pos + 1]);
                    pos += 2;
                    top = std::max(top, value);
                    out[i + unsigned(__builtin_ctz(m))] = static_cast<std::uint16_t>(value);
                }
            }
            for (; i < want; ++i) {
                const unsigned b = bytes[i];
                max_byte = std::max(max_byte, b);
                if (b != 255U) {
                    out[i] = static_cast<std::uint16_t>(b);
                    continue;
                }
                const unsigned value = 255U + ((unsigned(esc[pos]) << 8) | esc[pos + 1]);
                pos += 2;
                top = std::max(top, value);
                out[i] = static_cast<std::uint16_t>(value);
            }
            {
                alignas(16) std::uint8_t lanes[16];
                _mm_store_si128(reinterpret_cast<__m128i*>(lanes), byte_max);
                for (const auto lane : lanes) max_byte = std::max(max_byte, unsigned(lane));
            }
            if (pos > esc_have) throw std::runtime_error("C100 far3 escape stream too short");
            used_escapes += pos / 2;
            std::memmove(esc.data(), esc.data() + pos, esc_have - pos);
            esc_have -= pos;
            std::fill(esc.begin() + static_cast<std::ptrdiff_t>(esc_have), esc.begin() + static_cast<std::ptrdiff_t>(esc_have) + 2, 0);
            max_index = std::max(max_index, top);
            for (std::size_t j = 0; j + 8 <= want; j += 8) {
                std::uint64_t w;
                std::memcpy(&w, bytes.data() + j, 8);
                h[0] = (h[0] ^ w) * 1099511628211ULL;
            }
            if (want != slab_rays) throw std::runtime_error("C100 far3 slab");
            scatter_far_slab(std::size_t(done / slab_rays), slab_buf.data(), slab_scratch);
            done += want;
        }
        if (used_escapes != escapes || esc_have != 0 || escapes_left != 0)
            throw std::runtime_error("C100 far3 escape count");
        h[1] = he[0] ^ (he[1] * 3) ^ (he[2] * 5) ^ (he[3] * 7);
        // non-escape bytes are < 255: they only matter for a palette of <= 255 entries
        if (max_index >= palette || (palette <= 255U && max_byte >= palette))
            throw std::runtime_error("C100 far3 index exceeds the palette");
        std::uint64_t hp = 1469598103934665603ULL;
        for (const auto byte : codes) hp = (hp ^ byte) * 1099511628211ULL;
        const auto rotl = [](std::uint64_t v, unsigned r) { return (v << r) | (v >> (64U - r)); };
        far_checksum_ = h[0] ^ rotl(h[1], 21) ^ rotl(hp, 42);
        std::vector<unsigned> used(far_classes_, 0);
        for (int i = 0; i < kQueryCols; ++i) {
            if (far_class_[i] != class_block[i]) throw std::runtime_error("C100 far class map differs from the prepared layout");
            if (far_class_[i] >= far_classes_) throw std::runtime_error("C100 far class map");
            ++used[far_class_[i]];
        }
        for (unsigned c = 0; c < far_classes_; ++c)
            if (!used[c]) throw std::runtime_error("C100 far class map has an empty class");
        far_v3_ = true;
        if (edge_slope_bytes) apply_far_edge_slopes(path, data_offset + rays + 2 * escapes, edge_slope_bytes);
        if (far_checksum_ != c100identity::far_fnv64x3) throw std::runtime_error("C100 far asset checksum: " + std::to_string(far_checksum_));
        std::cerr << "[c100-far] format=C100FAR3 classes=" << far_classes_ << " knots=" << k1 << "," << k2 << "," << k3
                  << " q=" << q[0] << "," << q[1] << "," << q[2] << " palette=" << palette << " fnv64x3=" << far_checksum_ << '\n';
    }
    // On far edge rows only the extended columns read high + steps * delta (columns up to 59 are stored),
    // so delta may hold a slope fitted over steps 1..6 and every period (tools/farslope.cpp).
    // Stream: int8 delta changes, [sc][dx sign * 10 + dx mod 10][tc][dy sign * 12 + phase].
    void apply_far_edge_slopes(const char* path, std::uint64_t offset, std::uint64_t bytes) {
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        constexpr std::size_t kKeys = c100farec556::kExtensionKeys, kGroups = 24U, kPerSource = kKeys * 288U * kGroups;
        if (!far_edge_coeff_record_mode_ || bytes != 208U * kPerSource) throw std::runtime_error("C100 far edge slope layout");
        std::ifstream f(path, std::ios::binary);
        f.seekg(static_cast<std::streamoff>(offset));
        std::vector<std::int8_t> stream(kPerSource);
        std::uint64_t changed = 0, hash = 1469598103934665603ULL;
        for (std::size_t sc = 0; sc < 208U; ++sc) {
            f.read(reinterpret_cast<char*>(stream.data()), static_cast<std::streamsize>(kPerSource));
            if (!f) throw std::runtime_error("C100 far edge slope read");
            for (std::size_t j = 0; j + 8 <= kPerSource; j += 8) {
                std::uint64_t w;
                std::memcpy(&w, stream.data() + j, 8);
                hash = (hash ^ w) * 1099511628211ULL;
            }
            std::uint32_t* word = far_edge_coeff_record_.data() + sc * kGroups * 288U * c100farec556::kWordsPerBlock + c100farec556::kColumns;
            for (std::size_t group = 0; group < kGroups; ++group)
                for (std::size_t tc = 0; tc < 288U; ++tc, word += c100farec556::kWordsPerBlock)
                    for (std::size_t key = 0; key < kKeys; ++key) {
                        const int change = stream[(key * 288U + tc) * kGroups + group];
                        if (!change) continue;
                        const unsigned code = word[key] & 65535U;
                        const int delta = int(code >> 10U) + change;
                        const unsigned fitted = (unsigned(delta) << 10U) | (code & 1023U);
                        if (code == c100sharedtc::kCoefficient16Escape || delta < 0 || delta > 63 || fitted == c100sharedtc::kCoefficient16Escape)
                            throw std::runtime_error("C100 far edge slope range");
                        word[key] = (word[key] & 0xffff0000U) | fitted;
                        ++changed;
                    }
        }
        far_checksum_ ^= (hash << 7U) | (hash >> 57U);
        std::cerr << "[c100-far] edge_slope_words=" << changed << '\n';
#else
        (void)path; (void)offset; (void)bytes;
        throw std::runtime_error("C100 far edge slope needs the fused far words");
#endif
    }
    std::uint32_t growth(std::uint32_t record, unsigned periods, unsigned sref) const {
        if (far_v3_) {
            const unsigned j = unsigned(periods > far3_k_[0]) + unsigned(periods > far3_k_[1]) + unsigned(periods > far3_k_[2]);
            const std::int16_t* e = far3_pal_.data() + std::size_t(record) * 4;
            const int hi = e[j];
            const int lo = j ? e[j - 1] : 0;
            const std::uint64_t num = std::uint64_t(std::int64_t(hi - lo) * int(periods - far3_lo_[j]) + std::int64_t(far3_add_[j]));
            return std::uint32_t(int(sref * periods) + lo + int((num * far3_inv_[j]) >> 40) - int(kFar3Bias));
        }
        const std::uint32_t packed = record;
        const std::uint32_t a1 = ((packed & 63U) << far_shift_) + 125U * far_k1_ - std::uint32_t(far_bias1_);
        if (periods <= far_k1_)
            return static_cast<std::uint32_t>(((std::uint64_t(a1) * periods + far_k1_ / 2) * far_inv1_) >> 40);
        const std::uint32_t step = (((packed >> 6) & 63U) << far_shift_) + 125U * (far_k2_ - far_k1_) -
                                   std::uint32_t(far_bias2_);
        if (periods <= far_k2_)
            return a1 + static_cast<std::uint32_t>(((std::uint64_t(step) * (periods - far_k1_) +
                                                      (far_k2_ - far_k1_) / 2) * far_inv2_) >> 40);
        return a1 + step + ((packed >> 12) + 125U) * (periods - far_k2_);
    }

    // ---- descriptor construction ----
    void describe_core(unsigned sc, unsigned tc, int dx, int dy, PreparedAccess& access) const {
        access.tc = static_cast<std::uint16_t>(tc);
        const int ay = dy < 0 ? -dy : dy;
#if C100_LASTNET_COUNTERS
        ++lastnet_counts_[ay<=kBandY?LN_DESCRIBE_BAND:LN_DESCRIBE_FAR];
#endif
        if (ay <= kBandY) {
            access.row = row_offset(sc, dx, dy);
            return;
        }
        const unsigned periods = unsigned(ay - kBandY + 11) / 12U;
        const int edge = ay - 12 * int(periods);                 // kBandY-11 .. kBandY
        const unsigned phase = unsigned(edge - (kBandY - 11));
        const unsigned sign = dy < 0 ? 1U : 0U;
        access.periods = static_cast<std::uint16_t>(periods);
        const std::size_t block = far_block_index(sc, sign, phase, tc) * far_block_bytes_;
        // Growth uses the original physical dx class even when the edge core
        // is reconstructed from two smaller horizontal coordinates.
        access.ray = static_cast<std::uint32_t>(block + rec_off_[far_class_[unsigned(dx+kQueryX)]]);
        access.sref = static_cast<std::uint16_t>(far3_sref_[sign]);
#if C100_HORIZONTAL_HALF_BAND
        if(dx < -kBandX || dx > kBandX) {
            access.row=row_offset(sc,dx,dy<0?-edge:edge);
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
            if(far_edge_coeff_record_mode_)access.edge=c100farec556::coefficient_word(access.row,tc);
#endif
            // second_row retains its resolved sentinel for an extension.
            // evaluate_core and prefetch branch on the row token first.
            return;
        }
#endif
        const unsigned x = unsigned(dx + kBandX);
        const auto base_index=static_cast<std::uint32_t>(edge_index(sc,sign,phase,x));
#if C100_SHARED_TC_SUPPORTED
        if(shared_tc_active_)access.row=c100sharedtc::kSharedTag|base_index;
        else
#endif
            access.row = static_cast<std::uint32_t>(band_row_index(sc, dx, dy < 0 ? -edge : edge) * kRowBytes);
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
        if(far_edge_coeff_record_mode_)access.edge=c100farec556::absolute_index(base_index,tc);
        else
#endif
        access.edge = static_cast<std::uint32_t>(block + edge_off_[x]);
        access.second_row = base_index;   // edge base (far only), not a row token
    }
    bool prepare_core(unsigned sc, int tc, int source_x, int source_y, int tx, int ty, int dx, int dy,
                      unsigned additive, unsigned line, PreparedAccess& access, bool raw_near) const {
        const auto resolved = [&](std::uint32_t value) {
#if C100_LASTNET_COUNTERS
            ++lastnet_counts_[LN_PREPARE_RESOLVED];
#endif
            access.additive_or_value = value; return true;
        };
        if (dx < -kQueryX || dx > kQueryX || dy < -549 || dy > 549) return false;
        if (dx == 0 && dy == 0) {
            const unsigned cert = short_arc_certificate_[sc * 288 + unsigned(tc)];
            if (cert) return resolved(additive + cert);
        }
#if C100_P44_CERTS
        unsigned exact_near_core = 0;
        if (p44_near_enabled_ && near_certificate_.predict(sc, unsigned(tc), source_x, source_y, dx, dy, exact_near_core))
            return resolved(additive + line + exact_near_core);
        std::uint32_t exact_line_core = 0;
        if (p44_line_enabled_ && line_certificate_.predict(sc, unsigned(tc), source_x, source_y, dx, dy, line, exact_line_core))
            return resolved(additive + exact_line_core);
#endif
        describe_core(sc, unsigned(tc), dx, dy, access);
#if C100_HORIZONTAL_HALF_BAND
        access.additive_or_value = finite_delay_sum(additive,line);
#else
        access.additive_or_value = additive + line;
#endif
        // Signed Block-geometry correction; unsigned wrap-around is intended
        // (the corrected total stays positive: |correction| <= 127).
        if (dx != 0 || dy != 0) access.block = block_index(source_x, source_y, tx, ty);
        if (access.periods) return true;
#if C100_LASTNET_PROFILE
        access.ray=lastnet_.id(tx,ty,dx,dy);
        access.edge=(dx==0&&dy==0)?lastnet_.direct(sc,unsigned(tc)):65535U;
#if C100_LASTNET_ZERO_EFFECT
        if(access.ray!=C100LastNetProfile::none&&lastnet_zero_effect(access.ray,unsigned(tc)))
            access.ray|=kLastNetZeroEffectFlag;
#endif
#endif
        if (raw_near && p45_enabled_) {
#if P45_NEAR_DIRECT
            // An ordinary near row reads its floor when it is consumed, after two stages of fetches.
            const auto near_index=lower_bound_.near_index(sc,unsigned(tc),dx,dy);
            if(near_index!=P45LowerBound::kNotNear&&!((source_x<76&&tx>89)||(tx<76&&source_x>89))) {
                access.ray=near_index+1U;
                access.edge=unsigned(source_x);
            } else {
#endif
            unsigned near_nominal = 0xffffffffU;
            const unsigned delta = lower_bound_.correction(sc, unsigned(tc), source_x, dx, dy, near_nominal);
            if (delta && near_nominal != 0xffffffffU) access.lower = static_cast<std::uint16_t>(near_nominal + delta);
#if P45_NEAR_DIRECT
            }
#endif
        }
        // Frozen G domain: normalized core endpoints on opposite sides of
        // x=76..89 and both rows inside the same horizontally crossable Block.
#ifdef C100_G_FULL_WIDTH
        // The exact band covers every dx, so the crossable-Block branch is not
        // limited to the old P32 table width.
        if (((source_x < 76 && tx > 89) || (tx < 76 && source_x > 89))) {
#else
        if (dx >= -96 && dx <= 95 && ((source_x < 76 && tx > 89) || (tx < 76 && source_x > 89))) {
#endif
            const unsigned detour = row_defect_detour(source_y, ty);
            if (detour != kInfiniteDelay) {
                const int contracted_dx = dx - (dx > 0 ? 14 : -14);
#if R212_G_STAY
                // Both ends sit in one Block band on opposite sides. A skip Net nearly always
                // wins, and a skip is a free path over the width without the Block, plus its fee.
                access.row = row_offset(sc, contracted_dx, dy);
                access.additive_or_value = finite_delay_sum(access.additive_or_value, 292U);
                access.block = kNoBlock;
                access.lower = access.lower > 292U ? static_cast<std::uint16_t>(access.lower - 292U) : std::uint16_t(0);
#else
                access.second_row = row_offset(sc, contracted_dx, dy);
                access.defect_detour = detour;
#if C100_THRESHOLD_EVENT || C100_CROSSING_TRANSFER
                // Band-only G descriptor. No field grows, and far/resolved/
                // other rows never consult the threshold table.
                access.ray=unsigned(source_x)|(unsigned(source_y)<<7U);
                access.edge=unsigned(tx)|(unsigned(ty)<<7U);
                access.sref=static_cast<std::uint16_t>(sc);
#endif
#endif // R212_G_STAY
            }
        }
#if C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET
        // Deferred mode leaves the core descriptor live for its normal batch
        // prefetch, reusing fields that only far accesses otherwise consume.
        if (geo_fast_ && std::abs(dy) <= 38 &&
            (C100PathEndpoints::gate(source_x,source_y) || C100PathEndpoints::gate(tx,ty))) {
            const bool source_gate = C100PathEndpoints::gate(source_x,source_y)
#if C100_ENDPOINT_STATE_GATE
                && endpoint_state_gate_.first(sc,source_x,source_y)
#endif
                ;
            const bool target_gate = C100PathEndpoints::gate(tx,ty)
#if C100_ENDPOINT_STATE_GATE
                && endpoint_state_gate_.last(unsigned(tc),tx,ty)
#endif
                ;
#if C100_PATH_DEFERRED
            access.ray = unsigned(source_x) | (unsigned(source_y) << 7U);
            access.edge = unsigned(tx) | (unsigned(ty) << 7U);
            access.sref = static_cast<std::uint16_t>(sc | (source_gate ? 0x100U : 0U) | (target_gate ? 0x200U : 0U));
#else
            const auto value = apply_path_bounds(sc,unsigned(tc),source_x,source_y,tx,ty,additive,
                                                 evaluate(access),source_gate,target_gate);
            access = PreparedAccess{}; access.additive_or_value = value;
#endif
        }
#endif
        return true;
    }

#if C100_PATH_ENDPOINT_BOUND || C100_PATH_FRONTIER_BUDGET
    std::uint32_t path_line_fee(int x,int y,int xx,int yy) const {
        return geo_vpre()[unsigned(std::max(x,xx))]-geo_vpre()[unsigned(std::min(x,xx))] +
               geo_hpre()[unsigned(std::max(y,yy))]-geo_hpre()[unsigned(std::min(y,yy))];
    }
    // Shared by eager and deferred paths: identical arithmetic, order, gates,
    // early-exit thresholds and frontier budgets. Only the execution phase moves.
    std::uint32_t apply_path_bounds(unsigned sc,unsigned tc,int source_x,int source_y,int tx,int ty,
                                    unsigned additive,std::uint32_t value,bool source_gate,bool target_gate) const {
        const auto core = [&](unsigned s,unsigned t,int x,int y) {
            auto v = row_value(row_offset(s,x,y),t);
            if (!x && !y) v = std::min(v,path_endpoints_.direct(s,t));
            return v;
        };
        const auto forward = [&](int x,int y,int ddx,int ddy) { return geo_forward(x,y,ddx,ddy); };
        const auto reverse = [&](int x,int y,int ddx,int ddy) { return geo_reverse(x,y,ddx,ddy); };
        const auto fee = [&](int x,int y,int xx,int yy) { return path_line_fee(x,y,xx,yy); };
        std::uint32_t lower = 0;
#if C100_PATH_ENDPOINT_BOUND
        if (source_gate) lower = path_endpoints_.first(sc,tc,source_x,source_y,tx,ty,core,forward,fee,value-additive);
        if (lower) value = std::max(value,additive+lower);
        if (target_gate) lower = path_endpoints_.last(sc,tc,source_x,source_y,tx,ty,core,reverse,fee,value-additive);
        if (lower) value = std::max(value,additive+lower);
#endif
#if C100_PATH_FRONTIER_BUDGET
        std::uint32_t upper; unsigned expanded,lookups;
        lower = path_endpoints_.frontier(sc,tc,source_x,source_y,tx,ty,C100_PATH_FRONTIER_BUDGET,
                                         core,forward,fee,upper,expanded,lookups);
        if (lower) value = std::max(value,additive+lower);
#endif
        return value;
    }
    C100PathEndpoints path_endpoints_;
#endif
#if C100_ENDPOINT_STATE_GATE
    C100EndpointStateGate endpoint_state_gate_;
#endif
    std::array<std::int16_t, 496> target_{};
    std::array<std::uint16_t, 208> source_{};
    std::array<std::int16_t, 496> source_class_by_port_{};
    std::array<std::int16_t, 496> peeled_target_class_{};
    std::array<std::uint16_t, 496> final_source_port_{};
    std::array<DefectBlockBand, 6> defect_block_bands_{};
    // computed endpoint Net geometry
    bool geo_fast_ = false;
    unsigned geo_blocks_ = 0;
    std::vector<std::uint8_t> geo_cell_;           // bit 0 exists, bit 1 inside a Block, bit 2 horizontally crossable
    std::array<std::uint8_t, 550> geo_hb_width_{};  // horizontally crossable Block of the row (0 = none)
    std::array<std::int16_t, 550> geo_hb_left_{}, geo_hb_right_{};
    std::array<std::uint16_t, 550> geo_hb_delay_{};
    // The original two prefix ranges share one real array. Axis-selected
    // batch gathers may address either range without crossing array bounds.
    static constexpr unsigned kGeoHorizontalPrefix=121U;
    std::array<std::uint32_t,121U+551U> geo_line_prefix_{};
    std::uint32_t* geo_vpre(){return geo_line_prefix_.data();}
    const std::uint32_t* geo_vpre()const{return geo_line_prefix_.data();}
    std::uint32_t* geo_hpre(){return geo_line_prefix_.data()+kGeoHorizontalPrefix;}
    const std::uint32_t* geo_hpre()const{return geo_line_prefix_.data()+kGeoHorizontalPrefix;}
    std::array<std::uint8_t, 496> geo_fhas_{}, geo_rhas_{};
    std::array<std::int8_t, 496> geo_fdx_{}, geo_fdy_{}, geo_rdx_{}, geo_rdy_{};
    std::array<std::uint16_t, 550> defect_yline_prefix_{};
    std::array<std::uint32_t, 550> defect_row_cost_{};
    std::vector<std::uint8_t> short_arc_certificate_;
    P45LowerBound lower_bound_;
    bool p45_enabled_ = true, p44_near_enabled_ = true, p44_line_enabled_ = true;
    bool verify_pack_ = std::getenv("C100_VERIFY_PACK") != nullptr;
    std::uint64_t verify_checked_ = 0, verify_mismatch_ = 0, verify_under_ = 0, verify_max_error_ = 0;
    std::vector<std::uint8_t> edge_codes_;            // start-up scratch of pack_edges
#if C100_P44_CERTS
    P44NearCertificate near_certificate_;
    P44LineCertificate line_certificate_;
#endif
    c100::CoreGraph graph_;
#if C100_CROSSING_TRANSFER
    C100CrossingTransfer crossing_;
#endif
#if C100_THRESHOLD_EVENT
    C100ThresholdEvent threshold_;
#endif
#if C100_LASTNET_PROFILE
    C100LastNetProfile lastnet_;
#endif
    std::vector<InList> in_;
    // 32-byte aligned rows of 160 uint16 delays per target class.
    std::vector<std::uint16_t> dense_delay_;
    std::vector<std::uint8_t> dense_delay8_;         // byte-lane copy (255 = no Arc)
    std::vector<std::int8_t> block_;                  // Block-geometry corrections: cross | strip
    std::array<std::uint8_t, 120> block_side_{};
    std::array<std::uint8_t, 550> block_ycode_{};
    std::uint16_t block_sx_[9][120] = {}, block_tx_[9][120] = {};
    std::uint16_t block_sy_[9][8] = {}, block_ty_[9][8] = {};
    std::array<std::uint8_t, 1099> block_dy_lut_{};
    bool row_avx2_ = false;
    std::vector<std::uint8_t, C100DefaultInitAllocator<std::uint8_t>> arena_;
    std::size_t inner_begin_ = 0;
    // merged far blocks (see prepare_far_layout): edge bytes + growth records
#if C100_UNIFIED_COST_OWNER
    c100unified::View<std::uint8_t> farblk_;
#else
    std::vector<std::uint8_t, C100DefaultInitAllocator<std::uint8_t>> farblk_;
#endif
    std::array<std::uint16_t, kCols> edge_off_{};
    std::vector<std::uint16_t> rec_off_;
    std::size_t far_block_bytes_ = 0;
#if C100_UNIFIED_COST_OWNER
    c100unified::HalfView edge_base_;
#else
    std::vector<std::uint16_t> edge_base_;
#endif
#if C100_FAR_EDGE_COEFF_RECORD_SUPPORTED
    // Separate large owners: none are charged to shared-TC's small scratch budget.
#if C100_UNIFIED_COST_OWNER
    c100unified::View<std::uint8_t> far_edge_q_;
#else
    std::vector<std::uint8_t,C100DefaultInitAllocator<std::uint8_t>> far_edge_q_;
#endif
#if C100_UNIFIED_COST_OWNER
    c100unified::View<std::uint32_t> far_edge_coeff_record_;
#else
    std::vector<std::uint32_t,C100DefaultInitAllocator<std::uint32_t>> far_edge_coeff_record_;
#endif
    c100farec556::ClassLayout far_edge_coeff_record_classes_;
    std::uint64_t far_edge_coeff_record_blocks_=0,far_edge_coeff_record_stored_records_=0,far_edge_coeff_record_extension_records_=0;
    bool far_edge_coeff_record_staging_=false,far_edge_coeff_record_mode_=false;
    std::uint64_t far_edge_coeff_record_bound_=0,far_edge_coeff_record_values_=0,far_edge_coeff_record_min_=0,far_edge_coeff_record_max_=0;
    std::size_t far_edge_coeff_record_q_capacity_peak_=0,far_edge_coeff_record_base_capacity_peak_=0;
    std::size_t far_edge_coeff_record_migration_capacity_bytes_=0;
#endif
    std::array<std::uint16_t, kQueryCols> far_class_{};
    int far_xn_ = 0, far_zones_ = 0, far_bias1_ = 0, far_bias2_ = 0;
    unsigned far_k1_ = 0, far_k2_ = 0, far_shift_ = 0, far_classes_ = 0;
    std::uint64_t far_inv1_ = 0, far_inv2_ = 0, far_checksum_ = 0;
    // C100FAR3
    static constexpr unsigned kFar3Bias = 4096;
    bool far_v3_ = false;
    unsigned far3_k_[3] = {0, 0, 0}, far3_lo_[4] = {0, 0, 0, 0}, far3_add_[4] = {0, 0, 0, 0}, far3_sref_[2] = {0, 0};
    std::uint64_t far3_inv_[4] = {0, 0, 0, 0};
    std::vector<std::int16_t> far3_pal_;
    double band_seconds_ = 0;
    double phase_[5] = {0, 0, 0, 0, 0};   // solve, pack rows, pack edges, logic accumulate, logic pack
    const char* band_path_ = "none";
#if C100_LASTNET_COUNTERS || C100_LASTNET_ZERO_EFFECT
    // Append metadata: the existing uninstrumented kernel field offsets stay
    // unchanged when enabling the small zero-effect certificate.
    std::array<std::uint16_t,2773> lastnet_nonzero_masks_{};
    std::array<std::uint16_t,288> lastnet_target_masks_{};
#endif
#if C100_SHARED_TC_SUPPORTED
    std::array<std::uint16_t,288> shared_tc_min_arc_{};
    std::vector<std::uint8_t> shared_tc_outer_scratch_;
    std::vector<std::uint16_t> shared_tc_inner_scratch_;
    c100sharedtc::BuildStats shared_tc_stats_{};
    bool shared_tc_active_=false;
#endif
#if C100_HORIZONTAL_COEFF
#if C100_COEFF16_BIASED
#if C100_UNIFIED_COST_OWNER
    c100unified::HalfView horizontal_coefficients_;
#else
    std::vector<std::uint16_t,C100DefaultInitAllocator<std::uint16_t>> horizontal_coefficients_;
#endif
#else
    std::vector<std::uint32_t,C100DefaultInitAllocator<std::uint32_t>> horizontal_coefficients_;
#endif
#endif
#if C100_VERTICAL_PORT_STATE
    C100VerticalPortState vertical_port_state_;
#endif
#if C100_MANDATORY_CUT
    C100MandatoryCut mandatory_cut_;
#endif
#if C100_NEAR_WINNER_STATE
    C100NearWinnerState near_winner_state_;
    C100LocalProposalOrder local_proposal_order_;
#endif
#if C100_MAIN_PACKED10
    std::vector<std::uint32_t,C100DefaultInitAllocator<std::uint32_t>> main_packed10_arena_;
    std::vector<std::uint8_t,C100DefaultInitAllocator<std::uint8_t>> main_packed10_anchors_;
    std::vector<c100mainpacked10::ExactAnchor> main_packed10_exceptions_;
    std::uint64_t main_packed10_rows_=0,main_packed10_values_=0,main_packed10_anchor_rows_=0,main_packed10_anchor_values_=0;
    std::uint64_t main_packed10_checks_=0,main_packed10_escape_checks_=0;
    std::uint32_t main_packed10_min_=0xffffffffU,main_packed10_max_=0;
    std::size_t main_packed10_anchor_peak_=0;
    bool main_packed10_ready_=false;
#endif
};
}  // namespace pango
