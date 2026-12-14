#pragma once
#include "fast_mm45_capsule_mode.hpp"
// Retain the inherited post-Row2 Q tradeoff. Omit the final prepare/apply
// pair and its unused startup cost/min owner. Explicit One2 API calls lazily
// construct that owner; Capsule, Descriptor and Context remain unchanged.
#ifndef R212_OMIT_FINAL_ONE2
#define R212_OMIT_FINAL_ONE2 0
#endif
#if R212_OMIT_FINAL_ONE2 != 0 && R212_OMIT_FINAL_ONE2 != 1
#error "R212_OMIT_FINAL_ONE2 must be 0 or 1"
#endif
#if R212_OMIT_FINAL_ONE2 && !FAST_MM45_CAPSULE
#error "R212_OMIT_FINAL_ONE2 requires FAST_MM45_CAPSULE=1"
#endif
