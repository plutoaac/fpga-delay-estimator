// Complete existing-batch compute CPU probe. No row/tile timing or sampling.
#pragma once
#ifndef R212_BATCH_COMPUTE_CPU_PROBE_V1
#define R212_BATCH_COMPUTE_CPU_PROBE_V1 0
#endif
#if R212_BATCH_COMPUTE_CPU_PROBE_V1 != 0 && R212_BATCH_COMPUTE_CPU_PROBE_V1 != 1
#error "R212_BATCH_COMPUTE_CPU_PROBE_V1 must be 0 or 1"
#endif
#if R212_BATCH_COMPUTE_CPU_PROBE_V1
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#if !defined(__linux__) || !defined(CLOCK_PROCESS_CPUTIME_ID)
#error "Linux CLOCK_PROCESS_CPUTIME_ID required; no clock-domain fallback"
#endif
#if !defined(C100_CORE) || !defined(P43_COMPACT_STREAM) || !defined(P43_PIPELINE) || !defined(P44_ROW_LEASES) || !defined(P49_SPLIT_CONSUME) || !C100_FIELD_PIPELINE
#error "batch CPU probe requires the retained compact field pipeline and split consume"
#endif
#if defined(P13_PHASE_PROFILE) || defined(P14_INPUT_PROFILE) || defined(P15_TRACE)
#error "do not combine batch CPU probe with legacy profiling"
#endif
#if (defined(R212_GATED_CPU_PROBE_V1) && R212_GATED_CPU_PROBE_V1) || (defined(R212_UNIFIED_QUERY_DIAG_V1) && R212_UNIFIED_QUERY_DIAG_V1) || (defined(R212_UNIFIED_QUERY_WALL_DIAG_V2) && R212_UNIFIED_QUERY_WALL_DIAG_V2)
#error "do not combine batch CPU probe with another diagnostic"
#endif
static_assert(__GNUC__==11 && __cplusplus==201703L,"GCC11/C++17 diagnostic");

