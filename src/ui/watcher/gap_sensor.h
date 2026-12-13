#pragma once
#include "layout_policy.h"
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
// Own only the Width local value. Do not overwrite a binding or restore over
// a subsequent change made by the native taskbar. Unset and explicit Auto
// (NaN) are distinct and must be restored exactly.
class PanelWidth {
    winrt::weak_ref<Panel> owner;
    winrt::Windows::Foundation::IInspectable original{nullptr};
    std::optional<double> applied;
public:
    void restore() {
        if (auto panel=owner.get();panel && applied && panel.Width()==*applied) {
            if (original==DependencyProperty::UnsetValue()) panel.ClearValue(FrameworkElement::WidthProperty());
            else panel.SetValue(FrameworkElement::WidthProperty(),original);
        }
        owner={}; original=nullptr; applied.reset();
    }
    bool set(Panel const& panel,double width) {
        if (owner.get()!=panel) restore();
        if (applied && panel.Width()!=*applied) { owner={}; original=nullptr; applied.reset(); }
        if (std::abs(panel.Width()-width)<0.125) return true;
        if (!applied) {
            if (panel.GetBindingExpression(FrameworkElement::WidthProperty())) return false;
            auto local=panel.ReadLocalValue(FrameworkElement::WidthProperty());
            if (local!=DependencyProperty::UnsetValue()) {
                try { (void)winrt::unbox_value<double>(local); }
                catch (...) { return false; }
            }
            original=local; owner=winrt::make_weak(panel);
        }
        panel.Width(width);
        applied=width;
        return true;
    }
};
class GapSensor {
    winrt::weak_ref<FrameworkElement> start;
    winrt::weak_ref<DependencyObject> root;
    PanelWidth width;
    std::chrono::steady_clock::time_point retry{};
    const wchar_t* reason=L"not sampled";
    double requested=0, measured=0;
public:
    void reset() { width.restore(); start={}; root={}; retry={}; requested=measured=0; }
    void rediscover() { start={}; retry={}; }
    const wchar_t* status() const { return reason; }
    double requestedWidth() const { return requested; }
    double measuredGap() const { return measured; }
    std::optional<Region> sample(Grid const& weather,FrameworkElement const& button,UIElement rootHint=nullptr,
                                 Panel panel=nullptr) {
        requested=measured=0;
        if (!weather || !button || !visible(weather)) { width.restore(); reason=L"weather not visible"; return {}; }
        if (!panel) panel=parent(weather).try_as<Panel>();
        uint32_t index{};
        if (!panel || !visible(panel) || !panel.Children().IndexOf(weather,index)) {
            width.restore(); reason=L"native weather panel unavailable"; return {};
        }
        auto visualRoot=rootOf(weather);
        if (!rootHint) if (auto xr=button.XamlRoot()) rootHint=xr.Content();
        if (rootHint) visualRoot=rootHint;
        auto rootUi=visualRoot.try_as<UIElement>();
        auto now=std::chrono::steady_clock::now();
        if (root.get()!=visualRoot) { reset(); root=winrt::make_weak(visualRoot); }
        auto edge=start.get();
        if (edge && (!visible(edge) || !ancestor(edge,visualRoot) ||
            (button.XamlRoot() && edge.XamlRoot()!=button.XamlRoot()))) {
            rediscover(); edge=nullptr;
        }
        if (!edge && now>=retry && rootUi) {
            retry=now+std::chrono::seconds(1);
            unsigned budget=4096; double distance=1e100;
            findStart(visualRoot,rootUi,bounds(weather,rootUi),edge,distance,budget);
            if (edge) start=winrt::make_weak(edge);
        }
        const auto w=bounds(weather,panel), b=bounds(button,panel);
        if (!layout::validSize(w.width,w.height) || !layout::validSize(b.width,b.height)) {
            reason=L"weather geometry awaiting layout"; return {};
        }
        const double left=w.x+w.width;
        double right=panel.ActualWidth();
        if (edge) {
            const auto s=bounds(edge,panel);
            auto plan=layout::panelPlan(w,s,b);
            if (!plan) { width.restore(); reason=L"no clear StartButton gap"; return {}; }
            requested=plan->width; measured=plan->gap;
            // Width is expressed in the native panel's DIP coordinate space.
            // Never extend past the measured start edge, including MaxWidth.
            const double target=(std::min)(requested,panel.MaxWidth());
            if (!layout::positive(target) || target<panel.MinWidth()) {
                width.restore(); reason=L"native panel width constraints"; return {};
            }
            if (!width.set(panel,target)) { reason=L"native panel Width is bound"; return {}; }
            if (std::abs(panel.ActualWidth()-target)>0.5) {
                reason=L"native panel awaiting requested width"; return {};
            }
            right=(std::min)(panel.ActualWidth(),s.x);
            reason=L"measured StartButton gap in native weather panel";
        } else {
            // No verified StartButton: restore any expansion and use only
            // existing native space, never invent a new boundary.
            width.restore();
            right=(std::min)(panel.ActualWidth(),b.x+b.width);
            measured=right-left;
            reason=L"measured original weather peer gap";
        }
        const double top=(std::max)(0.0,b.y),bottom=(std::min)(panel.ActualHeight(),b.y+b.height);
        if (!layout::validSize(right-left,bottom-top)) { reason=L"no native weather peer space"; return {}; }
        auto region=finishRegion(panel,layout::Box{left,top,right-left,bottom-top});
        if (!region) reason=L"native weather peer clipped";
        return region;
    }
};
}
