#pragma once
#include "layout_policy.h"
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <chrono>

namespace geometry {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
inline layout::Box bounds(FrameworkElement const& element, UIElement const& relative) {
    auto r=element.TransformToVisual(relative).TransformBounds({0,0,
        static_cast<float>(element.ActualWidth()),static_cast<float>(element.ActualHeight())});
    return {r.X,r.Y,r.Width,r.Height};
}
inline bool startIdentity(std::wstring_view name,std::wstring_view type) {
    return name==L"StartButton" || name==L"StartMenuButton" ||
        type==L"Taskbar.StartButton" || type==L"Taskbar.StartMenuButton";
}
inline DependencyObject parent(DependencyObject const& n) {
    if (auto p=Media::VisualTreeHelper::GetParent(n)) return p;
    if (auto e=n.try_as<FrameworkElement>()) return e.Parent();
    return nullptr;
}
template<class Visit> void children(DependencyObject const& n,Visit visit) {
    const int count=Media::VisualTreeHelper::GetChildrenCount(n);
    for (int i=0;i<count;++i) visit(Media::VisualTreeHelper::GetChild(n,i));
    // Programmatically constructed or not-yet-loaded panels can have logical
    // children before VisualTreeHelper exposes them.
    if (auto panel=n.try_as<Panel>()) for (auto const& child:panel.Children()) {
        bool seen=false;
        for (int i=0;i<count && !seen;++i) seen=Media::VisualTreeHelper::GetChild(n,i)==child;
        if (!seen) visit(child);
    }
}
inline bool ancestor(DependencyObject const& node,DependencyObject const& target) {
    for (auto n=node;n;n=parent(n)) if (n==target) return true;
    return false;
}
inline DependencyObject rootOf(DependencyObject n) {
    while (auto p=parent(n)) {
        if (!p.try_as<UIElement>()) break;
        n=p;
    }
    return n;
}
inline Grid commonGrid(DependencyObject const& weather,DependencyObject const& start) {
    for (auto n=parent(weather);n;n=parent(n))
        if (auto grid=n.try_as<Grid>();grid && ancestor(start,grid)) return grid;
    return nullptr;
}
struct Common {
    bool weather=false,start=false;
    Grid host{nullptr};
};
inline Common commonFrom(DependencyObject const& node,DependencyObject const& weather,
                         DependencyObject const& start,unsigned& budget,unsigned depth=0) {
    if (!node || !budget || depth>80) return {};
    --budget;
    Common result{node==weather,node==start,nullptr};
    children(node,[&](auto const& child) {
        if (!budget || result.host) return;
        auto found=commonFrom(child,weather,start,budget,depth+1);
        result.weather|=found.weather; result.start|=found.start;
        if (found.host) result.host=found.host;
    });
    if (!result.host && result.weather && result.start) result.host=node.try_as<Grid>();
    return result;
}
inline bool visible(DependencyObject const& node) {
    for (auto n=node;n;n=parent(n))
        if (auto e=n.try_as<UIElement>();e && e.Visibility()!=Visibility::Visible) return false;
    return true;
}
inline void findStart(DependencyObject const& n,UIElement const& root,layout::Box weather,
                      FrameworkElement& best,double& distance,unsigned& budget,unsigned depth=0) {
    if (!n || !budget || depth>80) return;
    --budget;
    if (auto e=n.try_as<FrameworkElement>();e &&
        startIdentity(e.Name(),winrt::get_class_name(e)) && visible(e)) {
        const auto b=bounds(e,root);
        if (layout::validSize(b.width,b.height) && b.y<weather.y+weather.height &&
            b.y+b.height>weather.y) {
            const double d=std::abs(b.x-weather.x-weather.width);
            if (d<distance) { best=e; distance=d; }
        }
        return;
    }
    children(n,[&](auto const& child) { if (budget) findStart(child,root,weather,best,distance,budget,depth+1); });
}
struct Region {
    Grid host{nullptr};
    layout::Box area{};
    double scale=1;
};
class GapSensor {
    winrt::weak_ref<FrameworkElement> start;
    winrt::weak_ref<DependencyObject> root;
    std::chrono::steady_clock::time_point retry{};
    const wchar_t* reason=L"not sampled";
public:
    void reset() { start={}; root={}; retry={}; }
    const wchar_t* status() const { return reason; }
    std::optional<Region> sample(Grid const& weather,FrameworkElement const& button,UIElement rootHint=nullptr) {
        if (!weather || !button || !visible(weather)) { reason=L"weather not visible"; return {}; }
        auto visualRoot=rootOf(weather);
        if (!rootHint) if (auto xr=button.XamlRoot()) rootHint=xr.Content();
        if (rootHint && visualRoot==weather) visualRoot=rootHint;
        auto rootUi=visualRoot.try_as<UIElement>();
        if (!rootUi) { reason=L"no visual root"; return {}; }
        auto now=std::chrono::steady_clock::now();
        if (root.get()!=visualRoot) { reset(); root=winrt::make_weak(visualRoot); }
        auto edge=start.get();
        if (edge && (!visible(edge) || (!ancestor(edge,visualRoot) && !rootHint))) { start={}; edge=nullptr; retry={}; }
        if (!edge && now>=retry) {
            retry=now+std::chrono::seconds(1);
            unsigned budget=4096;
            // Search progressively wider common containers. Island-internal
            // roots may not expose the same coordinate space as the taskbar.
            for (auto n=parent(weather);n && budget && !edge;n=parent(n)) {
                if (auto candidate=n.try_as<Grid>()) {
                    double distance=1e100;
                    findStart(candidate,candidate,bounds(weather,candidate),edge,distance,budget);
                }
            }
            if (!edge && rootHint && budget) {
                double distance=1e100;
                findStart(rootHint,rootHint,bounds(weather,rootHint),edge,distance,budget);
            }
            if (edge) start=winrt::make_weak(edge);
        }
        if (!edge) { reason=L"StartButton not found"; return {}; }
        auto host=commonGrid(weather,edge);
        if (!host && rootHint) {
            unsigned budget=4096;
            host=commonFrom(rootHint,weather,edge,budget).host;
        }
        if (!host || !visible(host)) {
            start={}; retry={}; // A recycled StartButton must be rediscovered.
            reason=L"no common visible Grid"; return {};
        }
        auto region=layout::clearGap(bounds(weather,host),bounds(edge,host),bounds(button,host),
                                     {0,0,host.ActualWidth(),host.ActualHeight()});
        // Respect ancestor clips; never extend into a different XAML island.
        for (DependencyObject n=host;n && region;n=parent(n)) {
            if (auto e=n.try_as<UIElement>();e) {
                if (auto clip=e.Clip()) {
                    auto r=e.TransformToVisual(host).TransformBounds(clip.Bounds());
                    region=layout::intersect(*region,{r.X,r.Y,r.Width,r.Height});
                }
            }
        }
        if (!region) { reason=L"no clear gap or ancestor clip"; return {}; }
        double scale=1;
        if (auto xr=host.XamlRoot()) scale=xr.RasterizationScale();
        if (!std::isfinite(scale) || scale<=0) scale=1;
        // Align inward to physical pixel boundaries.
        const double right=std::floor((region->x+region->width)*scale)/scale;
        const double bottom=std::floor((region->y+region->height)*scale)/scale;
        region->x=std::ceil(region->x*scale)/scale;
        region->y=std::ceil(region->y*scale)/scale;
        region->width=right-region->x; region->height=bottom-region->y;
        if (!layout::validSize(region->width,region->height)) { reason=L"gap below one physical pixel"; return {}; }
        reason=L"measured";
        return Region{host,*region,scale};
    }
};
}