namespace batch_compute_cpu_probe {
struct Clock {
    std::uint64_t calls=0,failures=0,backwards=0,last=0;
    bool ok=true;
};
// Reuses the accepted gated_cpu_probe tick mechanics, with explicit state.
// Failed reads retain the last same-domain tick; the diagnostic is invalidated.
inline std::uint64_t tick(Clock& c) noexcept {
    ++c.calls;const int saved_errno=errno;timespec ts{};
    const int status=clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&ts);errno=saved_errno;
    if(status||ts.tv_sec<0||ts.tv_nsec<0||ts.tv_nsec>=1000000000L){
        ++c.failures;c.ok=false;return c.last;
    }
    const auto value=std::uint64_t(ts.tv_sec)*1000000000ULL+std::uint64_t(ts.tv_nsec);
    if(value<c.last){++c.backwards;c.ok=false;}
    c.last=value;return value;
}
struct State {
    Clock clock{};
    std::uint64_t start=0,end=0;
    std::uint64_t entries=0,completed=0,incomplete=0;
    std::uint64_t attempted_rows=0,computed_rows=0,emitted_rows=0,emitted_batches=0;
    std::uint64_t empty_flushes=0,active_scopes=0,accounting_errors=0;
    std::uint64_t queries=0,field_rows=0,field_batches=0;
    std::int64_t compute_raw_ns=0;
    bool closed=false,committed=false,reported=false,field_active=false;
};
static_assert(sizeof(State)<=224,"bounded batch probe state; no request data");
class ComputeScope;
class Session {
    friend class ComputeScope;
    State state_{};
    void close(bool committed) noexcept {
        if(state_.closed){++state_.accounting_errors;return;}
        state_.end=tick(state_.clock);
        state_.closed=true;state_.committed=committed;
    }
  public:
    Session() noexcept {state_.start=tick(state_.clock);}
    Session(const Session&)=delete;Session& operator=(const Session&)=delete;
    ~Session() noexcept {
        if(!state_.closed)close(false);
        if(!state_.reported)report();
    }
    void emitted(std::size_t count,std::uint64_t query_delta) noexcept {
        if(query_delta!=count)++state_.accounting_errors;
        if(count){++state_.emitted_batches;state_.emitted_rows+=query_delta;}
    }
    // Only the successful original final output commit reaches this point.
    void finish(std::uint64_t queries,std::uint64_t field_rows,
                std::uint64_t field_batches,bool field_active) noexcept {
        close(true);
        state_.queries=queries;state_.field_rows=field_rows;
        state_.field_batches=field_batches;state_.field_active=field_active;
    }
    // Normal call is after the original query CPU capture/log and native logs.
    // Exceptional destruction emits finished:false if stack unwinding occurs.
    void report() noexcept {
        if(state_.reported)return;
        state_.reported=true;
        const auto& s=state_;const auto& c=s.clock;
        const auto total=static_cast<std::int64_t>(s.end)-static_cast<std::int64_t>(s.start);
        const auto rest=total-s.compute_raw_ns;
        const bool counts=s.closed&&s.entries==s.completed+s.incomplete&&
            c.calls==2*s.entries+2&&s.active_scopes==0&&s.accounting_errors==0;
        const bool coverage=s.committed&&s.incomplete==0&&s.field_active&&
            s.attempted_rows==s.computed_rows&&s.computed_rows==s.emitted_rows&&
            s.emitted_rows==s.queries&&s.queries==s.field_rows&&
            s.entries==s.completed&&s.completed==s.emitted_batches&&
            s.completed==s.field_batches;
        const bool intervals=total>=0&&s.compute_raw_ns>=0&&rest>=0;
        const bool valid=counts&&coverage&&intervals&&c.ok;
        const int saved_errno=errno;
        std::fprintf(stderr,
            "[batch-compute-cpu-probe-v1] {\"clock\":\"CLOCK_PROCESS_CPUTIME_ID\","
            "\"finished\":%s,\"diagnostic_valid\":%s,\"queries\":%llu,"
            "\"entries\":%llu,\"completed\":%llu,\"incomplete\":%llu,"
            "\"attempted_rows\":%llu,\"computed_rows\":%llu,\"emitted_rows\":%llu,"
            "\"emitted_batches\":%llu,\"empty_flushes\":%llu,\"active_scopes\":%llu,"
            "\"field_active\":%s,\"field_rows\":%llu,\"field_batches\":%llu,"
            "\"compute_raw_cpu_ns\":%lld,\"compact_total_raw_cpu_ns\":%lld,\"rest_raw_cpu_ns\":%lld,"
            "\"clock_calls\":%llu,\"clock_failures\":%llu,\"clock_backwards\":%llu,"
            "\"clock_ok\":%s,\"accounting_errors\":%llu,\"scope_accounting_ok\":%s,"
            "\"all_rows_covered\":%s,\"intervals_ok\":%s,\"state_bytes\":%llu,"
            "\"sampled\":false,\"calibration_subtracted\":false,\"raw_overhead_retained\":true,"
            "\"ordinary_program_CPU_share\":false,\"numeric_family\":\"N_noRow2_R137_stage\","
            "\"scope\":\"compact_branch_before_setup_through_final_commit\","
            "\"original_query_boundary_equal\":false}\n",
            s.committed?"true":"false",valid?"true":"false",(unsigned long long)s.queries,
            (unsigned long long)s.entries,(unsigned long long)s.completed,(unsigned long long)s.incomplete,
            (unsigned long long)s.attempted_rows,(unsigned long long)s.computed_rows,(unsigned long long)s.emitted_rows,
            (unsigned long long)s.emitted_batches,(unsigned long long)s.empty_flushes,(unsigned long long)s.active_scopes,
            s.field_active?"true":"false",(unsigned long long)s.field_rows,(unsigned long long)s.field_batches,
            (long long)s.compute_raw_ns,(long long)total,(long long)rest,
            (unsigned long long)c.calls,(unsigned long long)c.failures,(unsigned long long)c.backwards,
            c.ok?"true":"false",(unsigned long long)s.accounting_errors,counts?"true":"false",
            coverage?"true":"false",intervals?"true":"false",(unsigned long long)sizeof(State));
        errno=saved_errno;
    }
};
class ComputeScope {
    Session& session_;
    std::uint64_t rows_=0,start_=0;
    bool active_=false;
    void close(bool completed) noexcept {
        if(!active_)return;
        auto& s=session_.state_;
        const auto end=tick(s.clock);
        s.compute_raw_ns+=static_cast<std::int64_t>(end)-static_cast<std::int64_t>(start_);
        if(completed){++s.completed;s.computed_rows+=rows_;}else ++s.incomplete;
        if(s.active_scopes!=1)++s.accounting_errors;
        if(s.active_scopes)--s.active_scopes;
        active_=false;
    }
  public:
    ComputeScope(Session& session,std::size_t rows) noexcept : session_(session),rows_(rows) {
        auto& s=session_.state_;
        if(!rows){++s.empty_flushes;return;}
        ++s.entries;s.attempted_rows+=rows;
        if(s.active_scopes++!=0||s.closed)++s.accounting_errors;
        active_=true;start_=tick(s.clock);
    }
    ComputeScope(const ComputeScope&)=delete;ComputeScope& operator=(const ComputeScope&)=delete;
    void finish() noexcept {close(true);}
    ~ComputeScope() noexcept {close(false);}
};
} // namespace batch_compute_cpu_probe
#endif
