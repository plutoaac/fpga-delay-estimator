#pragma once
// Same public geometries: complete U2 or metadata-only MM45 context prepares them.
#include "../jog2_runtime_v1/grouped.hpp"
namespace one2_7590 {
struct Prepared {
    column_transfer::NormalizedQuery query;
    std::array<jog2_runtime_grouped::Geometry,8> source,target;
};
}
