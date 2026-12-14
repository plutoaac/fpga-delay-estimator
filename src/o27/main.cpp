#include "c100_narrow_mul.hpp"
#include "c100_env_probe.hpp"
#include "c100_header.hpp"
#ifdef P32_KERNEL
#ifdef C100_CORE
// 100 MB package: exact start-up band + fitted far growth instead of the
// 1.56 GB nominal/tail model.  Same kernel interface.
#include "c100_kernel.hpp"
#include "c100_dispatch.hpp"
#else
#include "p32_kernel.hpp"
#endif
#endif
#include "direct_pc2_bias_data.hpp"
#include "fast_model.hpp"
#include "geometric_fallback_model.hpp"
#include "near_upper_cap.hpp"
#include "pango_graph.hpp"
#include "periodic_core_oracle.hpp"
#include "supervised_residual.hpp"
#include "traditional_minplus.hpp"
#include "traditional_profile.hpp"
// BEGIN R212_BATCH_COMPUTE_CPU_PROBE_V1
#include "batch_compute_cpu_probe.hpp"
// END R212_BATCH_COMPUTE_CPU_PROBE_V1
#include "p43_clock.hpp"
#include "c100_buffered_writeback.hpp"
#if defined(C100_CORE)
#include "c100_direct_io.hpp"
#endif
#ifdef P49_DECIMAL_LUT
#include "p49_decimal_lut.hpp"
#endif
#ifdef P43_FAST_ENDPOINT
#include "p43_endpoint.hpp"
#endif

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(P38_FLAT_KERNEL_QUEUE) && !defined(P32_KERNEL)
#error "P38_FLAT_KERNEL_QUEUE requires P32_KERNEL"
#endif

#ifndef P17_MINPLUS_TOP_K
#define P17_MINPLUS_TOP_K 8
#endif
#ifndef P17_PRIMARY_TWO_ONLY
#define P17_PRIMARY_TWO_ONLY 0
#endif

#ifndef P18_BLOCK_INPUT
#define P18_BLOCK_INPUT 0
#endif
#ifndef P18_COLD_QUERY
#define P18_COLD_QUERY 0
#endif
#if P18_BLOCK_INPUT
#include "p18_block_line_reader.hpp"
#endif

namespace {

enum class DirectPc2BiasMode : std::uint8_t {
    Off = 0,
    Full,
};

struct Options {
    pango::NearUpperMode near_upper_mode = pango::NearUpperMode::Two;
    std::filesystem::path input;
    std::filesystem::path output;
    std::filesystem::path arch;
    std::filesystem::path model;
    std::filesystem::path profile;
    std::filesystem::path profile_overlay;
    std::filesystem::path residual_model;
    std::filesystem::path periodic_core_oracle;
#ifdef C100_CORE
    // Self-contained package defaults: the frozen P49 production run options.
    std::string periodic_core_mode = "off";
    std::string mode = "traditional";
#else
    std::string periodic_core_mode = "auto";
    std::string mode = "auto";
#endif
    std::string fusion_rule = "default";
    std::size_t batch_size = 4096;
    // A bounded locality window is useful for hidden, low-reuse streams.  It
    // changes only evaluation order; zero explicitly selects streaming mode.
    // The direct PC2 build is a lazy two-level pipeline: a small ring serves
    // the common one/two-lookup path, while only misses touch Profile/min-plus.
#ifndef C100_SORT_BATCH_SIZE
#define C100_SORT_BATCH_SIZE 1024
#endif
    std::size_t sort_batch_size = C100_SORT_BATCH_SIZE;
    std::size_t periodic_core_min_distance = 96;
    // Below the direct-return threshold, reuse PC2 only as the route side of
    // the original Profile fusion before paying for full top-8 min-plus.
    std::size_t periodic_fusion_min_distance = 40;
    // Selected by a same-binary far-5M sweep. Zero remains available for
    // diagnostics and exact A/B comparisons.
    std::size_t periodic_core_prefetch_distance = 64;
    // Aggressive score/time Pareto build: PC2/shifted hits bypass Profile.
    // The high-accuracy release remains on the separate safe branch.
    bool periodic_core_direct = true;
    // Two tiny architecture-exact tables correct the systematic PC2 anchor
    // and slope bias without restoring Profile/min-plus work.
#ifdef C100_CORE
    DirectPc2BiasMode direct_pc2_bias = DirectPc2BiasMode::Off;
#else
    DirectPc2BiasMode direct_pc2_bias = DirectPc2BiasMode::Full;
#endif
    bool quiet = false;
    bool timing_breakdown = false;
};

struct Query {
    std::string from_text;
    std::string to_text;
    std::uint32_t source = pango::kInvalidNode;
    std::uint32_t target = pango::kInvalidNode;
    std::uint32_t delay = pango::kInfiniteDelay;
};

struct Statistics {
    std::uint64_t queries = 0;
    std::uint64_t batches = 0;
    std::uint64_t source_searches = 0;
    std::uint64_t multi_target_source_searches = 0;
    std::size_t maximum_targets_per_source = 0;
};

#ifdef P14_INPUT_PROFILE
#ifndef P14_SAMPLE_LOG2
#define P14_SAMPLE_LOG2 6
#endif
// Diagnostic wall-clock latency samples, NOT per-phase CPU attribution.
// Hash sampling avoids locking onto one of the four stratified row categories.
struct P14InputProfile {
    using Clock=std::chrono::steady_clock;
    std::array<std::uint64_t,6> ns{}, counts{};
    std::uint64_t rows=0,samples=0,clock_pair_ns=0;
    bool active=false;
    Clock::time_point mark{};
    P14InputProfile() {
        for(int i=0;i<10000;++i) {
            const auto a=Clock::now();const auto b=Clock::now();
            clock_pair_ns+=std::chrono::duration_cast<std::chrono::nanoseconds>(b-a).count();
        }
    }
    void begin(std::uint64_t row) {
        auto key=row+0x9e3779b97f4a7c15ULL;
        key=(key^(key>>30U))*0xbf58476d1ce4e5b9ULL;
        key=(key^(key>>27U))*0x94d049bb133111ebULL;key^=key>>31U;
        active=(key&((std::uint64_t{1}<<P14_SAMPLE_LOG2)-1U))==0;
        if(active)mark=Clock::now();
    }
    void step(std::size_t phase) {
        if(!active)return;
        const auto now=Clock::now();
        ns[phase]+=std::chrono::duration_cast<std::chrono::nanoseconds>(now-mark).count();
        ++counts[phase];mark=now;
    }
    void report(std::ostream& out) const {
        constexpr std::array<const char*,6> names={"read","csv_arena","endpoint","features","pc2_prepare","enqueue"};
        out<<"p14_input rows="<<rows<<" samples="<<samples<<" divisor="<<(1U<<P14_SAMPLE_LOG2)
           <<" clock_pair_mean_ns="<<static_cast<double>(clock_pair_ns)/10000.0;
        for(std::size_t i=0;i<names.size();++i)out<<' '<<names[i]<<"_ns="<<ns[i]<<' '<<names[i]<<"_count="<<counts[i];
        out<<'\n';
    }
};
#endif

// Build query-local features once.  Profile, min-plus and the fallback path
// all consume this same structure, so evaluation never repeats endpoint,
// coordinate or first-Net resolution work.
pango::PreparedQuery prepare_query(const pango::Architecture& architecture,
                                   std::uint32_t source,
                                   std::uint32_t target) {
    pango::PreparedQuery query;
    query.source = source;
    query.target = target;
    query.source_port = architecture.port_from_node(source);
    query.target_port = architecture.port_from_node(target);
    std::tie(query.source_x, query.source_y) = architecture.coordinates(source);
    std::tie(query.target_x, query.target_y) = architecture.coordinates(target);
    if (architecture.search_state_index(source) == pango::kInvalidNode) {
        const std::size_t cell = architecture.cell_from_node(source);
        const pango::NetRule* rule = architecture.net_from(query.source_port);
        if (rule == nullptr) {
            query.source_net_reachable = false;
        } else {
            const std::uint32_t destination =
                architecture.net_destination(cell, rule->slot);
            if (destination == pango::kInvalidNode) {
                query.source_net_reachable = false;
            } else {
                std::tie(query.source_x, query.source_y) =
                    architecture.coordinates(destination);
                query.initial_delay = architecture.net_delay(cell, rule->slot);
            }
        }
    }
    query.dx = query.target_x - query.source_x;
    query.dy = query.target_y - query.source_y;
    query.line_delay = architecture.line_crossing_delay(
        query.source_x, query.source_y,
        query.target_x, query.target_y);
    return query;
}

#ifdef P13_ENDPOINT_FACTS
pango::PreparedQuery prepare_query(const pango::Architecture& architecture,
                                  const pango::EndpointFacts& source,
                                  const pango::EndpointFacts& target) {
    pango::PreparedQuery query;
    query.source = source.node;
    query.target = target.node;
    query.source_port = source.port;
    query.target_port = target.port;
    query.source_x = source.x;
    query.source_y = source.y;
    query.target_x = target.x;
    query.target_y = target.y;
    if (!architecture.is_search_state_port(source.port)) {
#ifdef P42_NODE_NET_FACTS
        const auto net=architecture.first_endpoint_net_facts(source);
        if(!net.reachable)query.source_net_reachable=false;
        else {
            query.source_x=net.x;query.source_y=net.y;
            query.initial_delay=net.delay;
        }
#else
        const pango::NetRule* rule = architecture.net_from(source.port);
        if (rule == nullptr) {
            query.source_net_reachable = false;
        } else {
#ifdef P14_PACKED_NET
            const auto net=architecture.net_facts(source.cell,rule->slot);
            if(!net.reachable)query.source_net_reachable=false;
            else {
                query.source_x=net.x;query.source_y=net.y;
                query.initial_delay=net.delay;
            }
#else
            const std::uint32_t destination =
                architecture.net_destination(source.cell, rule->slot);
            if (destination == pango::kInvalidNode) {
                query.source_net_reachable = false;
            } else {
                // Use the real Net destination, including gap/boundary
                // semantics. Never infer it from the geometric displacement.
                std::tie(query.source_x, query.source_y) =
                    architecture.coordinates(destination);
                query.initial_delay = architecture.net_delay(source.cell, rule->slot);
            }
#endif
        }
#endif
    }
    query.dx = query.target_x - query.source_x;
    query.dy = query.target_y - query.source_y;
    query.line_delay = architecture.line_crossing_delay(
        query.source_x, query.source_y, query.target_x, query.target_y);
#ifdef P13_VERIFY_INPUT_FACTS
    const auto reference = prepare_query(architecture, source.node, target.node);
    const auto fields = [](const pango::PreparedQuery& q) {
        return std::make_tuple(q.source,q.target,q.source_port,q.target_port,
            q.source_x,q.source_y,q.target_x,q.target_y,q.dx,q.dy,
            q.initial_delay,q.line_delay,q.minplus_source_class,
            q.minplus_target_class,q.source_net_reachable);
    };
    if (fields(query) != fields(reference)) {
        throw std::runtime_error("P13 endpoint facts changed PreparedQuery");
    }
#endif
    return query;
}
#endif

constexpr std::int32_t scale_near_geometric_q12(std::int32_t value) {
    // Frozen Python exporter uses the same explicit rational and symmetric
    // half-away-from-zero rule. Keep fixtures on both sides of zero so a
    // future refactor cannot silently switch to bankers rounding.
    return value >= 0 ? (value * 17 + 10) / 20
                      : -((-value * 17 + 10) / 20);
}

static_assert(scale_near_geometric_q12(-30) == -26);
static_assert(scale_near_geometric_q12(-10) == -9);
static_assert(scale_near_geometric_q12(-1) == -1);
static_assert(scale_near_geometric_q12(0) == 0);
static_assert(scale_near_geometric_q12(1) == 1);
static_assert(scale_near_geometric_q12(10) == 9);
static_assert(scale_near_geometric_q12(30) == 26);

std::uint32_t correct_geometric_fallback(
        const pango::PreparedQuery& query, std::uint32_t base) {
    // This is reached only after Profile, primary min-plus, and relaxed
    // min-plus have all failed. Other requests pay no model cost.
    const auto absolute = [](int value) -> std::uint32_t {
        const std::int64_t wide = value;
        return static_cast<std::uint32_t>(wide < 0 ? -wide : wide);
    };
    const std::size_t absolute_x =
        std::min<std::size_t>(absolute(query.dx), 119U);
    const std::size_t absolute_y_band =
        std::min<std::size_t>(absolute(query.dy) / 4U, 137U);
    const std::size_t target_port =
        std::min<std::size_t>(query.target_port, 495U);
    const std::size_t distance =
        std::max<std::size_t>(absolute(query.dx), absolute(query.dy));
    if (distance >= 40U) return base;
    // The frozen feature dump skipped PC2 below distance 40 and therefore
    // recorded quadrant zero there. Reproduce that training contract.
    const std::size_t quadrant = 0U;
    std::int32_t qvalue =
        pango::fallback_residual::kTargetPort[target_port] +
        pango::fallback_residual::kAbsDx[absolute_x] +
        pango::fallback_residual::kAbsDyBand4[absolute_y_band] +
        pango::fallback_residual::kQuadrant[quadrant];
    // Selected scale 0.85 == 17/20, using symmetric integer rounding.
    qvalue = scale_near_geometric_q12(qvalue);
    const std::int64_t product = static_cast<std::int64_t>(base) * qvalue;
    const std::int64_t magnitude =
        (std::abs(product) + pango::fallback_residual::kQScale / 2) /
        pango::fallback_residual::kQScale;
    const std::int64_t corrected = static_cast<std::int64_t>(base) +
        (product < 0 ? -magnitude : magnitude);
    return corrected <= 0 ? 0U
         : corrected >= pango::kInfiniteDelay ? pango::kInfiniteDelay - 1U
         : static_cast<std::uint32_t>(corrected);
}

enum class OracleLayer : std::uint8_t {
    PeriodicSafe = 0,
    Top,
    Bottom,
    Left,
    PeriodicBlock,
    LineGap,
    ArrayBoundary,
    Pango5Fallback,
    Count
};

constexpr std::array<const char*, static_cast<std::size_t>(OracleLayer::Count)>
    kOracleLayerNames{
        "periodic_safe", "top", "bottom", "left", "periodic_block",
        "line_gap", "array_boundary", "pango5_fallback"};

OracleLayer classify_oracle_layer(const pango::Architecture& architecture,
                                  const pango::PreparedQuery& query) {
    const int sx = query.source_x;
    const int sy = query.source_y;
    const int tx = query.target_x;
    const int ty = query.target_y;
    if (sy >= 100 && sy < 400 && ty >= 100 && ty < 400 &&
        architecture.periodic_query_equivalent(sx, sy, tx, ty)) {
        return OracleLayer::PeriodicSafe;
    }
    if (sy < 100 || ty < 100) return OracleLayer::Top;
    if (sy >= 500 || ty >= 500) return OracleLayer::Bottom;
    if ((sx >= 76 && sx < 90) || (tx >= 76 && tx < 90)) {
        return OracleLayer::PeriodicBlock;
    }
    if (sx < 16 || tx < 16) return OracleLayer::Left;
    if (architecture.crosses_line_gap(sx, sy, tx, ty)) {
        return OracleLayer::LineGap;
    }
    if (sx == 0 || tx == 0 || sy == 0 || ty == 0 ||
        sx + 1 == static_cast<int>(architecture.width()) ||
        tx + 1 == static_cast<int>(architecture.width()) ||
        sy + 1 == static_cast<int>(architecture.height()) ||
        ty + 1 == static_cast<int>(architecture.height())) {
        return OracleLayer::ArrayBoundary;
    }
    return OracleLayer::Pango5Fallback;
}

struct PendingTraditionalQuery {
    static constexpr std::uint32_t kNoWork =
        std::numeric_limits<std::uint32_t>::max();

