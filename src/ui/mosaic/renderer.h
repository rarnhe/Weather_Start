#pragma once
#include "raster.h"
#include "../shared/strip.h"
#include <winrt/Windows.UI.Xaml.Shapes.h>

namespace mosaic {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

// Store geometry in DIPs. Each lit bit still describes a 2x2 physical pixel dot.
inline Media::GeometryGroup geometry(Columns const& data,unsigned pitch,double scale) {
    Media::GeometryGroup group;
    const auto children=group.Children();
    const float side=static_cast<float>(dot/scale);
    for (size_t x=0;x<data.size();++x) {
        for (unsigned y=0;y<rows;++y) {
            if (!(data[x]&(1u<<y))) continue;
            Media::RectangleGeometry rect;
            rect.Rect({static_cast<float>(x*dot/scale),static_cast<float>(y*pitch/scale),side,side});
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
    unsigned pitch=0;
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
        data=encode(text);
        cachedScale=0;
    }
    bool draw(watcher::Region const& region,double dt) {
        const auto width=region.area.width,height=region.area.height,scale=region.scale;
        const double pixels=height*scale;
        if (pixels<rows*dot || width*scale<dot || data.empty()) return false;
        const unsigned nextPitch=pixels>=48?4:pixels>=30?3:2;
        const auto count=static_cast<size_t>((std::min)(4096.0,std::floor(width*scale/dot)));
        if (!count) return false;
        const double period=data.size()*dot/scale;
        const double w=count*dot/scale,h=rows*nextPitch/scale;
        if (pitch!=nextPitch || cachedScale!=scale) {
            for (auto const& path:{first,second}) {
                path.Width(period);
                path.Height(h);
                path.Data(geometry(data,nextPitch,scale));
            }
            pitch=nextPitch;
            cachedScale=scale;
        }
        const double y=std::floor((pixels-rows*pitch)/2)/scale;
        return strip.draw(region,region.area.y+y,w,h,period,
                          motion::Loop::dots(period,static_cast<int32_t>(data.size())),dt);
    }
};
}
