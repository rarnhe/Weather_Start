#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include <utility>
namespace mosaic {
using Column=uint32_t;
using Columns=std::vector<Column>;
// Column stride in physical pixels, including the inter-dot gap.
inline constexpr unsigned dot=2;
}