    pango::PreparedQuery prepared;
    pango::PeriodicCoreOracle::PreparedLookup primary_periodic;
#if !P18_COLD_QUERY
    pango::PeriodicCoreOracle::PreparedLookup shifted_periodic;
    std::uint32_t shifted_additive = 0;
#endif
    std::uint32_t periodic_fusion_delay = pango::kInfiniteDelay;
    std::uint32_t delay = pango::kInfiniteDelay;
    std::uint32_t raw_offset = 0;
#ifdef P15_TRACE
    std::uint32_t trace_profile = pango::kInfiniteDelay;
    std::uint32_t trace_minplus = pango::kInfiniteDelay;
    std::uint32_t trace_precap = pango::kInfiniteDelay;
    bool trace_computed = false, trace_missing = false;
#endif
    std::uint32_t raw_length = 0;
    std::uint32_t next_work = kNoWork;
    bool periodic_eligible = false;
    bool periodic_fusion_eligible = false;
    bool p32_kernel_done = false;
#ifdef P38_FLAT_KERNEL_QUEUE
    bool p32_kernel_evaluated = false;
#endif
#ifdef P32_KERNEL
    pango::P32Kernel::PreparedAccess p32_work;
#endif
};

#if P18_COLD_QUERY
// Only primary misses construct these fields. No additional index or pointer
// is added to PendingTraditionalQuery, and traversal remains source-major.
struct P18ShiftedWork {
    std::uint32_t pending_index = 0;
    pango::PeriodicCoreOracle::PreparedLookup shifted_periodic;
    std::uint32_t shifted_additive = 0;
};
#endif

// The output goes straight to its own name: no other file is on disk while the program runs.
class OutputFile {
  public:
    explicit OutputFile(const std::filesystem::path& path)
        : path_(path) {
#if C100_BUFFERED_WRITEBACK
        if (!writeback_buffer_.open(path_)) {
#else
        stream_.open(path_, std::ios::binary | std::ios::trunc);
        if (!stream_) {
#endif
            throw std::runtime_error(
                "cannot open output CSV: " +
                path_.string());
        }
    }

    ~OutputFile() {
        if (committed_) return;
#if C100_BUFFERED_WRITEBACK
        if (writeback_buffer_.sync_error())
            std::cerr<<"[buffered-writeback-error] fdatasync_errno="<<writeback_buffer_.sync_error()<<'\n';
        if (writeback_buffer_.is_open())writeback_buffer_.close();
#else
        if (stream_.is_open()) stream_.close();
#endif
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }

    OutputFile(const OutputFile&) = delete;
    OutputFile& operator=(const OutputFile&) = delete;

    std::ostream& stream() { return stream_; }
    const std::filesystem::path& path() const { return path_; }
#if C100_BUFFERED_WRITEBACK
    void presize(std::uint64_t bytes) { writeback_buffer_.presize(bytes); }
#endif

    void commit() {
        stream_.flush();
        if (!stream_) {
            throw std::runtime_error("failed while writing output CSV");
        }
#if C100_BUFFERED_WRITEBACK
        // Preserve the original ofstream::close fail-state.
        if (!writeback_buffer_.close())stream_.setstate(std::ios::failbit);
#else
        stream_.close();
#endif
        committed_ = true;
#if C100_BUFFERED_WRITEBACK
        std::cerr<<"[buffered-writeback] enabled=1 window_bytes="<<pango::buffered_writeback::Buffer::kWindow
                 <<" buffered_bytes="<<writeback_buffer_.total_bytes()<<" fdatasync_calls="<<writeback_buffer_.checkpoints()
                 <<" final_unsynced_bytes="<<writeback_buffer_.pending_bytes()<<" max_window_bytes="<<writeback_buffer_.max_pending_bytes()
                 <<" owned_fd_only=1 buffered_io=1 global_cache_changes=0 periodic_sync="<<unsigned(writeback_buffer_.periodic_sync())<<"\n";
#endif
    }

  private:
    std::filesystem::path path_;
#if C100_BUFFERED_WRITEBACK
    pango::buffered_writeback::Buffer writeback_buffer_;
    std::ostream stream_{&writeback_buffer_};
#else
    std::ofstream stream_;
#endif
    bool committed_ = false;
};

void print_usage(std::ostream& stream, const char* program) {
    stream << "Usage: " << program
           << " -in delay_estimate_request.csv -out delay_estimate_result.csv\n"
              "       [--mode auto|fast|traditional|exact] [--arch DIR]\n"
              "       [--model FILE] [--profile FILE] [--profile-overlay FILE]\n"
              "       [--residual-model FILE]\n"
              "       [--periodic-core-oracle FILE] [--periodic-core-mode off|auto|hidden]\n"
              "       [--periodic-core-min-distance N]\n"
              "       [--periodic-fusion-min-distance N]\n"
              "       [--periodic-core-prefetch-distance N]  (sorted path only)\n"
              "       [--periodic-core-direct|--periodic-core-fusion]\n"
              "       [--direct-pc2-bias-mode off|full]\n"
              "       [--near-upper-cap-mode off|slow|bounded|two]\n"
              "       [--fusion-rule default|minplus|uncovered-minplus|one-corner|nonpublic-one-corner-long]\n"
              "       [--batch-size N] [--cache-slots 0] [--replay-cache-slots 0] [--sort-batch-size N] [--quiet]\n"
              "       [--timing-breakdown]\n";
}

std::size_t parse_size(const std::string& text, const std::string& option) {
    std::size_t consumed = 0;
    const unsigned long long value = std::stoull(text, &consumed);
    if (consumed != text.size() || value > std::numeric_limits<std::size_t>::max()) {
        throw std::runtime_error("invalid value for " + option + ": " + text);
    }
    return static_cast<std::size_t>(value);
}

Options parse_options(int argc, char** argv) {
    Options options;
    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        auto require_value = [&](const std::string& name) -> std::string {
            if (index + 1 >= argc) {
                throw std::runtime_error("missing value for " + name);
            }
            return argv[++index];
        };
        if (argument == "-in") {
            options.input = require_value(argument);
        } else if (argument == "-out") {
            options.output = require_value(argument);
        } else if (argument == "--arch") {
            options.arch = require_value(argument);
        } else if (argument == "--model") {
            options.model = require_value(argument);
        } else if (argument == "--profile") {
            options.profile = require_value(argument);
        } else if (argument == "--profile-overlay") {
            options.profile_overlay = require_value(argument);
        } else if (argument == "--residual-model") {
            options.residual_model = require_value(argument);
        } else if (argument == "--periodic-core-oracle") {
            options.periodic_core_oracle = require_value(argument);
        } else if (argument == "--periodic-core-mode") {
            options.periodic_core_mode = require_value(argument);
        } else if (argument == "--periodic-core-min-distance") {
            options.periodic_core_min_distance =
                parse_size(require_value(argument), argument);
        } else if (argument == "--periodic-fusion-min-distance") {
            options.periodic_fusion_min_distance =
                parse_size(require_value(argument), argument);
        } else if (argument == "--periodic-core-prefetch-distance") {
            options.periodic_core_prefetch_distance =
                parse_size(require_value(argument), argument);
        } else if (argument == "--periodic-core-direct") {
            options.periodic_core_direct = true;
        } else if (argument == "--periodic-core-fusion") {
            options.periodic_core_direct = false;
        } else if (argument == "--direct-pc2-bias-mode") {
            const std::string mode = require_value(argument);
            if (mode == "off") {
                options.direct_pc2_bias = DirectPc2BiasMode::Off;
            } else if (mode == "full") {
                options.direct_pc2_bias = DirectPc2BiasMode::Full;
            } else {
                throw std::runtime_error(
                    "--direct-pc2-bias-mode must be off or full");
            }
        } else if (argument == "--near-upper-cap-mode") {
            const std::string mode = require_value(argument);
            if (mode == "off") options.near_upper_mode = pango::NearUpperMode::Off;
            else if (mode == "slow") options.near_upper_mode = pango::NearUpperMode::Slow;
            else if (mode == "cached") throw std::runtime_error("--near-upper-cap-mode cached has been removed: request-result memoization is unavailable");
            else if (mode == "bounded") options.near_upper_mode = pango::NearUpperMode::Bounded;
            else if (mode == "two") options.near_upper_mode = pango::NearUpperMode::Two;
            else throw std::runtime_error("--near-upper-cap-mode must be off, slow, bounded or two");
        } else if (argument == "--fusion-rule") {
            options.fusion_rule = require_value(argument);
        } else if (argument == "--mode") {
            options.mode = require_value(argument);
        } else if (argument == "--batch-size") {
            options.batch_size = parse_size(require_value(argument), argument);
        } else if (argument == "--cache-slots") {
            if (parse_size(require_value(argument), argument) != 0)
                throw std::runtime_error("--cache-slots accepts only 0: point-pair answer caching has been removed");
        } else if (argument == "--replay-cache-slots") {
            if (parse_size(require_value(argument), argument) != 0)
                throw std::runtime_error("--replay-cache-slots accepts only 0: point-pair answer caching has been removed");
        } else if (argument == "--sort-batch-size") {
            options.sort_batch_size = parse_size(require_value(argument), argument);
        } else if (argument == "--quiet") {
            options.quiet = true;
        } else if (argument == "--timing-breakdown") {
            options.timing_breakdown = true;
        } else if (argument == "-h" || argument == "--help") {
            print_usage(std::cout, argv[0]);
            std::exit(0);
        } else {
            throw std::runtime_error("unknown argument: " + argument);
        }
    }
    if (options.input.empty() || options.output.empty()) {
        throw std::runtime_error("both -in and -out are required");
    }
    {
        // Opening the output empties it, so it must not be the input.
        std::error_code same_error;
        if (std::filesystem::equivalent(options.input, options.output, same_error)) {
            throw std::runtime_error("input and output are the same file");
        }
    }
    if (options.batch_size == 0) {
        throw std::runtime_error("--batch-size must be positive");
    }
    if (options.mode != "auto" && options.mode != "fast" &&
        options.mode != "traditional" && options.mode != "exact") {
        throw std::runtime_error(
            "--mode must be auto, fast, traditional, or exact");
    }
    if (options.fusion_rule != "default" && options.fusion_rule != "minplus" &&
        options.fusion_rule != "uncovered-minplus" &&
        options.fusion_rule != "one-corner" &&
        options.fusion_rule != "nonpublic-one-corner-long") {
        throw std::runtime_error(
            "--fusion-rule must be default, minplus, uncovered-minplus, one-corner, or nonpublic-one-corner-long");
    }
    if (options.periodic_core_mode != "off" &&
        options.periodic_core_mode != "auto" &&
        options.periodic_core_mode != "hidden") {
        throw std::runtime_error(
            "--periodic-core-mode must be off, auto, or hidden");
    }
    if (!options.profile_overlay.empty() &&
        !std::filesystem::is_regular_file(options.profile_overlay)) {
        throw std::runtime_error("--profile-overlay is not a regular file: " +
                                 options.profile_overlay.string());
    }
    return options;
}

bool looks_like_arch_directory(const std::filesystem::path& path) {
    static const std::vector<std::string> required = {
        "SRB_Inst.json", "SRB_Port.json", "SRB_Arc.json", "SRB_Net.json", "SRB_Gap.json"};
    return std::all_of(required.begin(), required.end(), [&](const std::string& name) {
        return std::filesystem::is_regular_file(path / name);
    });
}

std::filesystem::path find_arch_directory(const Options& options, const char* program) {
    if (!options.arch.empty()) {
        if (!looks_like_arch_directory(options.arch)) {
            throw std::runtime_error("--arch does not contain the five official JSON files: " +
                                     options.arch.string());
        }
        return options.arch;
    }

    std::vector<std::filesystem::path> candidates;
    if (const char* environment = std::getenv("PANGO_ARCH_DIR"); environment != nullptr) {
        candidates.emplace_back(environment);
    }
    std::error_code error;
    const auto executable = std::filesystem::weakly_canonical(program, error);
    if (!error) {
        candidates.push_back(executable.parent_path().parent_path() / "data" / "official" /
                             "arch");
        candidates.push_back(executable.parent_path() / "data" / "official" / "arch");
    }
    const auto current = std::filesystem::current_path();
    candidates.push_back(current / "data" / "official" / "arch");
    candidates.push_back(current / "arch");

    for (const auto& candidate : candidates) {
        if (looks_like_arch_directory(candidate)) {
            return candidate;
        }
    }
    throw std::runtime_error(
        "cannot locate architecture JSON files; pass --arch or set PANGO_ARCH_DIR");
}

std::filesystem::path find_model_file(const Options& options, const char* program) {
    if (!options.model.empty()) {
        if (!std::filesystem::is_regular_file(options.model)) {
            throw std::runtime_error("--model is not a regular file: " +
                                     options.model.string());
        }
        return options.model;
    }
    std::vector<std::filesystem::path> candidates;
    if (const char* environment = std::getenv("PANGO_MODEL_FILE"); environment != nullptr) {
        candidates.emplace_back(environment);
    }
    std::error_code error;
    const auto executable = std::filesystem::weakly_canonical(program, error);
    if (!error) {
        candidates.push_back(executable.parent_path().parent_path() / "model" /
                             "hierarchical_v2.bin");
        candidates.push_back(executable.parent_path().parent_path() / "model" /
                             "hierarchical_v3.bin");
        candidates.push_back(executable.parent_path().parent_path() / "model" /
                             "additive_v1.bin");
        candidates.push_back(executable.parent_path() / "model" / "hierarchical_v2.bin");
        candidates.push_back(executable.parent_path() / "model" / "hierarchical_v3.bin");
        candidates.push_back(executable.parent_path() / "model" / "additive_v1.bin");
    }
    candidates.push_back(std::filesystem::current_path() / "model" /
                         "hierarchical_v2.bin");
    candidates.push_back(std::filesystem::current_path() / "model" /
                         "hierarchical_v3.bin");
    candidates.push_back(std::filesystem::current_path() / "model" / "additive_v1.bin");
    for (const auto& candidate : candidates) {
        if (std::filesystem::is_regular_file(candidate)) {
            return candidate;
        }
    }
    return {};
}

std::filesystem::path find_profile_file(const Options& options,
                                        const char* program) {
    if (!options.profile.empty()) {
        if (!std::filesystem::is_regular_file(options.profile)) {
            throw std::runtime_error("--profile is not a regular file: " +
                                     options.profile.string());
        }
        return options.profile;
    }
    std::vector<std::filesystem::path> candidates;
    if (const char* environment = std::getenv("PANGO_PROFILE_FILE");
        environment != nullptr) {
        candidates.emplace_back(environment);
    }
    std::error_code error;
    const auto executable = std::filesystem::weakly_canonical(program, error);
    if (!error) {
        candidates.push_back(executable.parent_path().parent_path() / "model" /
                             "traditional_profile_v5.zst");
        candidates.push_back(executable.parent_path() / "model" /
                             "traditional_profile_v5.zst");
    }
    candidates.push_back(std::filesystem::current_path() / "model" /
                         "traditional_profile_v5.zst");
    for (const auto& candidate : candidates) {
        if (std::filesystem::is_regular_file(candidate)) return candidate;
    }
    return {};
}

std::filesystem::path find_periodic_core_oracle_file(
    const Options& options,
    const char* program) {
    if (options.periodic_core_mode == "off") return {};
    if (!options.periodic_core_oracle.empty()) {
        if (!std::filesystem::is_regular_file(options.periodic_core_oracle)) {
            throw std::runtime_error(
                "--periodic-core-oracle is not a regular file: " +
                options.periodic_core_oracle.string());
        }
        return options.periodic_core_oracle;
    }
    std::vector<std::filesystem::path> candidates;
    if (const char* environment =
            std::getenv("PANGO_PERIODIC_CORE_ORACLE");
        environment != nullptr) {
        candidates.emplace_back(environment);
    }
    std::error_code error;
    const auto executable = std::filesystem::weakly_canonical(program, error);
    if (!error) {
        candidates.push_back(executable.parent_path().parent_path() / "model" /
                             "periodic_core_v2.bin");
        candidates.push_back(executable.parent_path() / "model" /
                             "periodic_core_v2.bin");
    }
    candidates.push_back(std::filesystem::current_path() / "model" /
                         "periodic_core_v2.bin");
    for (const auto& candidate : candidates) {
        if (std::filesystem::is_regular_file(candidate)) return candidate;
    }
    return {};
}

std::vector<std::string> parse_csv_line(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    bool quoted = false;
    for (std::size_t index = 0; index < line.size(); ++index) {
        const char value = line[index];
        if (quoted) {
            if (value == '"') {
                if (index + 1 < line.size() && line[index + 1] == '"') {
                    field.push_back('"');
                    ++index;
                } else {
                    quoted = false;
                }
            } else {
                field.push_back(value);
            }
        } else if (value == ',' ) {
            fields.push_back(std::move(field));
            field.clear();
        } else if (value == '"' && field.empty()) {
            quoted = true;
        } else if (value != '\r') {
            field.push_back(value);
        }
    }
    if (quoted) {
        throw std::runtime_error("unterminated quoted CSV field");
    }
    fields.push_back(std::move(field));
    return fields;
}

void write_csv_field(std::ostream& stream, const std::string& value) {
    const bool quote = value.find_first_of(",\"\r\n") != std::string::npos;
    if (!quote) {
        stream << value;
        return;
    }
    stream << '"';
    for (const char character : value) {
        if (character == '"') {
            stream << "\"\"";
        } else {
            stream << character;
        }
    }
    stream << '"';
}

void append_csv_field(std::string& output, std::string_view value) {
    const bool quote = value.find_first_of(",\"\r\n") != std::string_view::npos;
    if (!quote) {
        output.append(value.data(), value.size());
        return;
    }
    output.push_back('"');
    for (const char character : value) {
        if (character == '"') {
            output.append("\"\"");
        } else {
            output.push_back(character);
        }
    }
    output.push_back('"');
}

void append_uint32(std::string& output, std::uint32_t value) {
#ifdef P49_DECIMAL_LUT
    pango::p49::append_decimal(output,value);
#else
    char buffer[16];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc()) {
        throw std::runtime_error("failed to format delay");
    }
    output.append(buffer, result.ptr);
#endif
}

