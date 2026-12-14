#pragma once
#include "fast_mm45_capsule_mode.hpp"

// One numeric experiment. Default0 is the complete mature parent.
#ifndef R212_OMIT_TARGET_LOCAL_LINE
#define R212_OMIT_TARGET_LOCAL_LINE 0
#endif
#if R212_OMIT_TARGET_LOCAL_LINE != 0 && R212_OMIT_TARGET_LOCAL_LINE != 1
#error "R212_OMIT_TARGET_LOCAL_LINE must be 0 or 1"
#endif

// Qualification only: retain the parent's original batch planning/redirect,
// but return the original scalar body's descriptor before the added donor.
// Compare its complete normal output with omission1/reference0. This mode is
// not a speed candidate and must never generate production PGO feedback.
#ifndef R212_TARGET_DONOR_SCALAR_REFERENCE
#define R212_TARGET_DONOR_SCALAR_REFERENCE 0
#endif
#if R212_TARGET_DONOR_SCALAR_REFERENCE != 0 && R212_TARGET_DONOR_SCALAR_REFERENCE != 1
#error "R212_TARGET_DONOR_SCALAR_REFERENCE must be 0 or 1"
#endif
#if R212_TARGET_DONOR_SCALAR_REFERENCE && !R212_OMIT_TARGET_LOCAL_LINE
#error "donor scalar reference requires donor omission1"
#endif
#if R212_OMIT_TARGET_LOCAL_LINE && (!FAST_MM45_CAPSULE || !C100_CORE || !C100_UNIFIED_COST_OWNER || \
    !C100_BATCH_NORMALIZED || !C100_BATCH_PREPARE_SUPPORTED || !C100_FIELD_PIPELINE || \
    !C100_BATCH_CORRECTION_PLAN || !C100_COEFF16_BIASED || !C100_MANDATORY_CUT || \
    !C100_VERTICAL_PORT_STATE || !C100_VERTICAL_KEEP_BASE || !C100_NEAR_WINNER_STATE || \
    !C100_NEAR_WINNER_LINE_EXCESS || !C100_GEOMETRY_COMPUTE)
#error "donor omission requires the complete frozen MM45 unified parent profile"
#endif

// No runtime switch, counter, request annotation, or extra persistent storage.
#define R212_TARGET_DONOR_BATCH_REPAIR (!R212_OMIT_TARGET_LOCAL_LINE || R212_TARGET_DONOR_SCALAR_REFERENCE)
