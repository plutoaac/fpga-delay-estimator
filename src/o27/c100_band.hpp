#pragma once
// Exact translation-invariant core distances inside a rectangular window,
// generated at start-up from the architecture (no shipped table).
//
// T(sc, hub, d): cheapest Arc cost from source class sc at displacement 0 to
// I-port hub at displacement d in the infinite Line/Block-free SRB grid.
// Two exact generators over the same window with margin:
//  * sweep (default): every contracted edge is purely horizontal or purely
//    vertical, so rounds of an upward and a downward row sweep are run; per
//    row a hub worklist closes the horizontal edges with whole-row relaxations
//    (16 x lanes per vector), then the vertical edges of the sweep direction
//    are pushed to the rows ahead.  A pending flag per (hub,row,edge family)
//    is set whenever any lane of the row improves and cleared when that family
//    is relaxed with the current values; the loop ends with no pending flag,
//    i.e. at a fixed point of the Bellman equations, which for positive delays
//    is the exact window distance.
//  * bucket: label-correcting search over x blocks of 16 (SSE2/AVX2) or 32
//    (AVX-512BW) lanes ordered by a bucket queue (C100_BAND_ALGO=bucket).
// All paths compute the same exact distances.  Margins x=16 / y=20 reproduce
// a full-domain Dijkstra for every entry of the |dx|<=119, |dy|<=50 window
// for all 208 source classes (tools/band_test.cpp, tools/sweep_test.cpp).
//
// No request identities are involved: the table depends only on the five
// architecture JSON files.  Single-threaded.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <immintrin.h>

#ifndef C100_BAND_ROW_MAJOR
#define C100_BAND_ROW_MAJOR 1
#endif
#ifndef C100_BAND_PULL
#define C100_BAND_PULL 0
#endif
#if C100_BAND_PULL != 0 && C100_BAND_PULL != 1
#error "C100_BAND_PULL must be 0 or 1"
#endif
#ifndef C100_BAND_SHIFT
#define C100_BAND_SHIFT 6
#endif

namespace c100 {

struct CoreEdge { std::uint16_t hub; std::int16_t dx, dy; std::uint16_t w; };
struct CoreIn { std::uint16_t src, w; };

struct CoreGraph {
    unsigned n_src = 0, n_tgt = 0, n_hub = 0;
    std::vector<std::uint16_t> hub_of_src, src_of_hub;
    std::vector<std::uint32_t> edge_begin, in_begin;
    std::vector<CoreEdge> edges;      // contracted: source class -Arc-> Z -Net-> hub
    std::vector<CoreIn> ins;          // Arcs into a target class
};

class BandSolver {
  public:
    enum class Path { Sse2, Avx2, Avx512 };
    enum class Algo { Sweep, Bucket };

