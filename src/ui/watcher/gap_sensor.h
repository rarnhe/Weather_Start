#pragma once
#include "gap_stability.h"
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <chrono>
#include <winrt/Windows.UI.Xaml.Automation.h>

namespace watcher {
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
            const double d=b.x-weather.x-weather.width;
            if (d<=0) return;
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
    bool sharedOverlay=false;
};
inline std::optional<Region> finishRegion(Panel const& host,std::optional<layout::Box> region) {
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
    return Region{host,*region,scale};
}
// Read-only observation. The StartButton is advisory, not a display prerequisite.
class GapSensor {
    winrt::weak_ref<FrameworkElement> start;
    winrt::weak_ref<DependencyObject> root;
    std::chrono::steady_clock::time_point retry{};
    const wchar_t* reason=L"not sampled";
    const wchar_t* observation=L"StartButton not sampled";
    double requested=0, measured=0;
    unsigned revision=0;
    std::optional<layout::GapReading> reading;
public:
    void reset() { start={}; root={}; retry={}; requested=measured=0; reading.reset(); ++revision; observation=L"StartButton not sampled"; }
    void rediscover() { start={}; retry={}; reading.reset(); ++revision; }
    auto const& measurement() const { return reading; }
    FrameworkElement startElement() const {return start.get();}
    DependencyObject rootElement() const {return root.get();}
    const wchar_t* status() const { return reason; }
    const wchar_t* observationStatus() const { return observation; }
    double requestedWidth() const { return requested; } // diagnostic only
    double measuredGap() const { return measured; }
    void observe(Grid const& weather,FrameworkElement const& button,UIElement rootHint=nullptr,Panel panel=nullptr) {
        requested=measured=0; reading.reset();
        observation=L"StartButton unavailable";
        if (!weather || !button || !visible(weather)) return;
        if (!panel) panel=parent(weather).try_as<Panel>();
        if (!panel) return;
        auto visualRoot=rootOf(weather);
        if (!rootHint) if (auto xr=button.XamlRoot()) rootHint=xr.Content();
        if (rootHint) visualRoot=rootHint;
        auto rootUi=visualRoot.try_as<UIElement>();
        auto now=std::chrono::steady_clock::now();
        if (root.get()!=visualRoot) { reset(); root=winrt::make_weak(visualRoot); observation=L"StartButton unavailable"; }
        auto previous=start.get();
        auto edge=previous;
        if (edge && (!visible(edge) || !ancestor(edge,visualRoot) ||
            (button.XamlRoot() && edge.XamlRoot()!=button.XamlRoot()))) {
            // Parent APIs can temporarily be unavailable (including XAML Islands).
            // Re-scan, but do not invalidate stable samples if the same edge is found.
            retry={}; edge=nullptr;
        }
        if (!edge && now>=retry && rootUi) {
            retry=now+std::chrono::seconds(1);
            unsigned budget=4096; double distance=1e100;
            findStart(visualRoot,rootUi,bounds(weather,rootUi),edge,distance,budget);
        }
        if (edge!=previous) ++revision;
        start=edge?winrt::make_weak(edge):winrt::weak_ref<FrameworkElement>{};
        if (!edge || !rootUi) return;
        auto plan=layout::panelPlan(bounds(weather,panel),bounds(edge,panel),bounds(button,panel));
        if (!plan) { observation=L"no clear StartButton gap"; return; }
        requested=plan->width; measured=plan->gap;
        const auto p=bounds(panel,rootUi);
        reading=layout::GapReading{bounds(weather,rootUi),bounds(edge,rootUi),p.x,p.y,p.height,requested,measured,revision};
        if (!reading->valid()) reading.reset();
        observation=L"StartButton gap measured (read-only)";
    }
    // Existing richer renderers may use the original button's actual space.
    // No StartButton lookup or Width mutation in this path.
    std::optional<Region> sample(Grid const& weather,FrameworkElement const& button,UIElement=nullptr,
                                 Panel panel=nullptr) {
        if (!weather || !button || !visible(weather)) { reason=L"weather not visible"; return {}; }
        if (!panel) panel=parent(weather).try_as<Panel>();
        uint32_t index{};
        if (!panel || !visible(panel) || !panel.Children().IndexOf(weather,index)) {
            reason=L"native weather panel unavailable"; return {};
        }
        const auto w=bounds(weather,panel), b=bounds(button,panel);
        if (!layout::fits(w,b)) { reason=L"weather geometry awaiting layout"; return {}; }
        auto area=layout::richPeerRegion(b,w);
        if (!area) { reason=L"no native button peer space after inset"; return {}; }
        auto region=finishRegion(panel,area);
        reason=region?L"measured original button peer gap":L"native weather peer clipped";
        return region;
    }
};
}
