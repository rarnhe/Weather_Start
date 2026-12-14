#pragma once
#include <vector>
#include <cstdint>
#include <cstddef>
#include <cmath>
#include <algorithm>
#include <utility>
namespace mosaic {
using Column=uint16_t;
inline constexpr unsigned rows=10, dot=2, rowPitch=4, bitmapHeight=rows*rowPitch;
inline constexpr Column mask=(1u<<rows)-1;
using Columns=std::vector<Column>;
// Each stored column is 2 physical pixels. A blank column separates dots;
// the additional blank column between glyphs is exactly 2 physical pixels.
inline void appendGlyph(Columns& out,Columns const& glyph) {
    if (!out.empty()) out.push_back(0);
    for (auto bits:glyph) { out.push_back(bits&mask); out.push_back(0); }
}
class Ring {
    Columns data;
    size_t head=0;
    double elapsed=0;
public:
    void set(Columns value) { data=std::move(value); head=0; elapsed=0; }
    Columns const& columns() const { return data; }
    size_t size() const { return data.size(); }
    size_t offset() const { return head; }
    bool advance(size_t viewport,double seconds) {
        if (!viewport || data.size()<=viewport) {
            const bool changed=head!=0; head=0; elapsed=0; return changed;
        }
        elapsed+=(std::max)(0.0,seconds);
        const auto steps=static_cast<size_t>((elapsed+1e-9)/0.1);
        if (!steps) return false;
        elapsed=(std::max)(0.0,elapsed-steps*0.1);
        head=(head+steps)%data.size();
        return true;
    }
    Column at(size_t column,size_t viewport) const {
        if (data.empty()) return 0;
        if (data.size()<=viewport) return column<data.size()?data[column]:0;
        return data[(head+column)%data.size()];
    }
};
}