void process_batch(std::vector<Query>& queries,
                   pango::ExactEngine& engine,
                   Statistics& statistics) {
    std::unordered_map<std::uint32_t, std::vector<std::size_t>> groups;
    groups.reserve(queries.size() * 2);
    for (std::size_t index = 0; index < queries.size(); ++index) {
        Query& query = queries[index];
        groups[query.source].push_back(index);
    }

    for (const auto& [source, indices] : groups) {
        std::vector<std::uint32_t> targets;
        targets.reserve(indices.size());
        std::unordered_map<std::uint32_t, std::size_t> target_positions;
        target_positions.reserve(indices.size() * 2);
        for (const std::size_t query_index : indices) {
            const std::uint32_t target = queries[query_index].target;
            if (target_positions.emplace(target, targets.size()).second) {
                targets.push_back(target);
            }
        }
        ++statistics.source_searches;
        if (targets.size() > 1) {
            ++statistics.multi_target_source_searches;
        }
        statistics.maximum_targets_per_source =
            std::max(statistics.maximum_targets_per_source, targets.size());

        const auto delays = engine.shortest_paths(source, targets);
        for (const std::size_t query_index : indices) {
            Query& query = queries[query_index];
            query.delay = delays.at(target_positions.at(query.target));
            if (query.delay == pango::kInfiniteDelay) {
                throw std::runtime_error("no route from " + query.from_text + " to " +
                                         query.to_text);
            }
        }
    }
}

void write_batch(std::ostream& output, const std::vector<Query>& queries) {
    for (const Query& query : queries) {
        write_csv_field(output, query.from_text);
        output << ',';
        write_csv_field(output, query.to_text);
        output << ',' << query.delay << '\n';
    }
}

void run_exact(const Options& options, const std::filesystem::path& arch_directory) {
    const auto start = std::chrono::steady_clock::now();
    const pango::Architecture architecture(arch_directory);
    const auto architecture_ready = std::chrono::steady_clock::now();
    pango::ExactEngine engine(architecture);

    std::ifstream input(options.input, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open input CSV: " + options.input.string());
    }
    OutputFile output_file(options.output);
    std::ostream& output = output_file.stream();

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("input CSV is empty");
    }
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xefU &&
        static_cast<unsigned char>(line[1]) == 0xbbU &&
        static_cast<unsigned char>(line[2]) == 0xbfU) {
        line.erase(0, 3);
    }
    auto header = parse_csv_line(line);
    if (!header.empty() && header[0].size() >= 3 &&
        static_cast<unsigned char>(header[0][0]) == 0xefU &&
        static_cast<unsigned char>(header[0][1]) == 0xbbU &&
        static_cast<unsigned char>(header[0][2]) == 0xbfU) {
        header[0].erase(0, 3);
    }
    auto find_column = [&](const std::string& name) -> std::size_t {
        const auto iter = std::find(header.begin(), header.end(), name);
        if (iter == header.end()) {
            throw std::runtime_error("input CSV is missing column " + name);
        }
        return static_cast<std::size_t>(std::distance(header.begin(), iter));
    };
    const std::size_t from_column = find_column("From");
    const std::size_t to_column = find_column("To");
    const std::size_t required_columns = std::max(from_column, to_column) + 1;
    output << "From,To,delay\n";

    Statistics statistics;
    std::vector<Query> batch;
    batch.reserve(options.batch_size);
    std::uint64_t line_number = 1;
    auto flush_batch = [&]() {
        if (batch.empty()) {
            return;
        }
        process_batch(batch, engine, statistics);
        write_batch(output, batch);
        statistics.queries += batch.size();
        ++statistics.batches;
        batch.clear();
    };

    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty() || line == "\r") {
            continue;
        }
        auto fields = parse_csv_line(line);
        if (fields.size() < required_columns) {
            throw std::runtime_error("too few columns at input line " +
                                     std::to_string(line_number));
        }
        Query query;
        query.from_text = std::move(fields[from_column]);
        query.to_text = std::move(fields[to_column]);
        try {
            query.source = architecture.parse_endpoint(query.from_text);
            query.target = architecture.parse_endpoint(query.to_text);
        } catch (const std::exception& error) {
            throw std::runtime_error("input line " + std::to_string(line_number) + ": " +
                                     error.what());
        }
        batch.push_back(std::move(query));
        if (batch.size() >= options.batch_size) {
            flush_batch();
        }
    }
    flush_batch();
    output_file.commit();

    const auto finished = std::chrono::steady_clock::now();
    if (!options.quiet) {
        const std::chrono::duration<double> load_seconds = architecture_ready - start;
        const std::chrono::duration<double> total_seconds = finished - start;
        std::cerr << "architecture: " << architecture.width() << 'x' << architecture.height()
                  << ", instances=" << architecture.instance_count()
                  << ", ports=" << architecture.port_count() << '\n';
        std::cerr << "queries=" << statistics.queries << ", batches=" << statistics.batches
                  << ", source_searches=" << statistics.source_searches
                  << ", multi_target_source_searches="
                  << statistics.multi_target_source_searches
                  << ", max_targets_per_source=" << statistics.maximum_targets_per_source
                  << ", point_pair_answer_cache=removed" << '\n';
        std::cerr << "settled_nodes=" << engine.settled_nodes()
                  << ", relaxed_edges=" << engine.relaxed_edges()
                  << '\n';
        std::cerr << "architecture_load_seconds=" << load_seconds.count()
                  << ", total_seconds=" << total_seconds.count() << '\n';
    }
}

void run_fast(const Options& options,
              const std::filesystem::path& arch_directory,
              const std::filesystem::path& model_path) {
    const auto start = std::chrono::steady_clock::now();
    const pango::Architecture architecture(arch_directory, false);
    const pango::FastModel model(model_path, architecture);
    const auto model_ready = std::chrono::steady_clock::now();

#ifndef C100_IO_BUFFER_BYTES
#define C100_IO_BUFFER_BYTES (1U << 20U)  // Inside L2, so the kernel copies and the row loops stay cached.
#endif
    constexpr std::size_t kIoBufferSize = C100_IO_BUFFER_BYTES;
    std::vector<char> input_storage(kIoBufferSize);
    std::ifstream input;
    input.rdbuf()->pubsetbuf(input_storage.data(),
                             static_cast<std::streamsize>(input_storage.size()));
    input.open(options.input, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open input CSV: " + options.input.string());
    }
    OutputFile output_file(options.output);
    std::ostream& output = output_file.stream();

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("input CSV is empty");
    }
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xefU &&
        static_cast<unsigned char>(line[1]) == 0xbbU &&
        static_cast<unsigned char>(line[2]) == 0xbfU) {
        line.erase(0, 3);
    }
    auto header = parse_csv_line(line);
    if (!header.empty() && header[0].size() >= 3 &&
        static_cast<unsigned char>(header[0][0]) == 0xefU &&
        static_cast<unsigned char>(header[0][1]) == 0xbbU &&
        static_cast<unsigned char>(header[0][2]) == 0xbfU) {
        header[0].erase(0, 3);
    }
    auto find_column = [&](const std::string& name) -> std::size_t {
        const auto iter = std::find(header.begin(), header.end(), name);
        if (iter == header.end()) {
            throw std::runtime_error("input CSV is missing column " + name);
        }
        return static_cast<std::size_t>(std::distance(header.begin(), iter));
    };
    const std::size_t from_column = find_column("From");
    const std::size_t to_column = find_column("To");
    const std::size_t required_columns = std::max(from_column, to_column) + 1;
    const bool official_two_column =
        header.size() == 2 && from_column == 0 && to_column == 1;
    std::string output_buffer;
    output_buffer.reserve(kIoBufferSize + 1024);
    output_buffer.append("From,To,delay\n");
    auto flush_output = [&]() {
        if (output_buffer.empty()) {
            return;
        }
        output.write(output_buffer.data(),
                     static_cast<std::streamsize>(output_buffer.size()));
        if (!output) {
            throw std::runtime_error("failed while writing output CSV");
        }
        output_buffer.clear();
    };

    std::uint64_t queries = 0;
    std::uint64_t line_number = 1;
    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty() || line == "\r") {
            continue;
        }
        std::string_view row(line);
        if (!row.empty() && row.back() == '\r') {
            row.remove_suffix(1);
        }
        std::vector<std::string> fields;
        std::string_view from_text;
        std::string_view to_text;
        bool direct_output = false;
        if (official_two_column && row.find('"') == std::string_view::npos) {
            const std::size_t comma = row.find(',');
            if (comma == std::string_view::npos ||
                row.find(',', comma + 1) != std::string_view::npos) {
                throw std::runtime_error("expected exactly two columns at input line " +
                                         std::to_string(line_number));
            }
            from_text = row.substr(0, comma);
            to_text = row.substr(comma + 1);
            direct_output = true;
        } else {
            fields = parse_csv_line(line);
            if (fields.size() < required_columns) {
                throw std::runtime_error("too few columns at input line " +
                                         std::to_string(line_number));
            }
            from_text = fields[from_column];
            to_text = fields[to_column];
        }
        std::uint32_t source = pango::kInvalidNode;
        std::uint32_t target = pango::kInvalidNode;
        try {
            source = architecture.parse_endpoint(from_text);
            target = architecture.parse_endpoint(to_text);
        } catch (const std::exception& error) {
            throw std::runtime_error("input line " + std::to_string(line_number) + ": " +
                                     error.what());
        }
        const std::uint32_t delay = model.predict(architecture, source, target);
        if (direct_output) {
            output_buffer.append(row.data(), row.size());
        } else {
            append_csv_field(output_buffer, from_text);
            output_buffer.push_back(',');
            append_csv_field(output_buffer, to_text);
        }
        output_buffer.push_back(',');
        append_uint32(output_buffer, delay);
        output_buffer.push_back('\n');
        if (output_buffer.size() >= kIoBufferSize) {
            flush_output();
        }
        ++queries;
    }
    flush_output();
    output_file.commit();

    const auto finished = std::chrono::steady_clock::now();
    if (!options.quiet) {
        const std::chrono::duration<double> load_seconds = model_ready - start;
        const std::chrono::duration<double> total_seconds = finished - start;
        const double query_seconds = total_seconds.count() - load_seconds.count();
        std::cerr << "mode=fast, model=" << model_path << '\n';
        std::cerr << "architecture: " << architecture.width() << 'x' << architecture.height()
                  << ", instances=" << architecture.instance_count()
                  << ", ports=" << architecture.port_count() << '\n';
        std::cerr << "queries=" << queries
                  << ", queries_per_second="
                  << (query_seconds > 0 ? static_cast<double>(queries) / query_seconds : 0.0)
                  << '\n';
        std::cerr << "model_load_seconds=" << load_seconds.count()
                  << ", total_seconds=" << total_seconds.count() << '\n';
    }
}