    // Target window: |dx| <= rx, |dy| <= ry.  Search window adds the margins.
    BandSolver(const CoreGraph& g, int rx, int ry, int margin_x, int margin_y)
        : g_(g), rx_(rx), ry_(ry), mx_(margin_x), my_(margin_y) {
        if (g.n_hub != 160) throw std::runtime_error("c100 band hub count");
#if defined(__GNUC__) || defined(__clang__)
        __builtin_cpu_init();
        if (__builtin_cpu_supports("avx2")) path_ = Path::Avx2;
        // Measured on i5-11400H: 32-lane AVX-512 blocks cut pops only 15% and
        // were ~7% slower per source (116 vs 108 ms), so AVX2 is the default;
        // the AVX-512 path stays available for other hosts via C100_BAND_PATH.
        const bool avx512 = __builtin_cpu_supports("avx512bw") && __builtin_cpu_supports("avx512f");
#else
        const bool avx512 = false;
#endif
        if (const char* force = std::getenv("C100_BAND_PATH")) {
            const std::string v(force);
            if (v == "sse2") path_ = Path::Sse2;
            else if (v == "avx512" && avx512) path_ = Path::Avx512;
        }
        if (const char* algo = std::getenv("C100_BAND_ALGO"))
            if (std::string(algo) == "bucket") algo_ = Algo::Bucket;
        if (path_ == Path::Avx512) algo_ = Algo::Bucket;     // the sweep uses 16-lane rows
        // 32-lane sweep relaxation on AVX-512BW hosts (measured 20.6 vs 23.9 ms per
        // source, identical results over all 208 classes); C100_SWEEP_512=0 disables it.
        {
            const char* force512 = std::getenv("C100_SWEEP_512");
            sweep512_ = avx512 && path_ == Path::Avx2 && !(force512 && std::string(force512) == "0");
        }
        lanes_ = path_ == Path::Avx512 ? 32 : 16;
        lane_shift_ = path_ == Path::Avx512 ? 5 : 4;
        w_ = 2 * (rx + mx_) + 1;
        h_ = 2 * (ry + my_) + 1;
        blocks_ = (w_ + lanes_ - 1) / lanes_;
        stride_ = blocks_ * lanes_ + 2 * kGuardX;
        rows_ = h_ + 2 * kGuardY;
        plane_ = std::size_t(rows_) * stride_;
        dist_.assign(plane_ * g.n_hub + 64, 0xffffU);
        if (std::size_t(g.n_hub) * h_ * blocks_ >= 0xffffffffULL) throw std::runtime_error("c100 band units");
        pending_.assign(std::size_t(g.n_hub) * h_ * blocks_, kNoKey);
        edges_.resize(g.n_hub);
        for (unsigned h = 0; h < g.n_hub; ++h) {
            const unsigned sc = g.src_of_hub[h];
            for (auto k = g.edge_begin[sc]; k < g.edge_begin[sc + 1]; ++k) {
                const auto& e = g.edges[k];
                if (std::abs(e.dx) > kGuardX || std::abs(e.dy) > kGuardY)
                    throw std::runtime_error("c100 band span exceeds guard");
                if (e.w == 0) throw std::runtime_error("c100 band needs positive Arc delays");
                edges_[h].push_back(e);
                if (e.dx != 0 && e.dy != 0) algo_ = Algo::Bucket;   // the sweep needs axis-parallel edges
            }
        }
        for (auto& f : family_) f.resize(g.n_hub);
        for (unsigned h = 0; h < g.n_hub; ++h)
            for (const auto& e : edges_[h])
                family_[e.dy == 0 ? (e.dx > 0 ? kEast : kWest) : (e.dy > 0 ? kNorth : kSouth)][h].push_back(e);
        flags_.assign(std::size_t(h_) * g.n_hub, 0);
        // Horizontal closure order: topological order of the horizontal hub
        // graph without self loops (Kahn; ties by index, cycles broken at the
        // smallest remaining in-degree).  Any order gives the same fixed point;
        // this one lets more hub chains settle within one pass (-26% row
        // relaxations measured, tools/sweep_exp.cpp).
        {
            std::vector<unsigned> indeg(g.n_hub, 0);
            for (unsigned a = 0; a < g.n_hub; ++a)
                for (int f = kEast; f <= kWest; ++f)
                    for (const auto& e : family_[f][a]) if (e.hub != a) ++indeg[e.hub];
            std::vector<char> done(g.n_hub, 0);
            while (closure_order_.size() < g.n_hub) {
                unsigned pick = g.n_hub, best = ~0U;
                for (unsigned a = 0; a < g.n_hub; ++a)
                    if (!done[a] && indeg[a] < best) { best = indeg[a]; pick = a; }
                done[pick] = 1;
                closure_order_.push_back(pick);
                for (int f = kEast; f <= kWest; ++f)
                    for (const auto& e : family_[f][pick]) if (e.hub != pick && indeg[e.hub]) --indeg[e.hub];
            }
        }
#if C100_BAND_PULL
        initialize_pull();
#endif
        buckets_.resize(kBuckets);
        for (auto& b : buckets_) b.reserve(4096);
        // lane_mask_[o]: 0xffff for lanes that fall into the second destination block (16-lane paths)
        for (unsigned o = 0; o < 16; ++o)
            for (unsigned lane = 0; lane < 16; ++lane)
                lane_mask_[o][lane] = (o + lane >= 16) ? 0xffffU : 0;
    }

    [[nodiscard]] int width() const { return w_; }
    [[nodiscard]] int height() const { return h_; }
    [[nodiscard]] Path path() const { return path_; }
    [[nodiscard]] const char* path_name() const {
#if C100_BAND_PULL
        if (pull_ready_) return sweep512_ ? "sweep-delta-pull-avx512" : "sweep-delta-pull-avx2";
#endif
        if (algo_ == Algo::Sweep) return sweep512_ ? "sweep-avx512" : path_ == Path::Avx2 ? "sweep-avx2" : "sweep-sse2";
        return path_ == Path::Avx512 ? "avx512bw" : path_ == Path::Avx2 ? "avx2" : "sse2";
    }

    // Distances of hub `hub` on row dy (inside the search window): pointer to
    // the element of dx = -rx; 2*rx+1 valid target entries.
    [[nodiscard]] const std::uint16_t* row(unsigned hub, int dy) const {
        return dist_.data() + base(hub, dy + ry_ + my_) + kGuardX + mx_;
    }

    void solve(unsigned source_class) {
        if (algo_ == Algo::Sweep) {
#if C100_BAND_PULL
            if (pull_ready_) { solve_pull(source_class); return; }
#endif
            solve_sweep(source_class);
            return;
        }
        std::fill(dist_.begin(), dist_.end(), std::uint16_t(0xffffU));
        std::fill(pending_.begin(), pending_.end(), kNoKey);
        for (auto& b : buckets_) b.clear();
        const int ox = rx_ + mx_, oy = ry_ + my_;
        lowest_ = kBuckets;
        if (g_.hub_of_src[source_class] != 0xffffU) {
            seed(g_.hub_of_src[source_class], ox, oy, 0);
        } else {
            for (auto k = g_.edge_begin[source_class]; k < g_.edge_begin[source_class + 1]; ++k) {
                const auto& e = g_.edges[k];
                seed(e.hub, ox + e.dx, oy + e.dy, e.w);
            }
        }
        pops_ = 0;
        // Positive Arc delays guarantee that a relaxation never creates work
        // in a bucket below the one being drained.
        for (unsigned key = lowest_; key < kBuckets; ++key) {
            auto& bucket = buckets_[key];
            for (std::size_t i = 0; i < bucket.size(); ++i) {   // may grow while iterating
                const std::uint32_t unit = bucket[i];
                if (pending_[unit] != key) continue;
                pending_[unit] = kNoKey;
                if (path_ == Path::Avx512) relax_unit_avx512(unit);
                else if (path_ == Path::Avx2) relax_unit_avx2(unit);
                else relax_unit_sse2(unit);
                ++pops_;
            }
            bucket.clear();
        }
    }
    [[nodiscard]] std::uint64_t pops() const { return pops_; }

