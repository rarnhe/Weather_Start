#pragma once
#include "layout_policy.h"
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <chrono>
#include <winrt/Windows.UI.Xaml.Automation.h>

namespace geometry {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
inline layout::Box bounds(FrameworkElement const& element, UIElement const& relative) {
    auto r=element.TransformToVisual(relative).TransformBounds({0,0,
        static_cast<float>(element.ActualWidth()),static_cast<float>(element.ActualHeight())});
    return {r.X,r.Y,r.Width,r.Height};
}
inline bool startIdentity(std::wstring_view name,std::wstring_view type,std::wstring_view automationId={}) {
    return automationId==L"StartButton" || name==L"StartButton" || name==L"StartMenuButton" ||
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
        startIdentity(e.Name(),winrt::get_class_name(e),Automation::AutomationProperties::GetAutomationId(e)) && visible(e)) {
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
    Panel host{nullptr};
    layout::Box area{};
    double scale=1;
    bool peer=false;
};
// The original weather peer path is bounded by the measured button, not by
// an assumed taskbar width. The custom weather panel may be narrower than
// its button; only explicit ancestor clips constrain this original path.
inline std::optional<Region> finishRegion(Panel const& host,std::optional<layout::Box> region,bool peer) {
    for (DependencyObject n=host;n && region;n=parent(n)) {
        if (auto e=n.try_as<UIElement>();e) {
            if (auto clip=e.Clip()) {
                auto r=e.TransformToVisual(host).TransformBounds(clip.Bounds());
                region=layout::intersect(*region,{r.X,r.Y,r.Width,r.Height});
            }
        }
    }
    if (!region) return {};
    double scale=1;
    if (auto xr=host.XamlRoot()) scale=xr.RasterizationScale();
    if (!std::isfinite(scale) || scale<=0) scale=1;
    const double right=std::floor((region->x+region->width)*scale+1e-6)/scale;
    const double bottom=std::floor((region->y+region->height)*scale+1e-6)/scale;
    region->x=std::ceil(region->x*scale-1e-6)/scale;
    region->y=std::ceil(region->y*scale-1e-6)/scale;
    region->width=right-region->x; region->height=bottom-region->y;
    if (!layout::validSize(region->width,region->height)) return {};
    return Region{host,*region,scale,peer};
}
inline std::optional<Region> weatherPeer(Grid const& weather,FrameworkElement const& button,
                                         Panel const& panel,FrameworkElement const& start=nullptr) {
    if (!panel || !visible(panel)) return {};
    uint32_t index{};
    if (!panel.Children().IndexOf(weather,index)) return {};
    const auto w=bounds(weather,panel),b=bounds(button,panel);
    if (!layout::fits(w,b)) return {};
    const double left=w.x+w.width+2;
    double right=b.x+b.width;
    if (start) {
        const auto s=bounds(start,panel);
        if (layout::validSize(s.width,s.height) && s.y<b.y+b.height && s.y+s.height>b.y &&
            s.x+s.width>left) right=(std::min)(right,s.x);
    }
    if (!layout::validSize(right-left,b.height)) return {};
    return finishRegion(panel,layout::Box{left,b.y,right-left,b.height},true);
}
class GapSensor {
    winrt::weak_ref<FrameworkElement> start;
    winrt::weak_ref<DependencyObject> root;
    std::chrono::steady_clock::time_point retry{};
    const wchar_t* reason=L"not sampled";
public:
    void reset() { start={}; root={}; retry={}; }
    const wchar_t* status() const { return reason; }
    std::optional<Region> sample(Grid const& weather,FrameworkElement const& button,UIElement rootHint=nullptr,
                                 Panel fallback=nullptr) {
        if (!weather || !button || !visible(weather)) { reason=L"weather not visible"; return {}; }
        auto visualRoot=rootOf(weather);
        if (!rootHint) if (auto xr=button.XamlRoot()) rootHint=xr.Content();
        if (rootHint) visualRoot=rootHint;
        auto rootUi=visualRoot.try_as<UIElement>();
        auto now=std::chrono::steady_clock::now();
        if (root.get()!=visualRoot) { reset(); root=winrt::make_weak(visualRoot); }
        auto edge=start.get();
        if (edge && (!visible(edge) || (button.XamlRoot() && edge.XamlRoot()!=button.XamlRoot()))) {
            start={}; edge=nullptr; retry={};
        }
        if (!edge && now>=retry && rootUi) {
            retry=now+std::chrono::seconds(1);
            unsigned budget=4096;
            double distance=1e100;
            findStart(visualRoot,rootUi,bounds(weather,rootUi),edge,distance,budget);
            if (edge) start=winrt::make_weak(edge);
        }
        if (edge) {
            auto host=commonGrid(weather,edge);
            if (!host && rootHint) {
                unsigned budget=4096;
                host=commonFrom(rootHint,weather,edge,budget).host;
            }
            if (host && visible(host)) {
                auto region=finishRegion(host,layout::clearGap(bounds(weather,host),bounds(edge,host),bounds(button,host),
                    {0,0,host.ActualWidth(),host.ActualHeight()}),false);
                if (region) { reason=L"measured StartButton gap"; return region; }
                reason=L"no clear StartButton gap or ancestor clip";
                return {};
            }
            // Detached/recycled controls must not remain cached.
            start={}; retry={};
        }
        if (auto region=weatherPeer(weather,button,fallback,edge)) {
            reason=L"measured original weather peer gap"; return region;
        }
        reason=edge?L"no common visible Grid or weather peer space":L"StartButton not found and no weather peer space";
        return {};
    }
};
}