void run_traditional(const Options& options,
                     const std::filesystem::path& arch_directory,
                     const std::filesystem::path& profile_path) {
    const auto start = std::chrono::steady_clock::now();
    if (options.direct_pc2_bias == DirectPc2BiasMode::Full &&
        (!options.periodic_core_direct ||
         options.periodic_core_min_distance !=
             pango::direct_pc2_bias::kExpectedDirectMinDistance ||
         options.periodic_fusion_min_distance !=
             pango::direct_pc2_bias::kExpectedFusionMinDistance)) {
        throw std::runtime_error(
            "direct PC2 bias full requires periodic-core-direct, "
            "periodic-core-min-distance=96, and "
            "periodic-fusion-min-distance=40; use "
            "--direct-pc2-bias-mode off for other controls");
    }
    // Source normalization needs exact Net destinations/delays, so this mode
    // intentionally enables the compact transition precomputation.
    pango::Architecture architecture(arch_directory);
    bool p32_profile_free = false;
#if defined(P32_WIDE) && !defined(P15_TRACE)
    // Only the production sorted two-column mode replaces Profile. Existing
    // diagnostic/custom modes retain the actual original Profile implementation.
    if(options.sort_batch_size>0 && options.periodic_core_direct &&
       options.fusion_rule=="default" && !options.timing_breakdown &&
       options.profile_overlay.empty() && options.residual_model.empty()) {
        std::ifstream probe(options.input,std::ios::binary);std::string first;
        if(!probe)throw std::runtime_error("cannot open input CSV: "+options.input.string());
        if(!std::getline(probe,first))throw std::runtime_error("input CSV is empty");
        {
            if(first.size()>=3 && static_cast<unsigned char>(first[0])==0xef &&
               static_cast<unsigned char>(first[1])==0xbb && static_cast<unsigned char>(first[2])==0xbf) first.erase(0,3);
            const auto columns=parse_csv_line(first);
            // A file that starts straight with a request has the two columns in the contest's order.
            const std::size_t from_at=pango::c100header::column(columns,"From"),to_at=pango::c100header::column(columns,"To");
            if(!pango::c100header::is_request(first)) {
                if(from_at==pango::c100header::kMissing)throw std::runtime_error("input CSV is missing column From");
                if(to_at==pango::c100header::kMissing)throw std::runtime_error("input CSV is missing column To");
            }
            p32_profile_free=pango::c100header::is_request(first) || (columns.size()==2 && from_at==0 && to_at==1);
            if(!p32_profile_free)throw std::runtime_error("--periodic-core-direct requires default sorted two-column mode");
        }
    }
#endif
    std::unique_ptr<pango::TraditionalProfile> profile;
    if(!p32_profile_free)profile=std::make_unique<pango::TraditionalProfile>(profile_path,architecture,arch_directory);
    std::unique_ptr<pango::TraditionalProfile> profile_overlay;
    if (!options.profile_overlay.empty()) {
        if (!options.residual_model.empty()) {
            throw std::runtime_error(
                "--profile-overlay cannot be combined with --residual-model");
        }
        profile_overlay = std::make_unique<pango::TraditionalProfile>(
            options.profile_overlay, architecture, arch_directory);
    }
    std::vector<bool> baseline_covered(architecture.port_count(), false);
    std::vector<bool> baseline_public(architecture.port_count(), false);
    if(profile)for (const std::uint16_t port : profile->stored_source_ports()) {
        baseline_public[port] = true;
    }
    if(profile)for (const std::uint16_t port : profile->source_ports()) {
        baseline_covered[port] = true;
    }
    std::unique_ptr<pango::SupervisedResidualModel> supervised_residual;
    if (!options.residual_model.empty()) {
        if (!std::filesystem::is_regular_file(options.residual_model)) {
            throw std::runtime_error("--residual-model is not a regular file: " +
                                     options.residual_model.string());
        }
        supervised_residual = std::make_unique<pango::SupervisedResidualModel>(
            options.residual_model, architecture, arch_directory, profile_path);
    }
    std::vector<std::uint16_t> target_ports;
    std::vector<std::uint16_t> source_ports;
    source_ports.reserve(architecture.port_count());
    target_ports.reserve(architecture.port_count());
    for (std::size_t port = 0; port < architecture.port_count(); ++port) {
        source_ports.push_back(static_cast<std::uint16_t>(port));
        target_ports.push_back(static_cast<std::uint16_t>(port));
    }
    const pango::MinPlusBuild minplus_build =
#ifdef P38_FULL_DOMAIN
        // Dormant until the X kernel/asset is present. Production profile-free
        // X keeps endpoint mappings but makes every unexpected compute fallback
        // fail loudly; diagnostics and all non-profile-free paths remain Full.
        p32_profile_free ? pango::MinPlusBuild::MappingOnly
                         : pango::MinPlusBuild::Full;
#else
        pango::MinPlusBuild::Full;
#endif
    const pango::TraditionalMinPlus minplus(
        architecture, source_ports, target_ports, P17_MINPLUS_TOP_K,
        minplus_build);
    std::unique_ptr<pango::PeriodicCoreOracle> periodic_core_oracle;
    auto load_periodic_core_oracle = [&]() {
        if (periodic_core_oracle != nullptr ||
            options.periodic_core_oracle.empty() ||
            options.periodic_core_mode == "off") {
            return;
        }
        periodic_core_oracle = std::make_unique<pango::PeriodicCoreOracle>(
            options.periodic_core_oracle, arch_directory);
        if (periodic_core_oracle->source_class_count() !=
                minplus.source_class_count() ||
            periodic_core_oracle->target_class_count() !=
                minplus.target_class_count()) {
            throw std::runtime_error(
                "periodic core oracle endpoint dimensions do not match min-plus");
        }
        if (options.direct_pc2_bias == DirectPc2BiasMode::Full) {
            if (periodic_core_oracle->source_class_count() !=
                    pango::direct_pc2_bias::kExpectedSourceClasses ||
                periodic_core_oracle->target_class_count() !=
                    pango::direct_pc2_bias::kExpectedTargetClasses) {
                throw std::runtime_error(
                    "direct PC2 bias endpoint dimensions mismatch: expected "
                    "208 source classes and 496 target classes");
            }
            if (periodic_core_oracle->payload_sha256() !=
                pango::direct_pc2_bias::kPeriodicCorePayloadSha256) {
                throw std::runtime_error(
                    "direct PC2 bias periodic-core payload mismatch");
            }
        }
        for (std::size_t source = 0;
             source < minplus.source_class_count(); ++source) {
            if (periodic_core_oracle->source_slot_for_class(source) !=
                minplus.source_slot_for_class(source)) {
                throw std::runtime_error(
                    "periodic core oracle source mapping mismatch");
            }
        }
        for (std::size_t target = 0;
             target < minplus.target_class_count(); ++target) {
            if (periodic_core_oracle->target_port_for_class(target) !=
                minplus.target_port_for_class(target)) {
                throw std::runtime_error(
                    "periodic core oracle target mapping mismatch");
            }
        }
    };
    if (options.periodic_core_mode == "hidden" ||
        options.periodic_core_mode == "auto") {
        load_periodic_core_oracle();
    }
#ifdef P32_KERNEL
    const char* p32_file=std::getenv("P32_ASSET");
#if !R212_STRIP_HUB
    std::unique_ptr<pango::fast43::Runtime> fast43_runtime;
#endif
    std::unique_ptr<pango::P32Kernel> p32_kernel;
#ifdef P32_WIDE
    if(p32_profile_free) {
#ifdef P36_NO_PC2
        // Isolated P36 control: allow the existing primary/relaxed/geometric
        // fallback only when PC2 was explicitly disabled. Normal/default
        // builds and auto/hidden modes retain the frozen asset requirement.
        if(!periodic_core_oracle && options.periodic_core_mode!="off")
            throw std::runtime_error("P36 no-PC2 control requires explicit --periodic-core-mode off");
#else
        if(!periodic_core_oracle)throw std::runtime_error("P32 wide requires the frozen PC2 fallback asset");
#endif
#endif
        if(!p32_file)throw std::runtime_error("P32_ASSET missing");
        p32_kernel=std::make_unique<pango::P32Kernel>(architecture,arch_directory,p32_file);
#if defined(P43_FUSED_ENDPOINTS) || defined(P43_DUAL_GEOMETRY)
        p32_kernel->initialize_fused_ports(architecture);
#if R212_INNER_FLOOR
        p32_kernel->finish_inner_floor(architecture,options.input.string());
#endif
#if !R212_STRIP_HUB
        fast43_runtime=std::make_unique<pango::fast43::Runtime>(architecture,arch_directory);
        p32_kernel->attach_fast43(*fast43_runtime);
#endif
        std::cerr<<"[nomodel-upstream-cost-diagnostic] r137_bypassed="<<R212_DIAG_BYPASS_R137
            <<" row2_bypassed="<<R212_DIAG_BYPASS_ROW2<<" counters_enabled="<<R212_DISTRIBUTION_COUNTS
            <<" main_runtime_rowcap_fresh_plain_O3=1 owner_startup_retained=1 diagnostic_only=1\n";
#endif
#ifdef P32_WIDE
    }
    std::cerr<<"[p32-wide] profile_loaded="<<(profile?1:0)<<", wide_loaded="<<(p32_kernel?1:0)<<'\n';
#ifdef P36_NO_PC2
    if(options.periodic_core_mode=="off" && periodic_core_oracle)
        throw std::runtime_error("P36 off mode unexpectedly loaded PC2");
    std::cerr<<"[p36-no-pc2] explicit_off="<<(options.periodic_core_mode=="off"?1:0)
             <<", pc2_loaded="<<(periodic_core_oracle?1:0)
             <<", profile_loaded="<<(profile?1:0)<<'\n';
#endif
#endif
#endif
    struct ShiftedTargetAdapter {
        std::int16_t predecessor_target_class = -1;
        std::uint16_t predecessor_port = 0;
        std::uint16_t net_slot = 0;
    };
    std::vector<ShiftedTargetAdapter> shifted_target_adapters(
        architecture.port_count());
    if (options.periodic_core_direct && periodic_core_oracle != nullptr) {
        for (std::size_t port = 0; port < architecture.port_count(); ++port) {
            const auto compact_port = static_cast<std::uint16_t>(port);
            const pango::NetRule* final_net =
                architecture.reverse_net_to(compact_port);
            if (final_net == nullptr ||
                !architecture.reverse_arcs_from(compact_port).empty()) {
                continue;
            }
            const std::int16_t target_class =
                minplus.target_class_for_port(final_net->source_port);
            if (target_class < 0) continue;
            shifted_target_adapters[port] = {
                target_class, final_net->source_port, final_net->slot};
        }
    }
    pango::NearUpperCap near_upper_cap(architecture, minplus,
        options.fusion_rule == "default" ? options.near_upper_mode : pango::NearUpperMode::Off);
    const auto model_ready = std::chrono::steady_clock::now();
    const std::clock_t query_cpu_started = pango::p43::cpu_clock();
    architecture.enable_line_timing(options.timing_breakdown);

#ifndef C100_IO_BUFFER_BYTES
#define C100_IO_BUFFER_BYTES (1U << 20U)  // Inside L2, so the kernel copies and the row loops stay cached.
#endif
    constexpr std::size_t kIoBufferSize = C100_IO_BUFFER_BYTES;
    std::vector<char> input_storage(kIoBufferSize);
    std::ifstream input;
    input.rdbuf()->pubsetbuf(input_storage.data(),
                             static_cast<std::streamsize>(input_storage.size()));
    input.open(options.input, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open input CSV: " + options.input.string());
    }
    OutputFile output_file(options.output);
#if C100_BUFFERED_WRITEBACK && !defined(R212_NO_PRESIZE)
    {
        // A row grows by its comma and delay, about a tenth of its length, and half is more than any legal row needs.
        std::error_code size_error;
        const auto input_bytes = std::filesystem::file_size(options.input, size_error);
        if (!size_error) output_file.presize(input_bytes + input_bytes / 2U + 4096U);
    }
#endif
    std::ostream& output = output_file.stream();

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("input CSV is empty");
    }
    bool byte_order_mark = false;
    if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xefU &&
        static_cast<unsigned char>(line[1]) == 0xbbU &&
        static_cast<unsigned char>(line[2]) == 0xbfU) {
        line.erase(0, 3);
        byte_order_mark = true;
    }
    // A file that starts straight with a request has no column names: read it from its first request and write no names
    // either. Names in another case or with spaces around them are matched too, and written back as they were.
    const bool headerless = pango::c100header::is_request(line);
    auto header = headerless ? std::vector<std::string>{"From", "To"} : parse_csv_line(line);
    if (headerless) {
        input.clear();
        input.seekg(byte_order_mark ? 3 : 0);
    }
    auto find_column = [&](const std::string& name) -> std::size_t {
        const auto at = pango::c100header::column(header, name);
        if (at == pango::c100header::kMissing) {
            throw std::runtime_error("input CSV is missing column " + name);
        }
        return at;
    };
    const std::size_t from_column = find_column("From");
    const std::size_t to_column = find_column("To");
    const std::size_t required_columns = std::max(from_column, to_column) + 1;
    const bool official_two_column =
        header.size() == 2 && from_column == 0 && to_column == 1;
    std::string output_buffer;
    output_buffer.reserve(kIoBufferSize + 1024);
    if (!headerless) {
        output_buffer.append(official_two_column ? header[0] + "," + header[1] + ",delay\n" : std::string("From,To,delay\n"));
    }
    using TimingClock = std::chrono::steady_clock;
    using TimingDuration = std::chrono::nanoseconds;
    TimingDuration input_parse_time{};
    TimingDuration profile_time{};
    TimingDuration minplus_time{};
    TimingDuration relaxed_time{};
    TimingDuration fusion_fallback_time{};
    TimingDuration format_time{};
    TimingDuration write_time{};
    auto finish_phase = [&](TimingClock::time_point started,
                            TimingDuration& total) {
        if (options.timing_breakdown) {
            total += std::chrono::duration_cast<TimingDuration>(
                TimingClock::now() - started);
        }
    };
    auto flush_output = [&]() {
        if (output_buffer.empty()) return;
        const auto write_started = options.timing_breakdown
                                       ? TimingClock::now()
                                       : TimingClock::time_point{};
        output.write(output_buffer.data(),
                     static_cast<std::streamsize>(output_buffer.size()));
        if (!output) throw std::runtime_error("failed while writing output CSV");
        output_buffer.clear();
        finish_phase(write_started, write_time);
    };

    std::uint64_t queries = 0;
    std::uint64_t both = 0;
    std::uint64_t profile_only = 0;
    std::uint64_t minplus_only = 0;
    std::uint64_t relaxed_minplus = 0;
    std::uint64_t low_confidence_minimum = 0;
    std::uint64_t geometric_fallback = 0;
    std::uint64_t geometric_residual_applied = 0;
    std::uint64_t supervised_applied = 0;
    std::uint64_t supervised_semantics_skipped = 0;
    std::uint64_t supervised_ineligible = 0;
    std::uint64_t supervised_cap_hits = 0;
    std::uint64_t supervised_absolute_correction = 0;
    std::uint32_t supervised_maximum_correction = 0;
    std::uint64_t periodic_core_eligible = 0;
    std::uint64_t periodic_core_hits = 0;
    std::uint64_t periodic_core_fallbacks = 0;
    std::uint64_t shifted_final_net_hits = 0;
    std::uint64_t primary_impossible_gate_hits = 0;
    std::uint64_t periodic_core_direct_hits = 0;
    std::uint64_t periodic_fusion_eligible = 0;
    std::uint64_t periodic_fusion_hits = 0;
    std::array<std::uint64_t, static_cast<std::size_t>(OracleLayer::Count)>
        oracle_layer_counts{};

    auto predict_primary_minplus = [&](const pango::PreparedQuery& prepared,
                                       bool* used_periodic_core = nullptr) {
        if (used_periodic_core != nullptr) *used_periodic_core = false;
        if (periodic_core_oracle != nullptr && prepared.source_net_reachable &&
            static_cast<std::size_t>(std::max(std::abs(prepared.dx),
                                              std::abs(prepared.dy))) >=
                options.periodic_core_min_distance) {
            ++periodic_core_eligible;
            const std::int16_t source_class = prepared.minplus_source_class;
            const std::int16_t target_class = prepared.minplus_target_class;
            if (source_class >= 0 && target_class >= 0) {
                const std::uint32_t core = periodic_core_oracle->predict(
                    static_cast<std::size_t>(source_class),
                    static_cast<std::size_t>(target_class),
                    prepared.dx, prepared.dy);
                if (core != pango::kInfiniteDelay) {
                    const std::uint64_t total =
                        static_cast<std::uint64_t>(core) +
                        prepared.initial_delay + prepared.line_delay;
                    if (total < pango::kInfiniteDelay) {
                        ++periodic_core_hits;
                        if (used_periodic_core != nullptr) {
                            *used_periodic_core = true;
                        }
                        return static_cast<std::uint32_t>(total);
                    }
                }

                // A directionally incompatible routing-input target has no
                // incoming Arc and exactly one incoming Net.  Peel that final
                // Net, query the existing periodic core at its real Z*
                // predecessor, then append the exact U->T Net.  Using
                // line(S,U)+Net(U,T) preserves a fold-back path that can cross
                // a Line Gap twice; line(S,T) would silently undercount it.
                const pango::NetRule* final_net =
                    architecture.reverse_net_to(prepared.target_port);
                if (final_net != nullptr &&
                    architecture.reverse_arcs_from(
                        prepared.target_port).empty()) {
                    const std::size_t target_cell =
                        architecture.cell_from_node(prepared.target);
                    const std::uint32_t predecessor =
                        architecture.reverse_net_source(target_cell,
                                                        final_net->slot);
                    const std::int16_t predecessor_target_class =
                        minplus.target_class_for_port(final_net->source_port);
                    if (predecessor != pango::kInvalidNode &&
                        predecessor_target_class >= 0 &&
                        architecture.port_from_node(predecessor) ==
                            final_net->source_port) {
                        const auto [predecessor_x, predecessor_y] =
                            architecture.coordinates(predecessor);
                        const std::uint32_t shifted_core =
                            periodic_core_oracle->predict(
                                static_cast<std::size_t>(source_class),
                                static_cast<std::size_t>(
                                    predecessor_target_class),
                                predecessor_x - prepared.source_x,
                                predecessor_y - prepared.source_y);
                        if (shifted_core != pango::kInfiniteDelay) {
                            const std::uint32_t predecessor_line_delay =
                                architecture.line_crossing_delay(
                                    prepared.source_x, prepared.source_y,
                                    predecessor_x, predecessor_y);
                            const std::uint16_t final_net_delay =
                                architecture.reverse_net_delay(
                                    target_cell, final_net->slot);
                            const std::uint64_t shifted_total =
                                static_cast<std::uint64_t>(shifted_core) +
                                prepared.initial_delay +
                                predecessor_line_delay + final_net_delay;
                            if (shifted_total < pango::kInfiniteDelay) {
                                ++periodic_core_hits;
                                ++shifted_final_net_hits;
                                if (used_periodic_core != nullptr) {
                                    *used_periodic_core = true;
                                }
                                return static_cast<std::uint32_t>(shifted_total);
                            }
                        }
                    }
                }
            }
            ++periodic_core_fallbacks;
        }
        if (architecture.primary_monotone_impossible(
                prepared.target_port, prepared.dx, prepared.dy)) {
            ++primary_impossible_gate_hits;
            return pango::kInfiniteDelay;
        }
#if P17_PRIMARY_TWO_ONLY
        return minplus.predict_two_turn_below_prepared(prepared,pango::kInfiniteDelay);
#else
        return minplus.predict_prepared(prepared);
#endif
    };

    auto prefetch_periodic_core = [&](const pango::PreparedQuery& prepared) {
        if (periodic_core_oracle == nullptr ||
            !prepared.source_net_reachable ||
            static_cast<std::size_t>(std::max(std::abs(prepared.dx),
                                              std::abs(prepared.dy))) <
                options.periodic_core_min_distance ||
            prepared.minplus_source_class < 0 ||
            prepared.minplus_target_class < 0) {
            return;
        }
        periodic_core_oracle->prefetch(
            static_cast<std::size_t>(prepared.minplus_source_class),
            static_cast<std::size_t>(prepared.minplus_target_class),
            prepared.dx, prepared.dy);
        if (!architecture.primary_monotone_impossible(
                prepared.target_port, prepared.dx, prepared.dy)) {
            return;
        }
        const pango::NetRule* final_net =
            architecture.reverse_net_to(prepared.target_port);
        if (final_net == nullptr) return;
        const std::size_t target_cell =
            architecture.cell_from_node(prepared.target);
        const std::uint32_t predecessor =
            architecture.reverse_net_source(target_cell, final_net->slot);
        if (predecessor == pango::kInvalidNode) return;
        const std::int16_t predecessor_target_class =
            minplus.target_class_for_port(final_net->source_port);
        if (predecessor_target_class < 0) return;
        const auto [predecessor_x, predecessor_y] =
            architecture.coordinates(predecessor);
        periodic_core_oracle->prefetch(
            static_cast<std::size_t>(prepared.minplus_source_class),
            static_cast<std::size_t>(predecessor_target_class),
            predecessor_x - prepared.source_x,
            predecessor_y - prepared.source_y);
    };

    auto prepare_direct_primary = [&](PendingTraditionalQuery& query) {
        const pango::PreparedQuery& prepared = query.prepared;
        const std::size_t distance = static_cast<std::size_t>(
            std::max(std::abs(prepared.dx), std::abs(prepared.dy)));
        if (periodic_core_oracle == nullptr ||
            !prepared.source_net_reachable ||
            distance < std::min(options.periodic_fusion_min_distance,
                                options.periodic_core_min_distance)) {
            return;
        }
        query.periodic_eligible =
            distance >= options.periodic_core_min_distance;
        query.periodic_fusion_eligible =
            !query.periodic_eligible &&
            distance >= options.periodic_fusion_min_distance;
        const std::int16_t source_class = prepared.minplus_source_class;
        const std::int16_t target_class = prepared.minplus_target_class;
        if (source_class < 0 || target_class < 0) return;
        query.primary_periodic = periodic_core_oracle->prepare(
            static_cast<std::size_t>(source_class),
            static_cast<std::size_t>(target_class),
            prepared.dx, prepared.dy);
    };

    auto prepare_direct_shifted = [&](PendingTraditionalQuery& query
#if P18_COLD_QUERY
                                      , P18ShiftedWork& cold
#endif
                                      ) {
#if !P18_COLD_QUERY
        PendingTraditionalQuery& cold = query;
#endif
        const pango::PreparedQuery& prepared = query.prepared;
        const std::int16_t source_class = prepared.minplus_source_class;
        if (source_class < 0 ||
            prepared.target_port >= shifted_target_adapters.size()) {
            return;
        }
        const ShiftedTargetAdapter& adapter =
            shifted_target_adapters[prepared.target_port];
        if (adapter.predecessor_target_class < 0) return;
        const std::size_t target_cell =
            architecture.cell_from_node(prepared.target);
        const std::uint32_t predecessor =
            architecture.reverse_net_source(target_cell, adapter.net_slot);
        if (predecessor == pango::kInvalidNode ||
            architecture.port_from_node(predecessor) !=
                adapter.predecessor_port) {
            return;
        }
        const auto [predecessor_x, predecessor_y] =
            architecture.coordinates(predecessor);
        cold.shifted_periodic = periodic_core_oracle->prepare(
            static_cast<std::size_t>(source_class),
            static_cast<std::size_t>(adapter.predecessor_target_class),
            predecessor_x - prepared.source_x,
            predecessor_y - prepared.source_y);
        const std::uint64_t additive =
            static_cast<std::uint64_t>(prepared.initial_delay) +
            architecture.line_crossing_delay(
                prepared.source_x, prepared.source_y,
                predecessor_x, predecessor_y) +
            architecture.reverse_net_delay(target_cell, adapter.net_slot);
        if (additive >= pango::kInfiniteDelay) {
            cold.shifted_periodic = {};
        } else {
            cold.shifted_additive = static_cast<std::uint32_t>(additive);
        }
    };

    auto direct_pc2_bias_q12 = [&]
        (const pango::PreparedQuery& prepared,
         const pango::PeriodicCoreOracle::PreparedLookup& lookup,
         const pango::PeriodicCoreOracle::Prediction& prediction,
         std::size_t direct_mode) {
        if (direct_mode >= 2U || prepared.minplus_source_class < 0 ||
            prepared.minplus_target_class < 0 ||
            static_cast<std::size_t>(prepared.minplus_source_class) >=
                pango::direct_pc2_bias::kExpectedSourceClasses ||
            static_cast<std::size_t>(prepared.minplus_target_class) >=
                pango::direct_pc2_bias::kExpectedTargetClasses) {
            throw std::runtime_error(
                "direct PC2 bias query class index outside frozen 208/496 domains");
        }
        const std::size_t anchor_bucket = prediction.anchor >> 8U;
        const std::size_t slope_index =
            (static_cast<std::size_t>(static_cast<std::uint8_t>(
                 prediction.x_correction)) << 8U) |
            static_cast<std::uint8_t>(prediction.y_correction);
        std::int32_t correction = pango::direct_pc2_bias::kFullModeAnchor[
            direct_mode * 256U + anchor_bucket];
        correction += pango::direct_pc2_bias::kFullSource[
            static_cast<std::size_t>(prepared.minplus_source_class)];
        correction += pango::direct_pc2_bias::kFullTarget[
            static_cast<std::size_t>(prepared.minplus_target_class)];
        correction += pango::direct_pc2_bias::kFullSlope[slope_index];
        correction += pango::direct_pc2_bias::kFullPhase[
            lookup.entry_index % pango::direct_pc2_bias::kFullPhase.size()];
        return std::clamp(correction, -pango::direct_pc2_bias::kClip,
                          pango::direct_pc2_bias::kClip);
    };

    auto apply_direct_pc2_bias = [&]
        (std::uint32_t delay,
         const pango::PreparedQuery& prepared,
         const pango::PeriodicCoreOracle::PreparedLookup& lookup,
         const pango::PeriodicCoreOracle::Prediction& prediction,
         std::size_t direct_mode) {
        const std::int32_t correction = direct_pc2_bias_q12(
            prepared, lookup, prediction, direct_mode);
        const std::int64_t product =
            static_cast<std::int64_t>(delay) * correction;
        const std::int64_t magnitude =
            (std::abs(product) + pango::direct_pc2_bias::kScale / 2) /
            pango::direct_pc2_bias::kScale;
        const std::int64_t adjusted = static_cast<std::int64_t>(delay) +
            (product < 0 ? -magnitude : magnitude);
        return static_cast<std::uint32_t>(std::clamp<std::int64_t>(
            adjusted, 0, pango::kInfiniteDelay - 1U));
    };

    auto try_direct_primary = [&](PendingTraditionalQuery& query) {
        const pango::PreparedQuery& prepared = query.prepared;
        const pango::PeriodicCoreOracle::Prediction prediction =
            periodic_core_oracle->predict_with_payload(query.primary_periodic);
        const std::uint32_t core = prediction.delay;
        if (core != pango::kInfiniteDelay) {
            const std::uint64_t total = static_cast<std::uint64_t>(core) +
                                        prepared.initial_delay +
                                        prepared.line_delay;
            if (total < pango::kInfiniteDelay) {
                query.delay = static_cast<std::uint32_t>(total);
                if (options.direct_pc2_bias != DirectPc2BiasMode::Off) {
                    query.delay = apply_direct_pc2_bias(
                        query.delay, prepared, query.primary_periodic,
                        prediction, 0U);
                }
                ++periodic_core_hits;
                ++periodic_core_direct_hits;
                return true;
            }
        }
        return false;
    };

    auto try_periodic_fusion = [&](PendingTraditionalQuery& query) {
        const pango::PreparedQuery& prepared = query.prepared;
#ifdef P15_MID_BIAS
        const auto prediction = periodic_core_oracle->predict_with_payload(query.primary_periodic);
        const std::uint32_t core = prediction.delay;
#else
        const std::uint32_t core =
            periodic_core_oracle->predict(query.primary_periodic);
#endif
        if (core == pango::kInfiniteDelay) return false;
        const std::uint64_t total = static_cast<std::uint64_t>(core) +
                                    prepared.initial_delay +
                                    prepared.line_delay;
        if (total >= pango::kInfiniteDelay) return false;
        query.periodic_fusion_delay = static_cast<std::uint32_t>(total);
#ifdef P15_MID_BIAS
        if (options.direct_pc2_bias != DirectPc2BiasMode::Off) {
            query.periodic_fusion_delay = apply_direct_pc2_bias(
                query.periodic_fusion_delay, prepared, query.primary_periodic, prediction, 0U);
        }
#endif
        return true;
    };

    auto try_direct_shifted = [&](PendingTraditionalQuery& query
#if P18_COLD_QUERY
                                      , P18ShiftedWork& cold
#endif
                                      ) {
#if !P18_COLD_QUERY
        PendingTraditionalQuery& cold = query;
#endif
        const pango::PeriodicCoreOracle::Prediction prediction =
            periodic_core_oracle->predict_with_payload(cold.shifted_periodic);
        const std::uint32_t core = prediction.delay;
        if (core != pango::kInfiniteDelay) {
            const std::uint64_t total =
                static_cast<std::uint64_t>(core) + cold.shifted_additive;
            if (total < pango::kInfiniteDelay) {
                query.delay = static_cast<std::uint32_t>(total);
                if (options.direct_pc2_bias != DirectPc2BiasMode::Off) {
                    query.delay = apply_direct_pc2_bias(
                        query.delay, query.prepared, cold.shifted_periodic,
                        prediction, 1U);
                }
                ++periodic_core_hits;
                ++periodic_core_direct_hits;
                ++shifted_final_net_hits;
                return true;
            }
        }
        return false;
    };

    auto prefetch_pending = [&](const PendingTraditionalQuery& query) {
#ifdef P32_KERNEL
        if (query.p32_kernel_done) {
            p32_kernel->prefetch(query.p32_work);
            return;
        }
#endif
        if (options.periodic_core_direct) {
            if (periodic_core_oracle == nullptr) return;
            periodic_core_oracle->prefetch(query.primary_periodic);
        } else {
            prefetch_periodic_core(query.prepared);
        }
    };

    // Evaluate a bounded window in a locality-friendly order.  The branch is
    // deliberately limited to the official two-column/default path: all
    // experimental fusion rules and timing diagnostics continue to use the
    // legacy streaming implementation below.  Results are always emitted in
    // original input order, so this is lossless and does not change the CLI
    // output contract.
    if (options.periodic_core_direct &&
        (options.sort_batch_size == 0 ||
         options.fusion_rule != "default" || !official_two_column ||
         options.timing_breakdown)) {
        throw std::runtime_error(
            "--periodic-core-direct requires default sorted two-column mode");
    }