  private:
    static constexpr int kGuardX = 16, kGuardY = 12;
    static constexpr int kEast = 0, kWest = 1, kNorth = 2, kSouth = 3;
    static constexpr std::uint8_t kPendH = 1, kPendN = 2, kPendS = 4, kPendAll = 7;

#if C100_BAND_PULL
    static constexpr unsigned kPullInputs = 192;
    struct PullInput { const std::uint16_t* row; unsigned weight; };
    // A contracted hub has one incoming Net, so every edge entering it has
    // the same displacement. Noncanonical graphs retain the original solver.
    void initialize_pull() {
        if (algo_ != Algo::Sweep || path_ != Path::Avx2) return;
        bool supported = true;
        for (unsigned u = 0; u < g_.n_hub; ++u)
            for (const auto& e : edges_[u]) {
                auto& incoming = pull_incoming_[e.hub];
                if (incoming.empty()) { pull_dx_[e.hub] = e.dx; pull_dy_[e.hub] = e.dy; }
                else if (pull_dx_[e.hub] != e.dx || pull_dy_[e.hub] != e.dy) supported = false;
                if (incoming.size() >= kPullInputs) supported = false;
                pull_slots_[u].push_back(static_cast<std::uint16_t>(incoming.size()));
                incoming.push_back({static_cast<std::uint16_t>(u), e.w});
            }
        if (!supported) {
            for (auto& incoming : pull_incoming_) std::vector<CoreIn>().swap(incoming);
            for (auto& slots : pull_slots_) std::vector<std::uint16_t>().swap(slots);
            return;
        }
        for (unsigned rank = 0; rank < closure_order_.size(); ++rank)
            pull_rank_[closure_order_[rank]] = rank;
        // Outgoing edges by row offset: a row's dirty ranks are set once per group.
        for (unsigned u = 0; u < g_.n_hub; ++u) {
            std::vector<std::uint32_t> order(edges_[u].size());
            for (std::uint32_t i = 0; i < order.size(); ++i) order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return edges_[u][a].dy < edges_[u][b].dy; });
            for (const std::uint32_t i : order) {
                const auto& e = edges_[u][i];
                auto& groups = pull_out_[u];
                if (groups.empty() || groups.back().dy != e.dy)
                    groups.push_back({e.dy, static_cast<std::uint32_t>(pull_out_edges_.size()), static_cast<std::uint32_t>(pull_out_edges_.size()), {0, 0, 0}});
                const unsigned slot = pull_slots_[u][i], rank = pull_rank_[e.hub];
                groups.back().ranks[rank >> 6U] |= std::uint64_t(1) << (rank & 63U);
                pull_out_edges_.push_back({std::uint64_t(1) << (slot & 63U), e.hub, static_cast<std::uint16_t>(slot >> 6U)});
                groups.back().end = static_cast<std::uint32_t>(pull_out_edges_.size());
            }
        }
        pull_dirty_.resize(static_cast<std::size_t>(h_));
        pull_predecessor_dirty_.resize(std::size_t(h_) * g_.n_hub);
        pull_ready_ = true;
    }
    // Record exactly which incoming slot changed, as well as target readiness.
    // Duplicate notifications coalesce; self-dependencies use the same path.
    void notify_pull_successors(unsigned hub, int y) {
        for (const auto& group : pull_out_[hub]) {
            const int ty = y + group.dy;
            if (unsigned(ty) >= unsigned(h_)) continue;
            auto& dirty = pull_dirty_[unsigned(ty)];
            dirty[0] |= group.ranks[0];
            dirty[1] |= group.ranks[1];
            dirty[2] |= group.ranks[2];
            auto* predecessors = pull_predecessor_dirty_.data() + std::size_t(ty) * g_.n_hub;
            for (std::uint32_t k = group.begin; k < group.end; ++k) {
                const auto& out = pull_out_edges_[k];
                predecessors[out.hub][out.word] |= out.bit;
            }
        }
    }
    void solve_pull(unsigned source_class) {
        // Only active destinations are subsequently written. In particular,
        // horizontal guard columns stay INF and cannot become pull sources.
        std::fill(dist_.begin(), dist_.end(), std::uint16_t(0xffffU));
        for (auto& row : pull_dirty_) row.fill(0);
        for (auto& predecessors : pull_predecessor_dirty_) predecessors.fill(0);
        const int ox = rx_ + mx_, oy = ry_ + my_;
        const auto seed_cell = [&](unsigned hub, int x, int y, unsigned value) {
            auto* p = cell(hub, y, x);
            if (value < *p) {
                *p = static_cast<std::uint16_t>(value);
                notify_pull_successors(hub, y);
            }
        };
        if (g_.hub_of_src[source_class] != 0xffffU) {
            seed_cell(g_.hub_of_src[source_class], ox, oy, 0);
        } else {
            for (auto k = g_.edge_begin[source_class]; k < g_.edge_begin[source_class + 1]; ++k) {
                const auto& e = g_.edges[k];
                seed_cell(e.hub, ox + e.dx, oy + e.dy, e.w);
            }
        }
        pops_ = 0; // Pull path: complete destination-row reductions, not edge relaxations.
        for (bool work = true; work;) {
            work = false;
            for (int y = 0; y < h_; ++y) work |= pull_row(y);
            for (int y = h_ - 1; y >= 0; --y) work |= pull_row(y);
        }
    }
    bool pull_row(int y) {
        auto& dirty = pull_dirty_[unsigned(y)];
        bool work = false;
        while (dirty[0] | dirty[1] | dirty[2]) {
            // Visit increasing closure ranks in a pass. An earlier rank made
            // dirty again waits for the next pass, as in the original closure.
            for (unsigned word = 0; word < 3; ++word) {
                std::uint64_t remaining = ~std::uint64_t(0);
                while (const std::uint64_t bits = dirty[word] & remaining) {
                    const unsigned bit = static_cast<unsigned>(__builtin_ctzll(bits));
                    const unsigned rank = word * 64U + bit;
                    remaining = (~std::uint64_t(0) << bit) << 1U;
                    dirty[word] &= ~(std::uint64_t(1) << bit);
                    const unsigned hub = closure_order_[rank];
                    auto& predecessor_bits = pull_predecessor_dirty_[std::size_t(y) * g_.n_hub + hub];
                    const auto snapshot = predecessor_bits;
                    predecessor_bits.fill(0); // New self changes must survive as a fresh notification.
                    const int sy = y - pull_dy_[hub];
                    if (unsigned(sy) >= unsigned(h_)) continue;
                    std::array<PullInput, kPullInputs> active;
                    unsigned count = 0;
                    for (unsigned lane = 0; lane < 3; ++lane)
                        for (std::uint64_t slots = snapshot[lane]; slots; slots &= slots - 1U) {
                            const unsigned slot = lane * 64U + static_cast<unsigned>(__builtin_ctzll(slots));
                            const auto& e = pull_incoming_[hub][slot];
                            active[count++] = {cell(e.src, sy, -pull_dx_[hub]), e.w};
                        }
                    work = true;
                    ++pops_;
                    auto* destination = cell(hub, y, 0);
                    bool changed;
                    if (count == 1) {
                        changed = sweep512_ ? relax_row_avx512(active[0].row, destination, active[0].weight)
                                            : relax_row_avx2(active[0].row, destination, active[0].weight);
                    } else {
                        changed = sweep512_ ? pull_row_avx512(active.data(), count, destination)
                                            : pull_row_avx2(active.data(), count, destination);
                    }
                    if (changed) notify_pull_successors(hub, y);
                }
            }
        }
        return work;
    }
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    bool pull_row_avx2(const PullInput* active, unsigned count, std::uint16_t* dst) {
        const int width = 16 * blocks_;
        bool changed = false;
        int x = 0;
        for (; x + 64 <= width; x += 64) {
            const auto o0 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + x));
            const auto o1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + x + 16));
            const auto o2 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + x + 32));
            const auto o3 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + x + 48));
            auto b0 = o0, b1 = o1, b2 = o2, b3 = o3;
            for (unsigned i = 0; i < count; ++i) {
                const auto* src = active[i].row + x;
                const auto w = _mm256_set1_epi16(static_cast<short>(active[i].weight));
                b0 = _mm256_min_epu16(b0, _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src)), w));
                b1 = _mm256_min_epu16(b1, _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 16)), w));
                b2 = _mm256_min_epu16(b2, _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 32)), w));
                b3 = _mm256_min_epu16(b3, _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 48)), w));
            }
            const auto d0 = _mm256_or_si256(_mm256_xor_si256(b0, o0), _mm256_xor_si256(b1, o1));
            const auto d1 = _mm256_or_si256(_mm256_xor_si256(b2, o2), _mm256_xor_si256(b3, o3));
            const auto diff = _mm256_or_si256(d0, d1);
            if (_mm256_testz_si256(diff, diff)) continue;
            changed = true;
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x), b0);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x + 16), b1);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x + 32), b2);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x + 48), b3);
        }
        // The active width is a multiple of16. The frozen272-column profile
        // has one final16-lane vector; no load/store extends into a destination guard.
        for (; x < width; x += 16) {
            const auto old = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + x));
            auto best = old;
            for (unsigned i = 0; i < count; ++i) {
                const auto* src = active[i].row + x;
                best = _mm256_min_epu16(best, _mm256_adds_epu16(
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src)),
                    _mm256_set1_epi16(static_cast<short>(active[i].weight))));
            }
            const auto diff = _mm256_xor_si256(best, old);
            if (_mm256_testz_si256(diff, diff)) continue;
            changed = true;
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x), best);
        }
        return changed;
    }
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx512f,avx512bw,avx2")))
#endif
    bool pull_row_avx512(const PullInput* active, unsigned count, std::uint16_t* dst) {
        const int width = 16 * blocks_;
        bool changed = false;
        int x = 0;
        for (; x + 64 <= width; x += 64) {
            const auto o0 = _mm512_loadu_si512(reinterpret_cast<const void*>(dst + x));
            const auto o1 = _mm512_loadu_si512(reinterpret_cast<const void*>(dst + x + 32));
            auto b0 = o0, b1 = o1;
            for (unsigned i = 0; i < count; ++i) {
                const auto* src = active[i].row + x;
                const auto w = _mm512_set1_epi16(static_cast<short>(active[i].weight));
                b0 = _mm512_min_epu16(b0, _mm512_adds_epu16(_mm512_loadu_si512(reinterpret_cast<const void*>(src)), w));
                b1 = _mm512_min_epu16(b1, _mm512_adds_epu16(_mm512_loadu_si512(reinterpret_cast<const void*>(src + 32)), w));
            }
            if (!(_mm512_cmpneq_epu16_mask(b0, o0) | _mm512_cmpneq_epu16_mask(b1, o1))) continue;
            changed = true;
            _mm512_storeu_si512(reinterpret_cast<void*>(dst + x), b0);
            _mm512_storeu_si512(reinterpret_cast<void*>(dst + x + 32), b1);
        }
        for (; x + 32 <= width; x += 32) {
            const auto old = _mm512_loadu_si512(reinterpret_cast<const void*>(dst + x));
            auto best = old;
            for (unsigned i = 0; i < count; ++i) {
                const auto* src = active[i].row + x;
                best = _mm512_min_epu16(best, _mm512_adds_epu16(
                    _mm512_loadu_si512(reinterpret_cast<const void*>(src)),
                    _mm512_set1_epi16(static_cast<short>(active[i].weight))));
            }
            if (!_mm512_cmpneq_epu16_mask(best, old)) continue;
            changed = true;
            _mm512_storeu_si512(reinterpret_cast<void*>(dst + x), best);
        }
        if (x < width) {
            const auto old = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + x));
            auto best = old;
            for (unsigned i = 0; i < count; ++i) {
                const auto* src = active[i].row + x;
                best = _mm256_min_epu16(best, _mm256_adds_epu16(
                    _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src)),
                    _mm256_set1_epi16(static_cast<short>(active[i].weight))));
            }
            const auto diff = _mm256_xor_si256(best, old);
            if (!_mm256_testz_si256(diff, diff)) {
                changed = true;
                _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + x), best);
            }
        }
        return changed;
    }
