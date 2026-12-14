#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include <utility>
namespace mosaic {
using Column=uint32_t;
inline constexpr unsigned rows=10, dot=2;
inline constexpr Column mask=(1u<<rows)-1;
using Columns=std::vector<Column>;
// Each stored column is 2 physical pixels. A blank column separates dots;
// the additional blank column between glyphs is exactly 2 physical pixels.
inline void appendGlyph(Columns& out,Columns const& glyph) {
    if (!out.empty()) out.push_back(0);
    for (auto bits:glyph) { out.push_back(bits&mask); out.push_back(0); }
}
}