#include "p43_stream.inc"
#if !R212_STRIP_HUB
    if(fast43_runtime)throw std::runtime_error("Fast43 runtime requires the frozen compact normal stream options");
#endif
    if (options.sort_batch_size > 0 &&
        (options.fusion_rule == "default" ||
         options.fusion_rule == "one-corner") &&
        official_two_column && !options.timing_breakdown) {
        const std::size_t current_sort_batch_size = options.sort_batch_size;
        std::vector<PendingTraditionalQuery> pending;
        pending.reserve(current_sort_batch_size);
#ifdef P38_FLAT_KERNEL_QUEUE
        // P32 hits keep original input order in one bounded batch-local queue.
        // Fallback work alone remains on the stable source-class buckets.
        std::vector<std::uint32_t> kernel_indices;
        kernel_indices.reserve(current_sort_batch_size);
#endif
#if P18_COLD_QUERY
        std::vector<P18ShiftedWork> shifted_work;
#else
        std::vector<std::uint32_t> shifted_work;
#endif
        shifted_work.reserve(current_sort_batch_size);
        // Build stable source-class buckets while parsing.  Intrusive indices
        // remove the count/prefix/scatter passes and the separate order array,
        // while preserving exactly the same source-major work order.
        const std::size_t invalid_source_bucket =
            minplus.source_class_count();
        std::vector<std::uint32_t> source_bucket_heads(
            invalid_source_bucket + 1U, PendingTraditionalQuery::kNoWork);
        std::vector<std::uint32_t> source_bucket_tails(
            invalid_source_bucket + 1U, PendingTraditionalQuery::kNoWork);
        auto source_bucket_for = [&](const PendingTraditionalQuery& query) {
            const std::int16_t source_class =
                query.prepared.minplus_source_class;
            return source_class >= 0 &&
                           static_cast<std::size_t>(source_class) <
                               invalid_source_bucket
                       ? static_cast<std::size_t>(source_class)
                       : invalid_source_bucket;
        };
        auto enqueue_work = [&](std::size_t index) {
            if (index >= PendingTraditionalQuery::kNoWork) {
                throw std::runtime_error(
                    "sorted query batch exceeds 32-bit work index");
            }
            PendingTraditionalQuery& query = pending[index];
#ifdef P38_FLAT_KERNEL_QUEUE
            if(query.p32_kernel_done) {
                kernel_indices.push_back(static_cast<std::uint32_t>(index));
                return;
            }
#endif
            const std::size_t bucket = source_bucket_for(query);
            const std::uint32_t compact_index =
                static_cast<std::uint32_t>(index);
            if (source_bucket_tails[bucket] ==
                PendingTraditionalQuery::kNoWork) {
                source_bucket_heads[bucket] = compact_index;
            } else {
                pending[source_bucket_tails[bucket]].next_work = compact_index;
            }
            source_bucket_tails[bucket] = compact_index;
        };
        std::string arena;
        if (current_sort_batch_size <=
            std::numeric_limits<std::size_t>::max() / 48U) {
            arena.reserve(current_sort_batch_size * 48U);
        }
        auto store_text = [&](std::string_view text) {
            if (arena.size() > std::numeric_limits<std::uint32_t>::max() -
                                   text.size()) {
                throw std::runtime_error("sorted query batch text exceeds 4GiB");
            }
            const std::uint32_t offset = static_cast<std::uint32_t>(arena.size());
            arena.append(text.data(), text.size());
            return std::pair<std::uint32_t, std::uint32_t>{
                offset, static_cast<std::uint32_t>(text.size())};
        };
#ifdef P15_TRACE
        const char* trace_path = std::getenv("P15_TRACE_PATH");
        if (!trace_path) throw std::runtime_error("P15_TRACE_PATH is required in diagnostic binary");
        std::ofstream trace_file(trace_path);
        if (!trace_file) throw std::runtime_error("cannot open P15 trace");
        trace_file << "row_id,computed,profile,minplus,primary_missing,pc2_fusion,precap,final,dx,dy,source_class,target_port\n";
#endif
        auto compute_pending = [&](PendingTraditionalQuery& query) {
#ifdef P32_KERNEL
            if (query.p32_kernel_done) {
#ifdef P38_FLAT_KERNEL_QUEUE
                if(query.p32_kernel_evaluated)return;
#endif
                query.delay=p32_kernel->evaluate(query.p32_work);
#ifdef P38_FLAT_KERNEL_QUEUE
                query.p32_kernel_evaluated=true;
#endif
                return;
            }
#endif
            if (query.delay != pango::kInfiniteDelay) return;
            const pango::PreparedQuery& prepared = query.prepared;
            const std::uint16_t source_port = prepared.source_port;
            const pango::TraditionalProfile* selected_profile = profile.get();
            if (profile_overlay != nullptr && !baseline_covered[source_port]) {
                selected_profile = profile_overlay.get();
            }
            pango::ProfilePredictionDiagnostics profile_diagnostics;
            std::uint32_t profile_delay = pango::kInfiniteDelay;
            std::uint32_t minplus_delay = pango::kInfiniteDelay;
            if (options.periodic_core_direct &&
                periodic_core_oracle != nullptr) {
                profile_delay = selected_profile ? selected_profile->predict_delay(prepared) : pango::kInfiniteDelay;
                if (query.periodic_fusion_delay != pango::kInfiniteDelay) {
                    minplus_delay = query.periodic_fusion_delay;
                } else if (architecture.primary_monotone_impossible(
                        prepared.target_port, prepared.dx, prepared.dy)) {
                    ++primary_impossible_gate_hits;
                } else {
#if P17_PRIMARY_TWO_ONLY
                    minplus_delay = minplus.predict_two_turn_below_prepared(prepared,pango::kInfiniteDelay);
#else
                    minplus_delay = minplus.predict_prepared(prepared);
#endif
                }
            } else {
#ifdef P36_NO_PC2
                // Production profile-free + explicit PC2 off reaches this
                // branch with no Profile object. Preserve INF so the exact
                // same primary -> relaxed -> geometry -> cap chain below
                // runs; diagnostic/custom modes still load a real Profile.
                if (selected_profile != nullptr) {
#endif
                profile_delay = options.fusion_rule == "one-corner"
                    ? ((profile_diagnostics =
                            selected_profile->predict_diagnostics(prepared)),
                       profile_diagnostics.delay)
                    : selected_profile->predict_delay(prepared);
#ifdef P36_NO_PC2
                }
#endif
                const bool skip_minplus_for_one_corner =
                    options.fusion_rule == "one-corner" &&
                    profile_delay != pango::kInfiniteDelay &&
                    profile_diagnostics.valid_corners == 1U;
                minplus_delay = skip_minplus_for_one_corner
                                    ? pango::kInfiniteDelay
                                    : predict_primary_minplus(prepared);
            }
            const bool upper_primary_missing = minplus_delay == pango::kInfiniteDelay;
            if (profile_delay == pango::kInfiniteDelay &&
                minplus_delay == pango::kInfiniteDelay) {
                minplus_delay = minplus.predict_relaxed_prepared(prepared);
                if (minplus_delay != pango::kInfiniteDelay) ++relaxed_minplus;
            }
            bool supervised_base_eligible = false;
#ifdef P15_TRACE
            query.trace_computed = true;
            query.trace_profile = profile_delay;
            query.trace_minplus = minplus_delay;
            query.trace_missing = upper_primary_missing;
#endif
            if (profile_delay != pango::kInfiniteDelay &&
                minplus_delay != pango::kInfiniteDelay) {
                if (options.fusion_rule == "one-corner" &&
                    profile_diagnostics.valid_corners == 1U) {
                    query.delay = profile_delay;
                } else {
                    const std::uint32_t difference =
                        profile_delay > minplus_delay
                            ? profile_delay - minplus_delay
                            : minplus_delay - profile_delay;
                    const std::uint64_t sum =
                        static_cast<std::uint64_t>(profile_delay) + minplus_delay;
                    if (25U * static_cast<std::uint64_t>(difference) >= sum) {
                        query.delay = std::min(profile_delay, minplus_delay);
                        ++low_confidence_minimum;
                    } else {
                        query.delay = static_cast<std::uint32_t>((sum + 1U) / 2U);
                    }
                }
                ++both;
                supervised_base_eligible = prepared.source != prepared.target;
            } else if (profile_delay != pango::kInfiniteDelay) {
                query.delay = profile_delay;
                ++profile_only;
            } else if (minplus_delay != pango::kInfiniteDelay) {
                query.delay = minplus_delay;
                ++minplus_only;
            } else {
                const auto [source_x, source_y] =
                    architecture.coordinates(prepared.source);
                const auto [target_x, target_y] =
                    architecture.coordinates(prepared.target);
                const std::uint32_t line_delay =
                    architecture.line_crossing_delay(
                        source_x, source_y, target_x, target_y);
                const std::uint32_t long_wire_hops = static_cast<std::uint32_t>(
                    (std::abs(target_x - source_x) + 9) / 10);
                const std::uint32_t long_wire_v_hops = static_cast<std::uint32_t>(
                    (std::abs(target_y - source_y) + 11) / 12);
                query.delay =
                    line_delay + 132U * (long_wire_hops + long_wire_v_hops) + 120U;
                ++geometric_fallback;
                const std::uint32_t uncorrected_geometric = query.delay;
                query.delay = correct_geometric_fallback(prepared, query.delay);
                if (query.delay != uncorrected_geometric) {
                    ++geometric_residual_applied;
                }
            }
#ifdef P15_MID_WEIGHT
            const auto p15_distance = std::max(std::abs(prepared.dx), std::abs(prepared.dy));
            if (options.fusion_rule == "default" && p15_distance >= 40 && p15_distance < 96 &&
                profile_delay != pango::kInfiniteDelay && minplus_delay != pango::kInfiniteDelay) {
                query.delay = static_cast<std::uint32_t>((3ULL * profile_delay + minplus_delay + 2U) / 4U);
            }
#endif
            if (supervised_residual && supervised_base_eligible) {
                const pango::SupervisedCorrection correction =
                    supervised_residual->predict(
                        architecture, prepared.source, prepared.target);
                if (correction.applicable) {
                    const std::int64_t adjusted =
                        static_cast<std::int64_t>(query.delay) + correction.correction;
                    query.delay = adjusted <= 0
                                      ? 0U
                                      : (adjusted >= pango::kInfiniteDelay
                                             ? pango::kInfiniteDelay - 1U
                                             : static_cast<std::uint32_t>(adjusted));
                    ++supervised_applied;
                } else {
                    ++supervised_semantics_skipped;
                }
            } else if (supervised_residual) {
                ++supervised_ineligible;
            }
#ifdef P15_TRACE
            query.trace_precap = query.delay;
#endif
            query.delay = near_upper_cap.cap(prepared, query.delay, upper_primary_missing);
        };

#ifdef P13_PHASE_PROFILE
        std::clock_t p13_queue=0,p13_primary=0,p13_shifted=0,p13_slow=0,p13_format=0,p13_reset=0;
        std::uint64_t p13_batches=0;
#endif
        auto flush_sorted = [&]() {
            if (pending.empty()) return;
#ifdef P13_PHASE_PROFILE
            ++p13_batches;std::clock_t p13_mark=pango::p43::cpu_clock(),p13_now=0;
#endif
            std::uint32_t work_head = PendingTraditionalQuery::kNoWork;
            std::uint32_t work_tail = PendingTraditionalQuery::kNoWork;
            for (std::size_t bucket = 0;
                 bucket < source_bucket_heads.size(); ++bucket) {
                if (source_bucket_heads[bucket] ==
                    PendingTraditionalQuery::kNoWork) {
                    continue;
                }
                if (work_tail == PendingTraditionalQuery::kNoWork) {
                    work_head = source_bucket_heads[bucket];
                } else {
                    pending[work_tail].next_work = source_bucket_heads[bucket];
                }
                work_tail = source_bucket_tails[bucket];
            }
            const std::size_t prefetch_distance =
                options.periodic_core_prefetch_distance;
#ifdef P13_PHASE_PROFILE
            p13_now=pango::p43::cpu_clock();p13_queue+=p13_now-p13_mark;p13_mark=p13_now;
#endif
#ifdef P38_FLAT_KERNEL_QUEUE
            // E already prefetched across its globally stitched bucket chain.
            // H keeps the same fixed 64 distance but traverses contiguous flat
            // indices for pure table work; there is no new parameter scan.
            const std::size_t kFlatKernelPrefetchDistance=prefetch_distance;
            std::size_t kernel_ahead=0;
            for(;kernel_ahead<kernel_indices.size()&&
                  kernel_ahead<kFlatKernelPrefetchDistance;++kernel_ahead)
                p32_kernel->prefetch(pending[kernel_indices[kernel_ahead]].p32_work);
            for(std::size_t position=0;position<kernel_indices.size();++position) {
                if(kFlatKernelPrefetchDistance>0&&kernel_ahead<kernel_indices.size()) {
                    p32_kernel->prefetch(pending[kernel_indices[kernel_ahead]].p32_work);
                    ++kernel_ahead;
                }
                PendingTraditionalQuery& query=pending[kernel_indices[position]];
                if(!query.p32_kernel_done||query.p32_kernel_evaluated)
                    throw std::runtime_error("P38 flat kernel queue state");
                query.delay=p32_kernel->evaluate(query.p32_work);
                query.p32_kernel_evaluated=true;
            }
#endif
            if (options.periodic_core_direct &&
                periodic_core_oracle != nullptr) {
                // Resolve the common primary lookup first.  Only its misses
                // pay for reverse-final-Net decoding and a second cold lookup.
                // Keeping the misses in a compact ring preserves memory-level
                // parallelism without doing shifted address work for the
                // ordinary PC2 hit majority.
                shifted_work.clear();
                std::uint32_t ahead = work_head;
                if (prefetch_distance > 0) {
                    for (std::size_t distance = 0;
                         distance < prefetch_distance &&
                         ahead != PendingTraditionalQuery::kNoWork; ++distance) {
                        prefetch_pending(pending[ahead]);
                        ahead = pending[ahead].next_work;
                    }
                }
                for (std::uint32_t current = work_head;
                     current != PendingTraditionalQuery::kNoWork;
                     current = pending[current].next_work) {
                    if (prefetch_distance > 0 &&
                        ahead != PendingTraditionalQuery::kNoWork) {
                        prefetch_pending(pending[ahead]);
                        ahead = pending[ahead].next_work;
                    }
                    PendingTraditionalQuery& query = pending[current];
                    if (query.periodic_fusion_eligible) {
                        ++periodic_fusion_eligible;
                        if (try_periodic_fusion(query)) {
                            ++periodic_fusion_hits;
                        }
                        continue;
                    }
                    if (!query.periodic_eligible) continue;
                    ++periodic_core_eligible;
                    if (try_direct_primary(query)) continue;
#if P18_COLD_QUERY
                    shifted_work.emplace_back();
                    P18ShiftedWork& cold = shifted_work.back();
                    cold.pending_index = current;
                    prepare_direct_shifted(query, cold);
#else
                    prepare_direct_shifted(query);
                    shifted_work.push_back(current);
#endif
                }

#ifdef P13_PHASE_PROFILE
                p13_now=pango::p43::cpu_clock();p13_primary+=p13_now-p13_mark;p13_mark=p13_now;
#endif
                std::size_t shifted_ahead = 0;
                if (prefetch_distance > 0) {
                    for (; shifted_ahead < shifted_work.size() &&
                           shifted_ahead < prefetch_distance;
                         ++shifted_ahead) {
                        periodic_core_oracle->prefetch(
#if P18_COLD_QUERY
                            shifted_work[shifted_ahead].shifted_periodic);
#else
                            pending[shifted_work[shifted_ahead]].shifted_periodic);
#endif
                    }
                }
                for (std::size_t position = 0;
                     position < shifted_work.size(); ++position) {
                    if (prefetch_distance > 0 &&
                        shifted_ahead < shifted_work.size()) {
                        periodic_core_oracle->prefetch(
#if P18_COLD_QUERY
                            shifted_work[shifted_ahead].shifted_periodic);
#else
                            pending[shifted_work[shifted_ahead]].shifted_periodic);
#endif
                        ++shifted_ahead;
                    }
#if P18_COLD_QUERY
                    P18ShiftedWork& cold = shifted_work[position];
                    PendingTraditionalQuery& query = pending[cold.pending_index];
                    if (!try_direct_shifted(query, cold)) {
#else
                    PendingTraditionalQuery& query =
                        pending[shifted_work[position]];
                    if (!try_direct_shifted(query)) {
#endif
                        ++periodic_core_fallbacks;
                    }
                }

#ifdef P13_PHASE_PROFILE
            p13_now=pango::p43::cpu_clock();p13_shifted+=p13_now-p13_mark;p13_mark=p13_now;
#endif
                for (std::uint32_t current = work_head;
                     current != PendingTraditionalQuery::kNoWork;
                     current = pending[current].next_work) {
                    compute_pending(pending[current]);
                }
            } else if (prefetch_distance > 0) {
                std::uint32_t ahead = work_head;
                for (std::size_t distance = 0;
                     distance < prefetch_distance &&
                     ahead != PendingTraditionalQuery::kNoWork; ++distance) {
                    prefetch_pending(pending[ahead]);
                    ahead = pending[ahead].next_work;
                }
                for (std::uint32_t current = work_head;
                     current != PendingTraditionalQuery::kNoWork;
                     current = pending[current].next_work) {
                    if (ahead != PendingTraditionalQuery::kNoWork) {
                        prefetch_pending(pending[ahead]);
                        ahead = pending[ahead].next_work;
                    }
                    compute_pending(pending[current]);
                }
            } else {
                for (std::uint32_t current = work_head;
                     current != PendingTraditionalQuery::kNoWork;
                     current = pending[current].next_work) {
                    compute_pending(pending[current]);
                }
            }
#ifdef P13_PHASE_PROFILE
            p13_now=pango::p43::cpu_clock();p13_slow+=p13_now-p13_mark;p13_mark=p13_now;
#endif
            for (const PendingTraditionalQuery& query : pending) {
#ifdef P15_TRACE
                trace_file << queries << ',' << query.trace_computed << ','
                    << query.trace_profile << ',' << query.trace_minplus << ','
                    << query.trace_missing << ',' << (query.periodic_fusion_delay != pango::kInfiniteDelay) << ','
                    << query.trace_precap << ',' << query.delay << ','
                    << query.prepared.dx << ',' << query.prepared.dy << ','
                    << query.prepared.minplus_source_class << ',' << query.prepared.target_port << '\n';
                if (!trace_file) throw std::runtime_error("P15 trace write failed");
#endif
                output_buffer.append(arena.data() + query.raw_offset,
                                     query.raw_length);
                output_buffer.push_back(',');
                append_uint32(output_buffer, query.delay);
                output_buffer.push_back('\n');
                if (output_buffer.size() >= kIoBufferSize) flush_output();
                ++queries;
            }
#ifdef P13_PHASE_PROFILE
            p13_now=pango::p43::cpu_clock();p13_format+=p13_now-p13_mark;p13_mark=p13_now;
#endif
            pending.clear();
#ifdef P38_FLAT_KERNEL_QUEUE
            kernel_indices.clear();
#endif
            std::fill(source_bucket_heads.begin(), source_bucket_heads.end(),
                      PendingTraditionalQuery::kNoWork);
            std::fill(source_bucket_tails.begin(), source_bucket_tails.end(),
                      PendingTraditionalQuery::kNoWork);
            arena.clear();
#ifdef P13_PHASE_PROFILE
            p13_reset+=pango::p43::cpu_clock()-p13_mark;
#endif
        };