#endif

    // ---- sweep generator (pops() counts row relaxations) ----
    void solve_sweep(unsigned source_class) {
        std::fill(dist_.begin(), dist_.end(), std::uint16_t(0xffffU));
        std::fill(flags_.begin(), flags_.end(), std::uint8_t(0));
        const int ox = rx_ + mx_, oy = ry_ + my_;
        const auto seed_cell = [&](unsigned hub, int x, int y, unsigned value) {
            auto* p = cell(hub, y, x);
            if (value < *p) {
                *p = static_cast<std::uint16_t>(value);
                pending(hub, y) = kPendAll;
            }
        };
        if (g_.hub_of_src[source_class] != 0xffffU) {
            seed_cell(g_.hub_of_src[source_class], ox, oy, 0);
        } else {
            for (auto k = g_.edge_begin[source_class]; k < g_.edge_begin[source_class + 1]; ++k) {
                const auto& e = g_.edges[k];
                seed_cell(e.hub, ox + e.dx, oy + e.dy, e.w);
            }
        }
        pops_ = 0;
        for (bool work = true; work;) {
            work = false;
            for (int y = 0; y < h_; ++y) work |= sweep_row(y, kNorth);
            for (int y = h_ - 1; y >= 0; --y) work |= sweep_row(y, kSouth);
        }
    }
    std::uint8_t& pending(unsigned hub, int y) { return flags_[std::size_t(y) * g_.n_hub + hub]; }
    bool relax_row(const std::uint16_t* src, std::uint16_t* dst, unsigned w) {
        ++pops_;
        if (sweep512_) return relax_row_avx512(src, dst, w);
        return path_ == Path::Avx2 ? relax_row_avx2(src, dst, w) : relax_row_sse2(src, dst, w);
    }
    // 32-lane variant: full 512-bit chunks plus one 256-bit chunk for an odd
    // block count; same lanes [0, 16*blocks) as the other paths.
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx512f,avx512bw,avx2")))
#endif
    bool relax_row_avx512(const std::uint16_t* src, std::uint16_t* dst, unsigned w) const {
        const __m512i wv = _mm512_set1_epi16(static_cast<short>(w));
        __mmask32 changed = 0;
        int b = 0;
        for (; b + 2 <= blocks_; b += 2) {
            const __m512i cand = _mm512_adds_epu16(_mm512_loadu_si512(reinterpret_cast<const void*>(src + 16 * b)), wv);
            const __m512i old = _mm512_loadu_si512(reinterpret_cast<const void*>(dst + 16 * b));
            const __m512i best = _mm512_min_epu16(old, cand);
            _mm512_storeu_si512(reinterpret_cast<void*>(dst + 16 * b), best);
            changed |= _mm512_cmpneq_epu16_mask(best, old);
        }
        bool any = changed != 0;
        if (b < blocks_) {
            const __m256i w2 = _mm256_set1_epi16(static_cast<short>(w));
            const __m256i cand = _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 16 * b)), w2);
            const __m256i old = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + 16 * b));
            const __m256i best = _mm256_min_epu16(old, cand);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + 16 * b), best);
            const __m256i diff = _mm256_xor_si256(best, old);
            any |= !_mm256_testz_si256(diff, diff);
        }
        return any;
    }
    // dst[x] = min(dst[x], src[x] + w) over the searched row (16*blocks lanes).
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    bool relax_row_avx2(const std::uint16_t* src, std::uint16_t* dst, unsigned w) const {
        const __m256i wv = _mm256_set1_epi16(static_cast<short>(w));
        __m256i changed = _mm256_setzero_si256();
        for (int b = 0; b < blocks_; ++b) {
            const __m256i cand =
                _mm256_adds_epu16(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + 16 * b)), wv);
            const __m256i old = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst + 16 * b));
            const __m256i best = _mm256_min_epu16(old, cand);
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + 16 * b), best);
            changed = _mm256_or_si256(changed, _mm256_xor_si256(best, old));
        }
        return !_mm256_testz_si256(changed, changed);
    }
    bool relax_row_sse2(const std::uint16_t* src, std::uint16_t* dst, unsigned w) const {
        const __m128i wv = _mm_set1_epi16(static_cast<short>(w));
        __m128i changed = _mm_setzero_si128();
        for (int k = 0; k < 2 * blocks_; ++k) {
            const __m128i cand = _mm_adds_epu16(_mm_loadu_si128(reinterpret_cast<const __m128i*>(src + 8 * k)), wv);
            const __m128i old = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + 8 * k));
            const __m128i best = _mm_sub_epi16(old, _mm_subs_epu16(old, cand));   // unsigned min with SSE2
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 8 * k), best);
            changed = _mm_or_si128(changed, _mm_xor_si128(best, old));
        }
        return _mm_movemask_epi8(_mm_cmpeq_epi8(changed, _mm_setzero_si128())) != 0xffff;
    }
    // One row of a sweep: close the horizontal edges (both directions) with a
    // hub worklist, then push this sweep's vertical family to the rows ahead.
    // Rows are relaxed over x in [0, 16*blocks); writes landing in the guard
    // columns are never read back as sources.
    bool sweep_row(int y, int vertical) {
        bool work = false;
        for (bool progress = true; progress;) {
            progress = false;
            for (const unsigned h : closure_order_) {
                if (!(pending(h, y) & kPendH)) continue;
                pending(h, y) = static_cast<std::uint8_t>(pending(h, y) & ~kPendH);
                progress = work = true;
                const std::uint16_t* src = cell(h, y, 0);
                for (int f = kEast; f <= kWest; ++f)
                    for (const auto& e : family_[f][h])
                        if (relax_row(src, cell(e.hub, y, e.dx), e.w)) pending(e.hub, y) = kPendAll;
            }
        }
        const std::uint8_t flag = vertical == kNorth ? kPendN : kPendS;
        for (unsigned h = 0; h < g_.n_hub; ++h) {
            if (!(pending(h, y) & flag)) continue;
            pending(h, y) = static_cast<std::uint8_t>(pending(h, y) & ~flag);
            work = true;
            const std::uint16_t* src = cell(h, y, 0);
            for (const auto& e : family_[vertical][h]) {
                const int ty = y + e.dy;
                if (unsigned(ty) >= unsigned(h_)) continue;
                if (relax_row(src, cell(e.hub, ty, 0), e.w)) pending(e.hub, ty) = kPendAll;
            }
        }
        return work;
    }

    static constexpr unsigned kShift = C100_BAND_SHIFT;   // bucket width 2^shift
    static constexpr unsigned kBuckets = (0x10000U >> kShift) + 1;
    static constexpr std::uint16_t kNoKey = 0xffffU;

    std::uint16_t* cell(unsigned hub, int y, int x) {
        return dist_.data() + base(hub, y) + kGuardX + x;
    }
    // Storage order: [row][hub][x] (C100_BAND_ROW_MAJOR, default) keeps the rows
    // a sweep step touches together; [hub][row][x] otherwise.
    [[nodiscard]] std::size_t base(unsigned hub, int y) const {
#if C100_BAND_ROW_MAJOR
        return (std::size_t(y + kGuardY) * g_.n_hub + hub) * stride_;
#else
        return plane_ * hub + std::size_t(y + kGuardY) * stride_;
#endif
    }
    void mark(unsigned hub, int y, int block, unsigned value) {
        const std::uint32_t unit = std::uint32_t((std::size_t(hub) * h_ + y) * blocks_ + block);
        const unsigned key = value >> kShift;
        if (key < pending_[unit]) {
            pending_[unit] = static_cast<std::uint16_t>(key);
            buckets_[key].push_back(unit);
        }
    }
    void seed(unsigned hub, int x, int y, unsigned value) {
        auto* p = cell(hub, y, x);
        if (value < *p) {
            *p = static_cast<std::uint16_t>(value);
            mark(hub, y, x >> lane_shift_, value);
            lowest_ = std::min(lowest_, value >> kShift);
        }
    }
    // Guard columns outside the searched window are written but never expanded.
    void mark_pair(unsigned hub, int ty, int first_block, unsigned v0, unsigned v1) {
        const int width_limit = blocks_ * lanes_;
        if (v0 != 0xffffU && first_block >= 0 && first_block * lanes_ < width_limit) mark(hub, ty, first_block, v0);
        if (v1 != 0xffffU && (first_block + 1) * lanes_ < width_limit) mark(hub, ty, first_block + 1, v1);
    }

