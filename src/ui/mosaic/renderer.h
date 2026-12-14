#pragma once
#include "directwrite.h"
#include "../shared/strip.h"
#include <winrt/Windows.UI.Xaml.Shapes.h>

namespace mosaic {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

inline Media::GeometryGroup geometry(Columns const& data,unsigned lines,double height,double scale) {
    Media::GeometryGroup group;
    const auto children=group.Children();
    const double pitch=height/lines;
    const float size=static_cast<float>(0.85*(std::min)(dot/scale,pitch));
    for (size_t x=0;x<data.size();++x) {
        for (unsigned y=0;y<lines;++y) {
            if (!(data[x]&(Column{1}<<y))) continue;
            Media::RectangleGeometry rect;
            rect.Rect({static_cast<float>(x*dot/scale),static_cast<float>(y*(height-size)/(lines-1)),size,size});
            children.Append(rect);
        }
    }
    return group;
}

class Renderer {
    motion::Strip strip;
    Shapes::Path first,second;
    Columns data;
    double cachedScale=0;
    std::wstring value;
    double cachedHeight=0;
public:
    explicit Renderer(native_peer::PeerSet& peers) {
        strip.attach(peers,first,second);
        Media::SolidColorBrush white(winrt::Windows::UI::Color{255,255,255,255});
        for (auto const& path:{first,second}) {
            path.Stretch(Media::Stretch::None);
            path.Fill(white);
        }
    }
    void hide() { strip.hide(); }
    bool animated() const { return strip.animated(); }
    void configure(std::wstring_view text) {
        strip.hide();
        value=text;
        cachedScale=0;
    }
    bool draw(watcher::Region const& region,double dt) {
        auto band=region;
        if (region.sharedOverlay) {
            // Use the taskbar canvas, not the weather button's inner height.
            auto box=region.area;
            box.y=0;
            box.height=region.host.ActualHeight();
            if (box.height<=0) return false;
            auto clipped=watcher::finishRegion(region.host,box);
            if (!clipped) return false;
            // Apply the DIP margin after physical pixel snapping (e.g. 125%).
            box.y=inset;
            box.height-=2*inset;
            auto inner=layout::intersect(box,clipped->area);
            if (!inner) return false;
            band.area=*inner;
        } else {
            band.area.y+=inset;
            band.area.height-=2*inset;
        }
        const double scale=region.scale,h=band.area.height;
        if (h*scale<20 || band.area.width*scale<dot) return false;
        const unsigned lines=gridRows(h,scale);
        const double w=std::floor(band.area.width*scale/dot)*dot/scale;
        const bool rebuild=cachedHeight!=h || cachedScale!=scale;
        if (rebuild) data=encodeAlpha(value,lines);
        if (data.empty()) return false;
        const double period=data.size()*dot/scale;
        if (rebuild) {
            for (auto const& path:{first,second}) {
                path.Width(period);
                path.Height(h);
                path.Data(geometry(data,lines,h,scale));
            }
            cachedHeight=h;
            cachedScale=scale;
        }
        return strip.draw(band,band.area.y,w,h,period,
                          motion::Loop::dots(period,static_cast<int32_t>(data.size())),dt);
    }
};
}