#if P18_BLOCK_INPUT
        pango::p18::BlockLineReader block_line_reader(input);
        std::string_view sorted_line;
        auto next_sorted_line = [&]() { return block_line_reader.next(sorted_line); };
#else
        std::string sorted_line;
        auto next_sorted_line = [&]() { return bool(std::getline(input, sorted_line)); };
#endif
        std::uint64_t sorted_line_number = 1;
#ifdef P14_INPUT_PROFILE
        P14InputProfile p14_input;
        while (true) {
            p14_input.begin(sorted_line_number+1);
            if(!next_sorted_line())break;
            ++p14_input.rows;if(p14_input.active)++p14_input.samples;
            p14_input.step(0);
#else
        while (next_sorted_line()) {
#endif
            ++sorted_line_number;
            if (sorted_line.empty() || sorted_line == "\r") continue;
            std::string_view row(sorted_line);
            if (!row.empty() && row.back() == '\r') row.remove_suffix(1);
            const std::size_t comma = row.find(',');
            if (comma == std::string_view::npos ||
                row.find(',', comma + 1) != std::string_view::npos) {
                throw std::runtime_error(
                    "expected exactly two columns at input line " +
                    std::to_string(sorted_line_number));
            }
            const auto [raw_offset, raw_length] = store_text(row);
            PendingTraditionalQuery query;
            query.raw_offset = raw_offset;
            query.raw_length = raw_length;
            const std::string_view from_text = row.substr(0, comma);
            const std::string_view to_text = row.substr(comma + 1);
#ifdef P13_ENDPOINT_FACTS
            pango::EndpointFacts source_facts, target_facts;
#else
            std::uint32_t source = pango::kInvalidNode;
            std::uint32_t target = pango::kInvalidNode;
#endif
#ifdef P14_INPUT_PROFILE
            p14_input.step(1);
#endif
            try {
#ifdef P13_ENDPOINT_FACTS
                source_facts = architecture.parse_endpoint_facts(from_text);
                target_facts = architecture.parse_endpoint_facts(to_text);
#else
                source = architecture.parse_endpoint(from_text);
                target = architecture.parse_endpoint(to_text);
#endif
            } catch (const std::exception& error) {
                throw std::runtime_error(
                    "input line " + std::to_string(sorted_line_number) +
                    ": " + error.what());
            }
#ifdef P14_INPUT_PROFILE
            p14_input.step(2);
#endif
#ifdef P13_ENDPOINT_FACTS
            query.prepared = prepare_query(architecture, source_facts, target_facts);
#else
            query.prepared = prepare_query(architecture, source, target);
#endif
            query.prepared.minplus_source_class =
                minplus.source_class_for_port(query.prepared.source_port);
            query.prepared.minplus_target_class =
                minplus.target_class_for_port(query.prepared.target_port);
#ifdef P14_INPUT_PROFILE
            p14_input.step(3);
#endif
#ifdef P32_KERNEL
            query.p32_kernel_done = p32_kernel && p32_kernel->prepare(architecture,query.prepared,query.p32_work);
#ifdef P38_FULL_DOMAIN
            if(p32_profile_free&&!query.p32_kernel_done)
                throw std::runtime_error("P38 full-domain kernel coverage contract violated");
#endif
            if (!query.p32_kernel_done)
#endif
            if (options.periodic_core_direct) {
                prepare_direct_primary(query);
            }
#ifdef P14_INPUT_PROFILE
            p14_input.step(4);
#endif
            pending.push_back(std::move(query));
            enqueue_work(pending.size() - 1U);
#ifdef P14_INPUT_PROFILE
            p14_input.step(5);
#endif
            if (pending.size() >= current_sort_batch_size) flush_sorted();
        }
        flush_sorted();
        if(input.bad()||(!input.eof()&&input.fail()))throw std::runtime_error("failed while reading input CSV");
        flush_output();
        output_file.commit();
        if (!options.quiet) {
            const auto finished = std::chrono::steady_clock::now();
            const std::chrono::duration<double> load_seconds =
                model_ready - start;
            const std::chrono::duration<double> total_seconds =
                finished - start;
            const double query_cpu_seconds =
                static_cast<double>(pango::p43::cpu_clock() - query_cpu_started) /
                CLOCKS_PER_SEC;
            const double query_seconds =
                std::max(0.0, total_seconds.count() - load_seconds.count());
            near_upper_cap.report(std::cerr);
#ifdef P14_INPUT_PROFILE
            p14_input.report(std::cerr);
#endif
#ifdef P13_PHASE_PROFILE
            const auto p13_seconds=[](std::clock_t n){return static_cast<double>(n)/CLOCKS_PER_SEC;};
            const auto p13_accounted=p13_queue+p13_primary+p13_shifted+p13_slow+p13_format+p13_reset;
            std::cerr<<"p13_phase batches="<<p13_batches<<" queue="<<p13_seconds(p13_queue)
                <<" primary="<<p13_seconds(p13_primary)<<" shifted="<<p13_seconds(p13_shifted)
                <<" slow="<<p13_seconds(p13_slow)
                <<" format_output="<<p13_seconds(p13_format)<<" reset="<<p13_seconds(p13_reset)
                <<" input_parse_prepare_residual="<<query_cpu_seconds-p13_seconds(p13_accounted)
                <<" query_cpu="<<query_cpu_seconds<<'\n';
#endif
            std::cerr << "mode=traditional, profile=" << profile_path << '\n'
                      << "fusion_rule=" << options.fusion_rule
                      << ", periodic_core_direct="
                      << (options.periodic_core_direct ? 1 : 0)
                      << ", sort_batch_size=" << options.sort_batch_size
                      << ", periodic_core_prefetch_distance="
                      << options.periodic_core_prefetch_distance << '\n'
                      << "queries=" << queries
                  << ", point_pair_answer_cache=removed"
                      << ", queries_per_second="
                      << (query_seconds > 0.0
                              ? static_cast<double>(queries) / query_seconds
                              : 0.0)
                      << '\n';
            if (periodic_core_oracle != nullptr) {
                std::cerr << "periodic_core_oracle="
                          << options.periodic_core_oracle
                          << ", bytes=" << periodic_core_oracle->memory_bytes()
                          << ", min_distance="
                          << options.periodic_core_min_distance
                          << ", eligible=" << periodic_core_eligible
                          << ", hits=" << periodic_core_hits
                          << ", fallbacks=" << periodic_core_fallbacks
                          << ", shifted_final_net_hits="
                          << shifted_final_net_hits
                          << ", primary_impossible_gate_hits="
                          << primary_impossible_gate_hits
                          << ", direct_hits="
                          << periodic_core_direct_hits
                          << ", fusion_eligible="
                          << periodic_fusion_eligible
                          << ", fusion_hits="
                          << periodic_fusion_hits
                          << ", fusion_min_distance="
                          << options.periodic_fusion_min_distance << '\n';
            }
            std::cerr << "geometric_fallback=" << geometric_fallback
                      << ", geometric_residual_applied="
                      << geometric_residual_applied << '\n';
            std::cerr
                      << "traditional_load_seconds=" << load_seconds.count()
                      << ", total_seconds=" << total_seconds.count()
                      << ", query_cpu_seconds=" << query_cpu_seconds << '\n';
        }
        return;
    }

    std::uint64_t line_number = 1;
    while (true) {
        const auto parse_started = options.timing_breakdown
                                       ? TimingClock::now()
                                       : TimingClock::time_point{};
        if (!std::getline(input, line)) break;
        ++line_number;
        if (line.empty() || line == "\r") {
            finish_phase(parse_started, input_parse_time);
            continue;
        }
        std::string_view row(line);
        if (!row.empty() && row.back() == '\r') row.remove_suffix(1);
        std::vector<std::string> fields;
        std::string_view from_text;
        std::string_view to_text;
        bool direct_output = false;
        if (official_two_column && row.find('"') == std::string_view::npos) {
            const std::size_t comma = row.find(',');
            if (comma == std::string_view::npos ||
                row.find(',', comma + 1) != std::string_view::npos) {
                throw std::runtime_error("expected exactly two columns at input line " +
                                         std::to_string(line_number));
            }
            from_text = row.substr(0, comma);
            to_text = row.substr(comma + 1);
            direct_output = true;
        } else {
            fields = parse_csv_line(line);
            if (fields.size() < required_columns) {
                throw std::runtime_error("too few columns at input line " +
                                         std::to_string(line_number));
            }
            from_text = fields[from_column];
            to_text = fields[to_column];
        }

        std::uint32_t source = pango::kInvalidNode;
        std::uint32_t target = pango::kInvalidNode;
        try {
            source = architecture.parse_endpoint(from_text);
            target = architecture.parse_endpoint(to_text);
        } catch (const std::exception& error) {
            throw std::runtime_error("input line " + std::to_string(line_number) +
                                     ": " + error.what());
        }
        finish_phase(parse_started, input_parse_time);

        std::uint32_t delay = pango::kInfiniteDelay;
        pango::PreparedQuery prepared =
            prepare_query(architecture, source, target);
        prepared.minplus_source_class =
            minplus.source_class_for_port(prepared.source_port);
        prepared.minplus_target_class =
            minplus.target_class_for_port(prepared.target_port);
        if (options.timing_breakdown) {
            const OracleLayer layer = classify_oracle_layer(architecture, prepared);
            ++oracle_layer_counts[static_cast<std::size_t>(layer)];
        }
        const auto profile_started = options.timing_breakdown
                                         ? TimingClock::now()
                                         : TimingClock::time_point{};
        const pango::TraditionalProfile* selected_profile = profile.get();
        const std::uint16_t source_port = prepared.source_port;
        if (profile_overlay != nullptr) {
            if (!baseline_covered[source_port]) selected_profile = profile_overlay.get();
        }
        pango::ProfilePredictionDiagnostics profile_diagnostics;
        const bool profile_disabled =
            options.fusion_rule == "minplus" ||
            (options.fusion_rule == "uncovered-minplus" &&
             !baseline_covered[source_port]);
        const bool profile_diagnostics_required =
            options.fusion_rule == "one-corner" ||
            options.fusion_rule == "nonpublic-one-corner-long";
        const std::uint32_t profile_delay = profile_disabled
            ? pango::kInfiniteDelay
            : (profile_diagnostics_required
                   ? ((profile_diagnostics =
                           selected_profile->predict_diagnostics(prepared)),
                      profile_diagnostics.delay)
                   : selected_profile->predict_delay(prepared));
        finish_phase(profile_started, profile_time);

        const auto minplus_started = options.timing_breakdown
                                          ? TimingClock::now()
                                          : TimingClock::time_point{};
        // With exactly one valid Profile corner, the existing one-corner
        // fusion rule selects that Profile value unconditionally.  Avoid the
        // unused primary min-plus pass; other fusion rules stay unchanged.
        const bool skip_minplus_for_one_corner =
            options.fusion_rule == "one-corner" &&
            profile_delay != pango::kInfiniteDelay &&
            profile_diagnostics.valid_corners == 1U;
        std::uint32_t minplus_delay = skip_minplus_for_one_corner
                                          ? pango::kInfiniteDelay
                                          : predict_primary_minplus(prepared);
        finish_phase(minplus_started, minplus_time);
        const bool upper_primary_missing = minplus_delay == pango::kInfiniteDelay;
        if (profile_delay == pango::kInfiniteDelay &&
            minplus_delay == pango::kInfiniteDelay) {
            const auto relaxed_started = options.timing_breakdown
                                             ? TimingClock::now()
                                             : TimingClock::time_point{};
            minplus_delay = minplus.predict_relaxed_prepared(prepared);
            finish_phase(relaxed_started, relaxed_time);
            if (minplus_delay != pango::kInfiniteDelay) ++relaxed_minplus;
        }
        const auto fusion_started = options.timing_breakdown
                                        ? TimingClock::now()
                                        : TimingClock::time_point{};
        bool supervised_base_eligible = false;
        if (profile_delay != pango::kInfiniteDelay &&
            minplus_delay != pango::kInfiniteDelay) {
            const auto [source_x_for_gate, source_y_for_gate] =
                architecture.coordinates(source);
            const auto [target_x_for_gate, target_y_for_gate] =
                architecture.coordinates(target);
            const bool nonpublic_one_corner_long =
                options.fusion_rule == "nonpublic-one-corner-long" &&
                !baseline_public[source_port] &&
                profile_diagnostics.valid_corners == 1U &&
                std::max(std::abs(target_x_for_gate - source_x_for_gate),
                         std::abs(target_y_for_gate - source_y_for_gate)) > 16;
            if ((options.fusion_rule == "one-corner" &&
                 profile_diagnostics.valid_corners == 1U) ||
                nonpublic_one_corner_long) {
                delay = profile_delay;
            } else {
            const std::uint32_t difference =
                profile_delay > minplus_delay
                    ? profile_delay - minplus_delay
                    : minplus_delay - profile_delay;
            const std::uint64_t sum =
                static_cast<std::uint64_t>(profile_delay) + minplus_delay;
            // The frozen independent exact holdout rejects the experimental
            // quarter-gap rule. Keep the conservative 8% minimum rule.
            if (25U * static_cast<std::uint64_t>(difference) >= sum) {
                delay = std::min(profile_delay, minplus_delay);
                ++low_confidence_minimum;
            } else {
                delay = static_cast<std::uint32_t>((sum + 1U) / 2U);
            }
            }
            ++both;
            supervised_base_eligible = source != target;
        } else if (profile_delay != pango::kInfiniteDelay) {
            delay = profile_delay;
            ++profile_only;
        } else if (minplus_delay != pango::kInfiniteDelay) {
            delay = minplus_delay;
            ++minplus_only;
        } else {
            const auto [source_x, source_y] = architecture.coordinates(source);
            const auto [target_x, target_y] = architecture.coordinates(target);
            const std::uint32_t line_delay = architecture.line_crossing_delay(
                source_x, source_y, target_x, target_y);
            const std::uint32_t long_wire_hops = static_cast<std::uint32_t>(
                (std::abs(target_x - source_x) + 9) / 10);
            const std::uint32_t long_wire_v_hops = static_cast<std::uint32_t>(
                (std::abs(target_y - source_y) + 11) / 12);
            // Hard port pairs which cannot use a monotone limited-bend path
            // need roughly two Arc switches per nominal long-wire hop. 132 ps
            // is the architecture-derived hard-case median, not a golden-data
            // model. Normal indexed queries never reach this last resort.
            delay = line_delay + 132U * (long_wire_hops + long_wire_v_hops) + 120U;
            ++geometric_fallback;
            const std::uint32_t uncorrected_geometric = delay;
            delay = correct_geometric_fallback(prepared, delay);
            if (delay != uncorrected_geometric) {
                ++geometric_residual_applied;
            }
        }
#ifdef P15_MID_WEIGHT
        const auto p15_distance = std::max(std::abs(prepared.dx), std::abs(prepared.dy));
        if (options.fusion_rule == "default" && p15_distance >= 40 && p15_distance < 96 &&
            profile_delay != pango::kInfiniteDelay && minplus_delay != pango::kInfiniteDelay) {
            delay = static_cast<std::uint32_t>((3ULL * profile_delay + minplus_delay + 2U) / 4U);
        }
#endif
        if (supervised_residual) {
            if (!supervised_base_eligible) {
                ++supervised_ineligible;
            } else {
                const pango::SupervisedCorrection correction =
                    supervised_residual->predict(architecture, source, target);
                if (!correction.applicable) {
                    ++supervised_semantics_skipped;
                } else {
                    const std::int64_t adjusted =
                        static_cast<std::int64_t>(delay) + correction.correction;
                    delay = adjusted <= 0
                                ? 0U
                                : (adjusted >= pango::kInfiniteDelay
                                       ? pango::kInfiniteDelay - 1U
                                       : static_cast<std::uint32_t>(adjusted));
                    const std::uint32_t magnitude = static_cast<std::uint32_t>(
                        correction.correction < 0 ? -correction.correction
                                                  : correction.correction);
                    supervised_absolute_correction += magnitude;
                    supervised_maximum_correction = std::max(
                        supervised_maximum_correction, magnitude);
                    supervised_cap_hits += correction.capped;
                    ++supervised_applied;
                }
            }
        }
        delay = near_upper_cap.cap(prepared, delay, upper_primary_missing);
        finish_phase(fusion_started, fusion_fallback_time);

        const auto format_started = options.timing_breakdown
                                        ? TimingClock::now()
                                        : TimingClock::time_point{};
        if (direct_output) {
            output_buffer.append(row.data(), row.size());
        } else {
            append_csv_field(output_buffer, from_text);
            output_buffer.push_back(',');
            append_csv_field(output_buffer, to_text);
        }
        output_buffer.push_back(',');
        append_uint32(output_buffer, delay);
        output_buffer.push_back('\n');
        finish_phase(format_started, format_time);
        if (output_buffer.size() >= kIoBufferSize) flush_output();
        ++queries;
    }
    flush_output();
    const auto commit_started = options.timing_breakdown
                                    ? TimingClock::now()
                                    : TimingClock::time_point{};
    output_file.commit();
    finish_phase(commit_started, write_time);

    const auto finished = std::chrono::steady_clock::now();
    if (!options.quiet) {
        const std::chrono::duration<double> load_seconds = model_ready - start;
        const std::chrono::duration<double> total_seconds = finished - start;
        const double query_seconds = total_seconds.count() - load_seconds.count();
        const double query_cpu_seconds =
            static_cast<double>(pango::p43::cpu_clock() - query_cpu_started) /
            CLOCKS_PER_SEC;
        near_upper_cap.report(std::cerr);
        std::cerr << "mode=traditional, profile=" << profile_path << '\n';
        std::cerr << "fusion_rule=" << options.fusion_rule
                  << ", periodic_core_prefetch_distance=disabled(streaming)\n";
        if (profile_overlay != nullptr) {
            std::cerr << "profile_overlay=" << options.profile_overlay << '\n';
        }
        std::cerr << "sources=" << (profile ? profile->source_count() : 0)
                  << ", source_port_coverage=" << (profile ? profile->source_ports().size() : 0)
                  << ", origins=" << (profile ? profile->origin_count() : 0)
                  << ", profile_bytes=" << (profile ? profile->memory_bytes() : 0)
                  << (profile_overlay != nullptr
                          ? ", overlay_bytes=" +
                                std::to_string(profile_overlay->memory_bytes())
                          : std::string())
                  << ", minplus_source_classes="
                  << minplus.source_class_count()
                  << ", minplus_target_classes="
                  << minplus.target_class_count()
                  << ", minplus_bytes=" << minplus.memory_bytes() << '\n';
        std::cerr << "queries=" << queries << ", both=" << both
                  << ", profile_only=" << profile_only
                  << ", minplus_only=" << minplus_only
                  << ", relaxed_minplus=" << relaxed_minplus
                  << ", low_confidence_minimum=" << low_confidence_minimum
                  << ", geometric_fallback=" << geometric_fallback
                  << ", geometric_residual_applied="
                  << geometric_residual_applied
                  << ", point_pair_answer_cache=removed"
                  << ", queries_per_second="
                  << (query_seconds > 0
                          ? static_cast<double>(queries) / query_seconds
                          : 0.0)
                  << '\n';
        if (periodic_core_oracle != nullptr) {
            std::cerr << "periodic_core_oracle="
                      << options.periodic_core_oracle
                      << ", bytes=" << periodic_core_oracle->memory_bytes()
                      << ", min_distance="
                      << options.periodic_core_min_distance
                      << ", eligible=" << periodic_core_eligible
                      << ", hits=" << periodic_core_hits
                      << ", fallbacks=" << periodic_core_fallbacks
                      << ", shifted_final_net_hits="
                      << shifted_final_net_hits
                      << ", primary_impossible_gate_hits="
                      << primary_impossible_gate_hits << '\n';
        }
        std::cerr << "traditional_load_seconds=" << load_seconds.count()
                  << ", total_seconds=" << total_seconds.count()
                  << ", query_cpu_seconds=" << query_cpu_seconds << '\n';
        if (supervised_residual) {
            std::cerr << "supervised_residual_model=" << options.residual_model
                      << ", bytes=" << supervised_residual->memory_bytes()
                      << ", cap=" << supervised_residual->correction_cap()
                      << ", applied=" << supervised_applied
                      << ", semantics_skipped=" << supervised_semantics_skipped
                      << ", ineligible=" << supervised_ineligible
                      << ", cap_hits=" << supervised_cap_hits
                      << ", mean_absolute_correction="
                      << (supervised_applied == 0
                              ? 0.0
                              : static_cast<double>(
                                    supervised_absolute_correction) /
                                    supervised_applied)
                      << ", maximum_absolute_correction="
                      << supervised_maximum_correction << '\n';
        }
        if (options.timing_breakdown) {
            const auto seconds = [](TimingDuration duration) {
                return std::chrono::duration<double>(duration).count();
            };
            const double accounted_seconds =
                seconds(input_parse_time + profile_time + minplus_time +
                        relaxed_time + fusion_fallback_time + format_time +
                        write_time);
            const double unaccounted_seconds =
                std::max(0.0, query_seconds - accounted_seconds);
            std::cerr
                << "timing_breakdown_seconds: input_parse="
                << seconds(input_parse_time)
                << ", profile=" << seconds(profile_time)
                << ", minplus=" << seconds(minplus_time)
                << ", relaxed=" << seconds(relaxed_time)
                << ", fusion_fallback=" << seconds(fusion_fallback_time)
                << ", format=" << seconds(format_time)
                << ", write_commit=" << seconds(write_time)
                << ", unaccounted=" << unaccounted_seconds << '\n';
            std::cerr
                << "line_gap_nested: calls="
                << architecture.line_timing_calls()
                << ", seconds="
                << static_cast<double>(architecture.line_timing_nanoseconds()) /
                       1e9
                << " (included inside profile/minplus/fallback)\n";
            std::cerr << "oracle_layer_counts:";
            for (std::size_t index = 0; index < oracle_layer_counts.size();
                 ++index) {
                std::cerr << (index == 0 ? " " : ", ")
                          << kOracleLayerNames[index] << '='
                          << oracle_layer_counts[index];
            }
            std::cerr << '\n';
        }
    }
}