#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx512f,avx512bw,avx2")))
#endif
    void relax_unit_avx512(std::uint32_t unit) {
        const int block = int(unit % blocks_);
        const std::uint32_t rest = unit / blocks_;
        const int y = int(rest % h_);
        const unsigned hub = rest / h_;
        const int x0 = block * 32;
        const __m512i src = _mm512_loadu_si512(reinterpret_cast<const void*>(cell(hub, y, x0)));
        const __m512i ones = _mm512_set1_epi32(-1);
        for (const auto& e : edges_[hub]) {
            const int ty = y + e.dy;
            if (unsigned(ty) >= unsigned(h_)) continue;
            const int tx = x0 + e.dx;
            auto* dst = cell(e.hub, ty, tx);
            const __m512i cand = _mm512_adds_epu16(src, _mm512_set1_epi16(static_cast<short>(e.w)));
            const __m512i old = _mm512_loadu_si512(reinterpret_cast<const void*>(dst));
            const __mmask32 better = _mm512_cmplt_epu16_mask(cand, old);
            if (!better) continue;
            _mm512_mask_storeu_epi16(dst, better, cand);
            // Destination lanes [0, 32-offset) lie in the first block.
            const unsigned offset = unsigned(tx) & 31U;
            const std::uint32_t first_lanes = offset ? ((1U << (32 - offset)) - 1U) : 0xffffffffU;
            const __m512i v_first = _mm512_mask_blend_epi16(better & first_lanes, ones, cand);
            const __m512i v_second = _mm512_mask_blend_epi16(better & ~first_lanes, ones, cand);
            const unsigned v0 = min_epu16_512(v_first), v1 = min_epu16_512(v_second);
            mark_pair(e.hub, ty, tx >> 5, v0, v1);
        }
    }
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx512f,avx512bw,avx2")))
#endif
    static unsigned min_epu16_512(__m512i v) {
        const __m256i m = _mm256_min_epu16(_mm512_castsi512_si256(v), _mm512_extracti64x4_epi64(v, 1));
        const __m128i n = _mm_min_epu16(_mm256_castsi256_si128(m), _mm256_extracti128_si256(m, 1));
        return unsigned(_mm_extract_epi16(_mm_minpos_epu16(n), 0));
    }

