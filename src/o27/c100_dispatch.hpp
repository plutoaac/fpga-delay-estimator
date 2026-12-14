#pragma once
// C100 instruction-set dispatch.
//
// The package carries two builds of the same source:
//   bin/estimate      baseline x86-64 (the entry point, runs on any x86-64 CPU)
//   bin/estimate_v3   -march=x86-64-v3 -DC100_DISPATCH_TARGET=1
// On Linux the baseline executable replaces itself (execv, same process, same
// arguments and environment) with estimate_v3 as its very first action when
// the CPU and the operating system support every x86-64-v3 feature.  CPU time
// before and after execv belongs to the same process.  Outputs are identical
// (same source; integer arithmetic only).  In every other case -- another
// system, a missing feature, a missing or non-executable estimate_v3, an execv
// failure, C100_DISPATCH=0 -- the baseline continues normally.
// C100_DISPATCHED=1 is set for the new image and prevents a second attempt.
#include <cstdlib>
#include <cstring>
#include <string>
#if (defined(__x86_64__) || defined(__i386__)) && (defined(__GNUC__) || defined(__clang__))
#include <cpuid.h>
#define C100_HAS_CPUID 1
#endif
#if defined(__linux__)
#include <unistd.h>
#endif

namespace c100 {

// Every feature of the x86-64-v3 level (which includes v2): CPUID bits plus
// operating-system support for the YMM register state (XGETBV).
inline bool cpu_supports_x86_64_v3() {
#if defined(C100_HAS_CPUID)
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (!__get_cpuid(1, &a, &b, &c, &d)) return false;
    const bool leaf1 = (c & (1U << 0)) &&      // SSE3
                       (c & (1U << 9)) &&      // SSSE3
                       (c & (1U << 12)) &&     // FMA
                       (c & (1U << 13)) &&     // CMPXCHG16B
                       (c & (1U << 19)) &&     // SSE4.1
                       (c & (1U << 20)) &&     // SSE4.2
                       (c & (1U << 22)) &&     // MOVBE
                       (c & (1U << 23)) &&     // POPCNT
                       (c & (1U << 27)) &&     // OSXSAVE
                       (c & (1U << 28)) &&     // AVX
                       (c & (1U << 29));       // F16C
    if (!leaf1) return false;
    unsigned xcr0_low = 0, xcr0_high = 0;
    __asm__ volatile("xgetbv" : "=a"(xcr0_low), "=d"(xcr0_high) : "c"(0));
    if ((xcr0_low & 0x6U) != 0x6U) return false;  // XMM and YMM state enabled by the OS
    if (!__get_cpuid_count(7, 0, &a, &b, &c, &d)) return false;
    if (!((b & (1U << 3)) && (b & (1U << 5)) && (b & (1U << 8)))) return false;   // BMI1, AVX2, BMI2
    if (!__get_cpuid(0x80000001U, &a, &b, &c, &d)) return false;
    return (c & (1U << 0)) && (c & (1U << 5));     // LAHF/SAHF in 64-bit mode, LZCNT (ABM)
#else
    return false;
#endif
}

#if !defined(C100_DISPATCH_TARGET)
// Called first thing in main().  Returns only when the baseline build runs.
inline void dispatch_x86_64_v3(char** argv) {
#if defined(__linux__) && defined(C100_HAS_CPUID)
    if (const char* flag = std::getenv("C100_DISPATCH"); flag != nullptr && std::strcmp(flag, "0") == 0) return;
    if (std::getenv("C100_DISPATCHED") != nullptr) return;
    if (!cpu_supports_x86_64_v3()) return;
    char self[4096];
    const ssize_t length = ::readlink("/proc/self/exe", self, sizeof(self) - 1);
    if (length <= 0 || static_cast<std::size_t>(length) >= sizeof(self) - 1) return;
    self[length] = '\0';
    std::string target(self);
    const auto slash = target.rfind('/');
    if (slash == std::string::npos) return;
    target.resize(slash + 1);
    target += "estimate_v3";
    if (::access(target.c_str(), X_OK) != 0) return;
    if (::setenv("C100_DISPATCHED", "1", 1) != 0) return;
    ::execv(target.c_str(), argv);
    ::unsetenv("C100_DISPATCHED");               // execv failed: stay on the baseline build
#else
    (void)argv;
#endif
}
#endif

}  // namespace c100