#ifdef C100_CORE
#ifdef _WIN32
// Declared by hand: <windows.h> defines near/far macros that collide with
// estimator identifiers.
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameW(void*, wchar_t*, unsigned long);
#endif

std::filesystem::path c100_executable_path(const char* program) {
#ifdef _WIN32
    std::wstring buffer(32768, wchar_t(0));
    const unsigned long length =
        GetModuleFileNameW(nullptr, buffer.data(), static_cast<unsigned long>(buffer.size()));
    if (length > 0 && length < buffer.size()) {
        buffer.resize(length);
        return std::filesystem::path(buffer);
    }
#else
    std::error_code link_error;
    const auto self = std::filesystem::read_symlink("/proc/self/exe", link_error);
    if (!link_error && !self.empty()) return self;
#endif
    std::error_code error;
    return std::filesystem::weakly_canonical(program, error);
}

void c100_default_environment(const char* name, const std::filesystem::path& value) {
    if (std::getenv(name) != nullptr) return;
    const std::string text = value.string();
#ifdef _WIN32
    if (_putenv((std::string(name) + "=" + text).c_str()) != 0)
#else
    if (setenv(name, text.c_str(), 0) != 0)
#endif
        throw std::runtime_error(std::string("cannot bind package asset ") + name);
}

