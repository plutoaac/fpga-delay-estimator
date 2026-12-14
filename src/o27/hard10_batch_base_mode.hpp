#pragma once
// Base family: original F11/S3 max(B0, certified L), not full Q or N.
// Only remove the forced scalar continuation for validated pipeline lanes.
// Optional CHEAP_SPINE_CAP below creates a new F11+physical-cap family.
#ifndef R212_HARD10_BATCH_BASE
#define R212_HARD10_BATCH_BASE 0
#endif
static_assert(R212_HARD10_BATCH_BASE==0 || R212_HARD10_BATCH_BASE==1,
              "hard10 batch-base mode");
#ifndef R212_HARD10_CHEAP_SPINE_CAP
#define R212_HARD10_CHEAP_SPINE_CAP 0
#endif
static_assert(R212_HARD10_CHEAP_SPINE_CAP==0 || R212_HARD10_CHEAP_SPINE_CAP==1,
              "hard10 cheap-spine-cap mode");
static_assert(!R212_HARD10_CHEAP_SPINE_CAP || R212_HARD10_BATCH_BASE,
              "cheap cap candidate requires the frozen batch-base family");
#ifndef R212_HARD10_TINY12
#define R212_HARD10_TINY12 0
#endif
static_assert(R212_HARD10_TINY12==0 || R212_HARD10_TINY12==1,"Tiny12 fixed mode");
static_assert(!R212_HARD10_TINY12 || R212_HARD10_CHEAP_SPINE_CAP,"Tiny12 requires unchanged F11 plus cheap U");
#ifndef R212_HARD10_TINY12_FULL_CAP
#define R212_HARD10_TINY12_FULL_CAP 0
#endif
static_assert(R212_HARD10_TINY12_FULL_CAP==0 || R212_HARD10_TINY12_FULL_CAP==1,
              "frozen Tiny12 plus full physical cap fixed mode");
#ifndef R212_HARD10_TINY12_TARGET_CAP
#define R212_HARD10_TINY12_TARGET_CAP 0
#endif
#ifndef R212_HARD10_TINY12_TARGET_FEATURE
#define R212_HARD10_TINY12_TARGET_FEATURE 0
#endif
static_assert(R212_HARD10_TINY12_TARGET_FEATURE==0 || R212_HARD10_TINY12_TARGET_FEATURE==1,
              "Tiny12 target-upper feature schema4 mode");
static_assert(!R212_HARD10_TINY12_TARGET_FEATURE || R212_HARD10_TINY12_TARGET_CAP,
              "schema4 requires the mature target-Qargmin owner and prepared route");
#ifndef R212_HARD10_TARGET_MIN_PREPARED
#define R212_HARD10_TARGET_MIN_PREPARED 0
#endif
#ifndef R212_HARD10_TARGET_MIN_UNARY
#define R212_HARD10_TARGET_MIN_UNARY 0
#endif
#ifndef R212_HARD10_LAZY_CHEAP_U
#define R212_HARD10_LAZY_CHEAP_U 0
#endif
static_assert(R212_HARD10_LAZY_CHEAP_U==0 || R212_HARD10_LAZY_CHEAP_U==1,"lazy cheap-U fixed mode");
static_assert(!R212_HARD10_LAZY_CHEAP_U ||
              (R212_HARD10_CHEAP_SPINE_CAP && R212_HARD10_BATCH_BASE && !R212_HARD10_TINY12),
              "lazy cheap U is a traditional-only profile; Tiny keeps uncensored U");
#ifndef R212_HARD10_CHEAP_U_TMIN
#define R212_HARD10_CHEAP_U_TMIN 0
#endif
static_assert(R212_HARD10_CHEAP_U_TMIN==0 || R212_HARD10_CHEAP_U_TMIN==1,"fixed cheap-U Tmin cap mode");
static_assert(!R212_HARD10_CHEAP_U_TMIN || (R212_HARD10_LAZY_CHEAP_U && !R212_HARD10_TINY12),
              "thresholded cap is traditional lazy-U only, never a Tiny U feature");

#ifndef R212_HARD10_FULL_ROW2_UNARY
#define R212_HARD10_FULL_ROW2_UNARY 0
#endif
static_assert(R212_HARD10_FULL_ROW2_UNARY==0 || R212_HARD10_FULL_ROW2_UNARY==1,"full physical Row2 unary mode");
static_assert(!R212_HARD10_FULL_ROW2_UNARY ||
              (R212_HARD10_BATCH_BASE && R212_HARD10_CHEAP_SPINE_CAP &&
               ((R212_HARD10_LAZY_CHEAP_U && !R212_HARD10_TINY12) || R212_HARD10_TINY12_FULL_CAP)),
              "full Row2 unary requires the traditional or frozen Tiny cap profile");
#ifndef R212_HARD10_TRUE_INTERVAL_LIFT
#define R212_HARD10_TRUE_INTERVAL_LIFT 0
#endif
static_assert(R212_HARD10_TRUE_INTERVAL_LIFT==0 || R212_HARD10_TRUE_INTERVAL_LIFT==1,"fixed true-interval lift mode");
static_assert(!R212_HARD10_TRUE_INTERVAL_LIFT || R212_HARD10_FULL_ROW2_UNARY,
              "fixed interval rule requires uncensored full physical Row2");
static_assert(!R212_HARD10_TINY12_FULL_CAP ||
              (R212_HARD10_TINY12 && R212_HARD10_FULL_ROW2_UNARY &&
               !R212_HARD10_LAZY_CHEAP_U && !R212_HARD10_CHEAP_U_TMIN && !R212_HARD10_TRUE_INTERVAL_LIFT),
              "Tiny full cap preserves uncensored cheap-U inputs and has no interval lift");

static_assert(R212_HARD10_TINY12_TARGET_CAP==0 || R212_HARD10_TINY12_TARGET_CAP==1,"fixed frozen Tiny target cap");
static_assert(!R212_HARD10_TINY12_TARGET_CAP ||
    (R212_HARD10_TINY12 && R212_HARD10_TARGET_MIN_PREPARED && R212_HARD10_TARGET_MIN_UNARY &&
     !R212_HARD10_FULL_ROW2_UNARY && !R212_HARD10_TINY12_FULL_CAP &&
     !R212_HARD10_CHEAP_U_TMIN && !R212_HARD10_LAZY_CHEAP_U && !R212_HARD10_TRUE_INTERVAL_LIFT),
    "Tiny target cap retains original uncensored cheap U; one target cache, no FullH or lift");
