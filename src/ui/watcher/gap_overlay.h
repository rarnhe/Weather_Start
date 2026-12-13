#pragma once
#include "gap_sensor.h"

namespace watcher {
// Parent APIs can be incomplete during XAML Islands/template initialization.
// Bounded logical + visual traversal is a fallback, not a name-only match.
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
inline Grid commonGrid(FrameworkElement const& button,FrameworkElement const& start,DependencyObject const& root) {
    if (!button || !start || !root) return nullptr;
    // Choose the nearest shared Grid above the weather button, not its
    // RootPanel or ItemsRepeater. Both endpoints must be in this subtree.
    for (auto n=parent(button);n;n=parent(n)) {
        if (auto g=n.try_as<Grid>();g && containsNode(g,start) && containsNode(root,g)) return g;
        if (n==root) break;
    }
    if (auto g=root.try_as<Grid>();g && containsNode(g,button) && containsNode(g,start)) return g;
    return nullptr;
}
inline constexpr wchar_t gapOverlayName[]=L"WeatherStartGapOverlay";
inline std::optional<Region> sharedGap(Panel const& host,Grid const& weather,
                                       FrameworkElement const& start,FrameworkElement const& button) {
    const auto w=bounds(weather,host),s=bounds(start,host),b=bounds(button,host);
    if (!layout::panelPlan(w,s,b)) return {};
    auto area=layout::clearGap(w,s,b,{0,0,host.ActualWidth(),host.ActualHeight()});
    if (!area) return {};
    const double left=(std::max)(area->x,w.x+w.width+layout::preferredPeerGap);
    const double right=(std::min)(area->x+area->width,s.x-layout::startClearance);
    area->x=left;area->width=right-left;
    if (!layout::validSize(area->width,area->height)) return {};
    return finishRegion(host,area);
}
class GapOverlay {
    layout::GapStability stability;
    winrt::weak_ref<Grid> owner;
    Canvas canvas{nullptr};
    const wchar_t* reason=L"idle";
    void detach() {
        if (canvas) {
            canvas.Opacity(0);
            auto p=parent(canvas);
            auto host=p?p.try_as<Panel>():owner.get().try_as<Panel>();
            if (p && !host) throw winrt::hresult_error(E_UNEXPECTED,L"Unsupported gap overlay parent");
            uint32_t i{};
            if (host && host.Children().IndexOf(canvas,i)) host.Children().RemoveAt(i);
        }
        canvas=nullptr;owner={};
    }
    bool ensure(Grid const& host) {
        uint32_t i{};
        if (canvas && owner.get()==host && host.Children().IndexOf(canvas,i)) return true;
        detach();
        for (auto const& child:host.Children())
            if (auto e=child.try_as<FrameworkElement>();e && e.Name()==gapOverlayName) return false;
        canvas=Canvas{};
        owner=winrt::make_weak(host);
        canvas.Name(gapOverlayName);
        canvas.HorizontalAlignment(HorizontalAlignment::Stretch);
        canvas.VerticalAlignment(VerticalAlignment::Stretch);
        canvas.IsHitTestVisible(false);
        canvas.Opacity(0);
        Canvas::SetZIndex(canvas,100);
        // Canvas does not contribute its children's desired size to Grid.
        // Span the existing cells without modifying any system definitions.
        Grid::SetRowSpan(canvas,(std::max)(1,static_cast<int>(host.RowDefinitions().Size())));
        Grid::SetColumnSpan(canvas,(std::max)(1,static_cast<int>(host.ColumnDefinitions().Size())));
        host.Children().Append(canvas);
        return true;
    }
public:
    const wchar_t* status() const {return reason;}
    unsigned samples() const {return stability.samples();}
    Canvas element() const {return canvas;}
    void reset() {detach();stability.reset();reason=L"idle";}
    std::optional<Region> sample(GapSensor& sensor,Grid const& weather,FrameworkElement const& button,
                                 Panel const& panel,layout::GapClock::time_point now) {
        auto const& reading=sensor.measurement();
        if (!stability.observe(reading,now)) {
            detach();reason=reading?L"measuring stable gap":L"StartButton gap unavailable";return {};
        }
        auto edge=sensor.startElement();
        auto host=commonGrid(button,edge,sensor.rootElement());
        if (!host || host==panel || !visible(host)) {
            detach();reason=L"shared taskbar Grid unavailable";return {};
        }
        // Preflight before inserting a child: a narrow/fully clipped gap must
        // not trigger repeated attach/remove cycles on every 50ms frame.
        auto original=sensor.sample(weather,button,nullptr,panel);
        auto candidate=sharedGap(host,weather,edge,button);
        if (!candidate || (original && candidate->area.width<=original->area.width+0.5)) {
            detach();reason=L"no additional shared Grid space";return {};
        }
        if (!ensure(host)) {reason=L"foreign gap overlay";return {};}
        // Re-read live geometry in the actual mount coordinate system.
        // Do not depend on the weather panel's Width or the button's right edge.
        if (!layout::validSize(canvas.ActualWidth(),canvas.ActualHeight())) {
            reason=L"awaiting shared Grid overlay layout";return {};
        }
        auto region=sharedGap(canvas,weather,edge,button);
        if (!region) {canvas.Opacity(0);reason=L"shared Grid gap clipped";return {};}
        if (original && region->area.width<=original->area.width+0.5) {
            canvas.Opacity(0);reason=L"no additional arranged overlay space";return {};
        }
        if (canvas.Opacity()!=1) canvas.Opacity(1);
        region->sharedOverlay=true;
        reason=L"shared Grid gap ready";
        return region;
    }
};
inline std::optional<Region> originalRegion(GapSensor& sensor,Grid const& weather,
                                            FrameworkElement const& button,Panel const& panel) {
    auto original=sensor.sample(weather,button,nullptr,panel);
    auto const& reading=sensor.measurement();
    if (!original || !reading) return original;
    auto area=original->area;
    area.width=(std::min)(area.x+area.width,reading->proposedWidth-layout::startClearance)-area.x;
    if (!layout::validSize(area.width,area.height)) return {};
    return finishRegion(panel,area);
}
}
