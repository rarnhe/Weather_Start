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
            const double d=std::abs((b.x+b.width/2)-(weather.x+weather.width/2));
            if (d<distance) { best=e; distance=d; }
        }
        return;
    }
    children(n,[&](auto const& child) { if (budget) findStart(child,root,weather,best,distance,budget,depth+1); });
}
// Restrict the left edge search to the taskbar's application repeater
// when available. Its direct children include newly realized app buttons,
// even when their private class names change across Windows builds.
inline bool containsNode(DependencyObject const& tree,DependencyObject const& target,
                         unsigned& budget,unsigned depth=0) {
    if (!tree || !target || !budget || depth>80) return false;
    --budget;
    if (tree==target) return true;
    bool found=false;
    children(tree,[&](auto const& c){if (!found && budget) found=containsNode(c,target,budget,depth+1);});
    return found;
}
inline bool containsNode(DependencyObject const& tree,DependencyObject const& target) {
    if (ancestor(target,tree)) return true;
    unsigned budget=4096;
    return containsNode(tree,target,budget);
}
inline bool trayIdentity(std::wstring_view name,std::wstring_view type) {
    return type.starts_with(L"SystemTray.") || name.starts_with(L"SystemTray") ||
        name.starts_with(L"NotificationArea") || name==L"TrayFrame" || name==L"TrayIcon";
}
inline bool taskIconIdentity(std::wstring_view name,std::wstring_view type) {
    return type==L"Taskbar.TaskListButton" || type==L"Taskbar.TaskListLabeledButton" ||
        type==L"Taskbar.TaskViewButton" || type==L"Taskbar.SearchBoxButton" ||
        type==L"Taskbar.SearchButton" || type==L"Taskbar.ExperienceToggleButton" ||
        type==L"Taskbar.OverflowButton" || name==L"TaskListButton" ||
        name==L"TaskListLabeledButton" || name==L"TaskViewButton" ||
        name==L"SearchBoxButton" || name==L"SearchButton" || name==L"OverflowButton";
}
inline FrameworkElement findRepeater(DependencyObject const& n,FrameworkElement const& start,
                                     unsigned& budget,unsigned depth=0) {
    if (!n || !budget || depth>80) return nullptr;
    --budget;
    if (auto e=n.try_as<FrameworkElement>();e && e.Name()==L"TaskbarFrameRepeater" &&
        containsNode(e,start)) return e;
    FrameworkElement result{nullptr};
    children(n,[&](auto const& c){if (!result && budget) result=findRepeater(c,start,budget,depth+1);});
    return result;
}
inline void considerTaskEdge(FrameworkElement const& e,UIElement const& root,layout::Box band,
                             FrameworkElement& best,double& right) {
    if (!e || !visible(e)) return;
    const auto b=bounds(e,root);
    if (!layout::validSize(b.width,b.height) || !std::isfinite(b.x) || !std::isfinite(b.y) ||
        b.y>=band.y+band.height || b.y+b.height<=band.y) return;
    if (b.x+b.width>right) {right=b.x+b.width;best=e;}
}
inline void scanTaskIcons(DependencyObject const& n,UIElement const& root,FrameworkElement const& weather,
                          layout::Box band,FrameworkElement& best,double& right,unsigned& budget,unsigned depth=0) {
    if (!n || n==weather || !budget || depth>80) return;
    --budget;
    if (auto e=n.try_as<FrameworkElement>()) {
        const auto name=e.Name();const auto type=winrt::get_class_name(e);
        if (!visible(e) || trayIdentity(name,type)) return;
        if (taskIconIdentity(name,type)) {
            considerTaskEdge(e,root,band,best,right);return;
        }
    }
    children(n,[&](auto const& c){if (budget) scanTaskIcons(c,root,weather,band,best,right,budget,depth+1);});
}
inline FrameworkElement lastTaskIcon(UIElement const& root,FrameworkElement const& start,
                                     FrameworkElement const& weather) {
    const auto band=bounds(weather,root);
    unsigned budget=4096;
    auto repeater=findRepeater(root,start,budget);
    FrameworkElement best{nullptr};double right=-1e100;
    if (repeater) {
        // Exclude the weather branch and system tray. Unknown realized
        // repeater children are conservatively treated as occupied space.
        considerTaskEdge(start,root,band,best,right);
        children(repeater,[&](auto const& child) {
            if (auto e=child.try_as<FrameworkElement>();e &&
                !trayIdentity(e.Name(),winrt::get_class_name(e)) && !containsNode(e,weather))
                considerTaskEdge(e,root,band,best,right);
        });
    } else {
        // Without a verified application repeater, require a recognized
        // task icon; Start alone cannot prove that the app area is empty.
        budget=4096;scanTaskIcons(root,root,weather,band,best,right,budget);
        if (!budget || !best) return nullptr;
        considerTaskEdge(start,root,band,best,right);
    }
    return best;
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
    winrt::weak_ref<FrameworkElement> start,edge;
    layout::GapSide side=layout::GapSide::rightOfWeather;
    winrt::weak_ref<DependencyObject> root;
    std::chrono::steady_clock::time_point retry{};
    const wchar_t* reason=L"not sampled";
    const wchar_t* observation=L"StartButton not sampled";
    double requested=0, measured=0;
    unsigned revision=0;
    std::optional<layout::GapReading> reading;
public:
    void reset() { start={}; edge={}; root={}; side=layout::GapSide::rightOfWeather; retry={}; requested=measured=0; reading.reset(); ++revision; observation=L"StartButton not sampled"; }
    void rediscover() { start={}; edge={}; retry={}; reading.reset(); ++revision; }
    auto const& measurement() const { return reading; }
    FrameworkElement startElement() const {return start.get();}
    FrameworkElement edgeElement() const {return edge.get();}
    layout::GapSide gapSide() const {return side;}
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
        if (root.get()!=visualRoot) { auto oldSide=side; reset(); side=oldSide; root=winrt::make_weak(visualRoot); observation=L"StartButton unavailable"; }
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
        const auto w=bounds(weather,rootUi),startBox=bounds(edge,rootUi),band=bounds(button,rootUi);
        if (!layout::validSize(w.width,w.height) || !layout::validSize(startBox.width,startBox.height) ||
            !layout::validSize(band.width,band.height)) return;
        const auto nextSide=startBox.x+startBox.width/2<w.x+w.width/2?
            layout::GapSide::leftOfWeather:layout::GapSide::rightOfWeather;
        if (side!=nextSide) {side=nextSide;++revision;}
        auto boundary=edge;
        if (side==layout::GapSide::leftOfWeather) boundary=lastTaskIcon(rootUi,edge,button);
        if (this->edge.get()!=boundary) ++revision;
        this->edge=boundary?winrt::make_weak(boundary):winrt::weak_ref<FrameworkElement>{};
        if (!boundary) {observation=L"last task icon unavailable";return;}
        const auto p=bounds(panel,rootUi);
        const auto boundaryBox=bounds(boundary,rootUi);
        if (side==layout::GapSide::leftOfWeather) {
            // Re-scan on every observation: app additions, removals and
            // resizing must invalidate the stable gap before another frame.
            auto gap=layout::leftTaskGap(band,boundaryBox,{0,0,rootUi.as<FrameworkElement>().ActualWidth(),rootUi.as<FrameworkElement>().ActualHeight()});
            if (!gap) {observation=L"no clear last task icon gap";return;}
            requested=measured=band.x-boundaryBox.x-boundaryBox.width;
            reading=layout::GapReading{band,boundaryBox,p.x,p.y,p.height,requested,measured,revision,side};
            observation=L"last task icon gap measured (read-only)";
        } else {
            auto plan=layout::panelPlan(bounds(weather,panel),bounds(boundary,panel),bounds(button,panel));
            if (!plan) {observation=L"no clear StartButton gap";return;}
            requested=plan->width; measured=plan->gap;
            reading=layout::GapReading{w,boundaryBox,p.x,p.y,p.height,requested,measured,revision,side};
            observation=L"StartButton gap measured (read-only)";
        }
        if (!reading->valid()) reading.reset();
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