// All runtime assets travel inside the submission next to the executable
// (bin/c100/).  Nothing is downloaded and no external directory is consulted
// unless the caller explicitly overrides it.
void c100_bind_package_assets(Options& options, const char* program) {
    std::vector<std::filesystem::path> candidates;
    if (const char* environment = std::getenv("C100_ASSET_DIR"); environment != nullptr) {
        candidates.emplace_back(environment);
    }
    const auto executable = c100_executable_path(program);
    candidates.push_back(executable.parent_path() / "c100");
    candidates.push_back(executable.parent_path().parent_path() / "c100");
    for (const auto& candidate : candidates) {
        if (!std::filesystem::is_regular_file(candidate / "far.bin")) continue;
        if (options.arch.empty()) options.arch = candidate;
        c100_default_environment("P32_ASSET", candidate / "far.bin");
#if C100_P44_CERTS
        c100_default_environment("P44_NEAR_ASSET", candidate / "near0.p44");
        c100_default_environment("P44_LINE_ASSET", candidate / "line_r1.bin");
#endif
        c100_default_environment("P45_LOWER_ASSET", candidate / "near_lower_dict.p45");
        c100_default_environment("P45_NEAR_NOMINAL_ASSET", candidate / "near_nominal.p45");
        return;
    }
    throw std::runtime_error("cannot locate the packaged c100 asset directory next to the executable");
}
#endif

} // namespace

int main(int argc, char** argv) {
#if defined(C100_CORE) && !defined(C100_DISPATCH_TARGET)
    c100::dispatch_x86_64_v3(argv);     // Linux: execv bin/estimate_v3 when the CPU allows; else returns
#endif
    try {
        Options options = parse_options(argc, argv);
#ifdef C100_CORE
        c100_bind_package_assets(options, argv[0]);
#endif
        const auto arch_directory = find_arch_directory(options, argv[0]);
        const auto model_path = find_model_file(options, argv[0]);
        const auto profile_path = find_profile_file(options, argv[0]);
        options.periodic_core_oracle =
            find_periodic_core_oracle_file(options, argv[0]);
        const bool use_traditional =
            options.mode == "traditional" ||
            (options.mode == "auto" && options.model.empty() &&
             (!profile_path.empty()
#ifdef P32_WIDE
              || std::getenv("P32_ASSET")!=nullptr
#endif
             ));
        const bool use_fast = options.mode == "fast" ||
                              (options.mode == "auto" && !use_traditional &&
                               !model_path.empty());
        if (use_traditional) {
            if (profile_path.empty()
#ifdef P32_WIDE
                && std::getenv("P32_ASSET")==nullptr
#endif
            ) {
                throw std::runtime_error(
                    "traditional mode requested but no profile index was found");
            }
            run_traditional(options, arch_directory, profile_path);
        } else if (use_fast) {
            if (!options.residual_model.empty()) {
                throw std::runtime_error(
                    "--residual-model is supported only in traditional mode");
            }
            if (model_path.empty()) {
                throw std::runtime_error("fast mode requested but no model file was found");
            }
            run_fast(options, arch_directory, model_path);
        } else {
            if (!options.residual_model.empty()) {
                throw std::runtime_error(
                    "--residual-model is supported only in traditional mode");
            }
            run_exact(options, arch_directory);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "estimate: error: " << error.what() << '\n';
        print_usage(std::cerr, argv[0]);
        return 2;
    }
}
