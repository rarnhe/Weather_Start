#include "../src/ui/watcher/weather_state.h"
#include "../src/ui/watcher/gap_stability.h"
#include "../src/ui/mosaic/columns.h"
#include "../src/ui/normal/marquee.h"
#include <iostream>
#include <limits>
#include <string_view>

int main(int argc, char** argv) {
    using namespace layout;
    const std::string_view scenario=argc==2?argv[1]:"";
    if (scenario=="gap-stability") {
        GapStability gate;
        auto now=GapClock::now();
        GapReading r{{10,4,136,40},{515.5,4,48,40},0,0,48,515.5,369.5,1};
        if (gate.observe(r,now) || gate.samples()!=1 || expansionWidth(r)!=513) return 40;
        for (int i=1;i<=4;++i) if (gate.observe(r,now+std::chrono::milliseconds(i*50))) return 41;
        auto moving=r;moving.start.x+=20;moving.proposedWidth+=20;moving.gap+=20;
        if (gate.observe(moving,now+std::chrono::milliseconds(225)) || gate.samples()!=1) return 42;
        now+=std::chrono::milliseconds(250);
        for (int i=0;i<3;++i) if (gate.observe(r,now+std::chrono::milliseconds(i*250))) return 43;
        if (!gate.observe(r,now+std::chrono::milliseconds(750)) || gate.samples()!=4) return 44;
        auto drift=r;drift.start.x+=0.6;drift.proposedWidth+=0.6;drift.gap+=0.6;
        if (gate.observe(drift,now+std::chrono::milliseconds(800)) || gate.samples()!=1) return 45;
        if (gate.observe({},now+std::chrono::seconds(1)) || gate.samples()) return 46;
        return 0;
    }
    if (scenario=="left-gap") {
        auto gap=leftTaskGap({240,0,136,48},{88,4,40,40},{0,0,400,48});
        if (!gap || gap->x!=128 || gap->width!=112 || gap->height!=48) return 47;
        if (leftTaskGap({240,0,136,48},{220,4,40,40},{0,0,400,48}) ||
            leftTaskGap({240,0,136,48},{88,50,40,40},{0,0,400,48})) return 48;
        GapReading a{{240,0,136,48},{88,4,40,40},240,0,48,112,112,1,GapSide::leftOfWeather};
        auto b=a;b.side=GapSide::rightOfWeather;
        return a.valid() && !a.matches(b)?0:49;
    }
    if (scenario=="gap") {
        auto gap=clearGap({0,4,136,40},{240,4,48,40},{0,0,136,48},{0,0,320,48});
        if (!gap || gap->x!=136 || gap->width!=104 || gap->height!=48) return 20;
        if (clearGap({100,4,136,40},{0,4,48,40},{0,0,136,48},{0,0,320,48}) ||
            clearGap({0,4,136,40},{120,4,48,40},{0,0,136,48},{0,0,320,48}) ||
            clearGap({0,4,136,40},{240,50,48,40},{0,0,136,48},{0,0,320,48})) return 21;
        auto plan=panelPlan({4,4,136,40},{240,4,48,40},{0,0,136,48});
        if (!plan || plan->gap!=100 || plan->width!=240 ||
            panelPlan({0,4,136,40},{120,4,48,40},{0,0,136,48})) return 32;
        auto clipped=intersect(*gap,{150,0,40,48});
        return clipped && clipped->x==150 && clipped->width==40?0:22;
    }
    if (scenario=="marquee") {
        normal::Marquee m;
        if (m.advance(40,50,1) || m.offset!=0) return 23;
        if (!m.advance(100,50,0.5) || m.offset!=12) return 24;
        if (!m.advance(100,50,5) || std::abs(m.offset-16)>0.001) return 25;
        return !m.advance(100,100,1) && m.offset==0?0:26;
    }
    if (scenario=="mosaic") {
        using namespace mosaic;
        Columns cols;
        appendGlyph(cols,{1,2}); appendGlyph(cols,{0xffff});
        if (cols!=Columns{1,0,2,0,0,mask,0}) return 27;
        Ring r; r.set(cols);
        if (r.advance(8,1) || r.at(0,8)!=1 || r.at(7,8)!=0) return 28;
        if (!r.advance(3,0.1) || r.offset()!=1 || r.at(0,3)!=0 || r.at(1,3)!=2) return 29;
        if (!r.advance(3,0.6) || r.offset()!=0 || r.at(0,3)!=1) return 30;
        if (!r.advance(3,0.1) || !r.advance(8,0) || r.offset()!=0) return 31;
        return 0;
    }
    if (argc==2 && std::string_view(argv[1])=="placement") {
        Box button{-12,0,216,48}, weather{4,4,136,40};
        auto right=besideWeather(button,weather,42,18);
        if (!right || right->x!=146 || right->y!=15 || !fits(*right,button)) return 11;
        if (besideWeather({0,0,152,48},weather,42,18)) return 12;
        if (besideWeather(button,weather,42,64) || besideWeather(button,weather,0,18)) return 13;
        auto centered=besideWeather({-32,0,216,48},{8,4,136,40},36,16);
        if (!centered || centered->x!=148 ||
            besideWeather({-32,0,216,48},{8,4,136,40},39,16)) return 15;
        auto rich=richPeerRegion(button,weather);
        if (!rich || rich->x!=146 || rich->width!=58 || rich->height!=48 ||
            rich->x+rich->width!=button.x+button.width ||
            richPeerRegion({0,0,146,48},{4,4,136,40}) ||
            richPeerRegion({0,0,145,48},{4,4,136,40})) return 16;
        weather.x=120;
        if (besideWeather(button,weather,42,18)) return 14;
        return 0;
    }
    Stability gate;
    WeatherSample sample{216,48,152,48,136,40,2,0,0,2,2};
    if (gate.observe({})!=Readiness::waiting) return 1;
    for (int i=0; i<3; ++i) if (gate.observe(sample)!=Readiness::measuring) return 2;
    sample.gridWidth+=1;
    for (int i=0; i<3; ++i) if (gate.observe(sample)!=Readiness::measuring) return 3;
    if (gate.observe(sample)!=Readiness::ready) return 4;
    ++sample.children;
    if (gate.observe(sample)!=Readiness::measuring) return 5;
    sample.measuredCards=0;
    if (gate.observe(sample)!=Readiness::waiting) return 6;
    sample.measuredCards=1;
    for (int i=0; i<3; ++i) if (gate.observe(sample)!=Readiness::measuring) return 7;
    sample.width=std::numeric_limits<double>::quiet_NaN();
    if (gate.observe(sample)!=Readiness::waiting) return 8;
    gate.reset();
    std::cout<<"Stable layout requires four consecutive measured samples.\n";
}
