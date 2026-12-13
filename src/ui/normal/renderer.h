#pragma once
#include "marquee.h"
#include "../geometry/gap_sensor.h"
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
    if (auto text=n.try_as<TextBlock>();text && geometry::visible(text) &&
        text.ActualHeight()>0 && !text.Text().empty())
        samples.push_back({text,geometry::bounds(text,weather).y});
    for (int i=0;i<Media::VisualTreeHelper::GetChildrenCount(n) && budget;++i)
        collect(Media::VisualTreeHelper::GetChild(n,i),weather,samples,budget);
}
inline void left(UIElement const& e,double x) {
    if (Canvas::GetLeft(e)!=x) Canvas::SetLeft(e,x);
}
inline void top(UIElement const& e,double y) {
    if (Canvas::GetTop(e)!=y) Canvas::SetTop(e,y);
}
class Row {
    TextBlock first, second;
    Marquee scroll;
    double width=0,height=0;
public:
    void attach(Canvas const& canvas) {
        for (auto const& t:{first,second}) {
            t.TextWrapping(TextWrapping::NoWrap);
            t.IsHitTestVisible(false);
            canvas.Children().Append(t);
        }
    }
    void configure(std::wstring_view value,TextBlock const& sample,bool title,bool light) {
        auto old=first.Text();
        const auto measured=value.empty()?std::wstring_view(L" "):value;
        if (first.Visibility()!=Visibility::Visible) first.Visibility(Visibility::Visible);
        for (auto const& t:{first,second}) {
            if (std::wstring_view(t.Text())!=measured) t.Text(winrt::hstring(measured));
            if (sample) {
                if (t.FontFamily()!=sample.FontFamily()) t.FontFamily(sample.FontFamily());
                if (t.FontSize()!=sample.FontSize()) t.FontSize(sample.FontSize());
                if (t.FontWeight().Weight!=sample.FontWeight().Weight) t.FontWeight(sample.FontWeight());
                if (t.FontStyle()!=sample.FontStyle()) t.FontStyle(sample.FontStyle());
                if (t.FontStretch()!=sample.FontStretch()) t.FontStretch(sample.FontStretch());
                if (t.Foreground()!=sample.Foreground()) t.Foreground(sample.Foreground());
            } else {
                t.FontSize(title?12:11);
                const uint8_t v=light?0:255;
                winrt::Windows::UI::Color c{static_cast<uint8_t>(title?255:179),v,v,v};
                auto brush=t.Foreground().try_as<Media::SolidColorBrush>();
                if (!brush || brush.Color()!=c) t.Foreground(Media::SolidColorBrush(c));
            }
        }
        const float inf=std::numeric_limits<float>::infinity();
        first.Measure({inf,inf});
        const auto size=first.DesiredSize();
        if (old!=first.Text() || (!value.empty() && std::abs(width-size.Width)>0.125)) scroll.reset();
        width=size.Width; height=size.Height;
        if (value.empty()) width=0;
    }
    double lineHeight() const { return height; }
    void draw(double viewport,double y,double dt) {
        const bool moving=scroll.advance(width,viewport,dt);
        const auto firstVisibility=width>0?Visibility::Visible:Visibility::Collapsed;
        const auto secondVisibility=moving?Visibility::Visible:Visibility::Collapsed;
        if (first.Visibility()!=firstVisibility) first.Visibility(firstVisibility);
        if (second.Visibility()!=secondVisibility) second.Visibility(secondVisibility);
        left(first,-scroll.offset); top(first,y);
        if (moving) { left(second,width+Marquee::gap-scroll.offset); top(second,y); }
    }
};
class Renderer {
    Row title,message;
public:
    explicit Renderer(Canvas const& canvas) { title.attach(canvas); message.attach(canvas); }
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
    bool draw(double width,double height,double dt) {
        const double total=title.lineHeight()+message.lineHeight();
        if (total>height || total<=0 || width<=0) return false;
        const double y=(height-total)/2;
        title.draw(width,y,dt); message.draw(width,y+title.lineHeight(),dt);
        return true;
    }
};
}