#if defined(__GNUC__) || defined(__clang__)
    __attribute__((target("avx2")))
#endif
    void relax_unit_avx2(std::uint32_t unit) {
        const int block = int(unit % blocks_);
        const std::uint32_t rest = unit / blocks_;
        const int y = int(rest % h_);
        const unsigned hub = rest / h_;
        const int x0 = block * 16;
        const __m256i src = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(cell(hub, y, x0)));
        const __m256i ones = _mm256_set1_epi32(-1);
        for (const auto& e : edges_[hub]) {
            const int ty = y + e.dy;
            if (unsigned(ty) >= unsigned(h_)) continue;
            const int tx = x0 + e.dx;
            auto* dst = cell(e.hub, ty, tx);
            const __m256i cand = _mm256_adds_epu16(src, _mm256_set1_epi16(static_cast<short>(e.w)));
            const __m256i old = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dst));
            const __m256i best = _mm256_min_epu16(old, cand);
            const __m256i same = _mm256_cmpeq_epi16(best, old);
            if (_mm256_testc_si256(same, ones)) continue;
            _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst), best);
            // Smallest improved value per destination block; unchanged lanes read as 0xffff.
            const __m256i improved = _mm256_or_si256(best, same);
            const unsigned offset = unsigned(tx) & 15U;
            const __m256i second = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(lane_mask_[offset]));
            const __m256i in_first = _mm256_or_si256(improved, second);
            const __m256i in_second = _mm256_or_si256(improved, _mm256_xor_si256(second, ones));
            const __m128i m0 = _mm_min_epu16(_mm256_castsi256_si128(in_first), _mm256_extracti128_si256(in_first, 1));
            const __m128i m1 = _mm_min_epu16(_mm256_castsi256_si128(in_second), _mm256_extracti128_si256(in_second, 1));
            mark_pair(e.hub, ty, tx >> 4, unsigned(_mm_extract_epi16(_mm_minpos_epu16(m0), 0)),
                      unsigned(_mm_extract_epi16(_mm_minpos_epu16(m1), 0)));
        }
    }

    // Baseline x86-64 path (SSE2 only); numerically identical to the other paths.
    void relax_unit_sse2(std::uint32_t unit) {
        const int block = int(unit % blocks_);
        const std::uint32_t rest = unit / blocks_;
        const int y = int(rest % h_);
        const unsigned hub = rest / h_;
        const int x0 = block * 16;
        const __m128i lo_src = _mm_loadu_si128(reinterpret_cast<const __m128i*>(cell(hub, y, x0)));
        const __m128i hi_src = _mm_loadu_si128(reinterpret_cast<const __m128i*>(cell(hub, y, x0 + 8)));
        for (const auto& e : edges_[hub]) {
            const int ty = y + e.dy;
            if (unsigned(ty) >= unsigned(h_)) continue;
            const int tx = x0 + e.dx;
            auto* dst = cell(e.hub, ty, tx);
            const __m128i w = _mm_set1_epi16(static_cast<short>(e.w));
            const __m128i c0 = _mm_adds_epu16(lo_src, w), c1 = _mm_adds_epu16(hi_src, w);
            const __m128i d0 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst));
            const __m128i d1 = _mm_loadu_si128(reinterpret_cast<const __m128i*>(dst + 8));
            // unsigned 16-bit minimum with SSE2 only: a - saturating_sub(a, b)
            const __m128i m0 = _mm_sub_epi16(d0, _mm_subs_epu16(d0, c0));
            const __m128i m1 = _mm_sub_epi16(d1, _mm_subs_epu16(d1, c1));
            const unsigned unchanged = unsigned(_mm_movemask_epi8(_mm_cmpeq_epi16(m0, d0))) |
                                       (unsigned(_mm_movemask_epi8(_mm_cmpeq_epi16(m1, d1))) << 16);
            if (unchanged == 0xffffffffU) continue;
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst), m0);
            _mm_storeu_si128(reinterpret_cast<__m128i*>(dst + 8), m1);
            alignas(16) std::uint16_t values[16];
            _mm_store_si128(reinterpret_cast<__m128i*>(values), m0);
            _mm_store_si128(reinterpret_cast<__m128i*>(values + 8), m1);
            unsigned best[2] = {0xffffU, 0xffffU};
            const int first_block = tx >> 4;
            unsigned improved = ~unchanged;
            while (improved) {
                const unsigned lane = static_cast<unsigned>(__builtin_ctz(improved)) >> 1;
                improved &= ~(3U << (lane * 2));
                const int bx = ((tx + int(lane)) >> 4) - first_block;
                best[bx] = std::min(best[bx], unsigned(values[lane]));
            }
            mark_pair(e.hub, ty, first_block, best[0], best[1]);
        }
    }

    const CoreGraph& g_;
    int rx_, ry_, mx_, my_, w_ = 0, h_ = 0, blocks_ = 0, stride_ = 0, rows_ = 0;
    int lanes_ = 16, lane_shift_ = 4;
    Path path_ = Path::Sse2;
    Algo algo_ = Algo::Sweep;
    bool sweep512_ = false;
    std::size_t plane_ = 0;
    unsigned lowest_ = 0;
    std::uint64_t pops_ = 0;
    std::vector<std::uint16_t> dist_;
    std::vector<std::uint16_t> pending_;
    std::vector<std::vector<CoreEdge>> edges_;
    std::vector<std::vector<CoreEdge>> family_[4];
    std::vector<std::uint8_t> flags_;
    std::vector<unsigned> closure_order_;
    std::vector<std::vector<std::uint32_t>> buckets_;
#if C100_BAND_PULL
    bool pull_ready_ = false;
    std::array<std::vector<CoreIn>, 160> pull_incoming_;
    std::array<std::vector<std::uint16_t>, 160> pull_slots_; // Per outgoing edge: its incoming-slot index.
    std::array<std::int16_t, 160> pull_dx_{}, pull_dy_{};
    std::array<unsigned, 160> pull_rank_{};
    struct PullOutGroup { std::int16_t dy; std::uint32_t begin, end; std::array<std::uint64_t, 3> ranks; };
    struct PullOutEdge { std::uint64_t bit; std::uint16_t hub, word; };
    std::array<std::vector<PullOutGroup>, 160> pull_out_;
    std::vector<PullOutEdge> pull_out_edges_;
    std::vector<std::array<std::uint64_t, 3>> pull_dirty_;
    std::vector<std::array<std::uint64_t, 3>> pull_predecessor_dirty_; // [row][destination hub]
#endif
    alignas(32) std::uint16_t lane_mask_[16][16];
};

}  // namespace c100
