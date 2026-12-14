#pragma once
#include "marquee.h"
#include "../shared/peer_set.h"
#include <winrt/Windows.UI.Xaml.Media.h>
#include <limits>
#include <vector>

namespace normal {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
struct Sample { TextBlock text{nullptr}; double y=0; };
inline void collect(DependencyObject const& n,Grid const& weather,std::vector<Sample>& samples,unsigned& budget) {
    if (!budget || !n) return;
    --budget;
    if (auto text=n.try_as<TextBlock>();text && watcher::visible(text) &&
        text.ActualHeight()>0 && !text.Text().empty())
        samples.push_back({text,watcher::bounds(text,weather).y});
    watcher::children(n,[&](auto const& child) { if (budget) collect(child,weather,samples,budget); });
}
class Row {
    TextBlock first, second;
    Marquee scroll;
    double width=0,height=0;
    bool configured=false,empty=true;
public:
    void attach(native_peer::PeerSet& peers) {
        for (auto const& t:{first,second}) {
            t.TextWrapping(TextWrapping::NoWrap);
            peers.append(t);
        }
    }
    void configure(std::wstring_view value,TextBlock const& sample,bool title,bool light) {
        const auto measured=value.empty()?std::wstring_view(L" "):value;
        bool changed=!configured || empty!=value.empty();
        for (auto const& t:{first,second}) {
            if (std::wstring_view(t.Text())!=measured) { t.Text(winrt::hstring(measured)); changed=true; }
            if (sample) {
                if (t.FontFamily()!=sample.FontFamily()) { t.FontFamily(sample.FontFamily()); changed=true; }
                if (t.FontSize()!=sample.FontSize()) { t.FontSize(sample.FontSize()); changed=true; }
                if (t.FontWeight().Weight!=sample.FontWeight().Weight) { t.FontWeight(sample.FontWeight()); changed=true; }
                if (t.FontStyle()!=sample.FontStyle()) { t.FontStyle(sample.FontStyle()); changed=true; }
                if (t.FontStretch()!=sample.FontStretch()) { t.FontStretch(sample.FontStretch()); changed=true; }
                if (t.Foreground()!=sample.Foreground()) t.Foreground(sample.Foreground());
            } else {
                const double size=title?12:11;
                if (t.FontSize()!=size) { t.FontSize(size); changed=true; }
                const uint8_t v=light?0:255;
                winrt::Windows::UI::Color c{static_cast<uint8_t>(title?255:179),v,v,v};
                auto brush=t.Foreground().try_as<Media::SolidColorBrush>();
                if (!brush || brush.Color()!=c) t.Foreground(Media::SolidColorBrush(c));
            }
        }
        if (!changed) return;
        empty=value.empty();
        // Natural measure first; give only our peers their own measured size.
        // This prevents the narrow native panel from truncating a marquee copy.
        first.ClearValue(FrameworkElement::WidthProperty());
        first.ClearValue(FrameworkElement::HeightProperty());
        const float inf=std::numeric_limits<float>::infinity();
        first.Measure({inf,inf});
        const auto size=first.DesiredSize();
        width=std::ceil(size.Width); height=std::ceil(size.Height);
        for (auto const& t:{first,second}) {
            native_peer::hide(t);
            if (layout::validSize(width,height)) { t.Width(width); t.Height(height); }
        }
        scroll.reset(); configured=true;
    }
    // Empty rows consume no vertical space; the remaining row keeps its own style.
    double lineHeight() const { return empty?0:height; }
    bool draw(watcher::Region const& region,double y,double dt) {
        if (empty) { native_peer::hide(first); native_peer::hide(second); return true; }
        if (!layout::validSize(width,height)) return false;
        auto row=region;
        row.area.y=y; row.area.height=height;
        // Do not advance until both native copies have received their new layout.
        // TextBlock ActualWidth/Height report fractional glyph metrics even
        // when Width/Height are integral. Allow the natural sub-DIP rounding,
        // but do not accept an old or substantially constrained arrangement.
        for (auto const& t:{first,second}) {
            if (!layout::validSize(t.ActualWidth(),t.ActualHeight()) ||
                std::abs(t.ActualWidth()-width)>1.0 || std::abs(t.ActualHeight()-height)>1.0) return false;
        }
        const double actualWidth=first.ActualWidth();
        const bool moving=scroll.advance(actualWidth,row.area.width,dt);
        const bool a=native_peer::placeClipped(first,row,row.area.x-scroll.offset,
            y+(height-first.ActualHeight())/2,actualWidth,first.ActualHeight());
        bool b=true;
        if (moving) b=native_peer::placeClipped(second,row,row.area.x+actualWidth+Marquee::gap-scroll.offset,
            y+(height-second.ActualHeight())/2,second.ActualWidth(),second.ActualHeight());
        else native_peer::hide(second);
        return a && b;
    }
};
class Renderer {
    Row title,message;
public:
    explicit Renderer(native_peer::PeerSet& peers) { title.attach(peers); message.attach(peers); }
    void configure(Grid const& weather,std::wstring_view t,std::wstring_view m) {
        std::vector<Sample> samples;
        unsigned budget=256;
        collect(weather,weather,samples,budget);
        std::stable_sort(samples.begin(),samples.end(),[](auto const& a,auto const& b){return a.y<b.y;});
        TextBlock a{nullptr},b{nullptr};
        if (!samples.empty()) {
            a=samples.front().text;
            for (auto const& s:samples) if (s.y>samples.front().y+2) { b=s.text; break; }
        }
        const bool light=weather.ActualTheme()==ElementTheme::Light;
        title.configure(t,a,true,light); message.configure(m,b,false,light);
    }
    bool draw(watcher::Region const& region,double dt) {
        const double total=title.lineHeight()+message.lineHeight();
        if (total>region.area.height || total<=0 || region.area.width<=0) return false;
        const double y=region.area.y+(region.area.height-total)/2;
        const bool a=title.draw(region,y,dt);
        const bool b=message.draw(region,y+title.lineHeight(),dt);
        return a && b;
    }
};
}
