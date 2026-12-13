#pragma once
#include <cmath>
#include <algorithm>
namespace normal {
struct Marquee {
    double offset=0;
    static constexpr double gap=16, speed=24; // DIPs, DIPs/second
    void reset() { offset=0; }
    bool advance(double textWidth,double viewport,double seconds) {
        if (textWidth<=viewport || viewport<=0) { reset(); return false; }
        offset=std::fmod(offset+speed*(std::max)(0.0,seconds),textWidth+gap);
        return true;
    }
};
}
