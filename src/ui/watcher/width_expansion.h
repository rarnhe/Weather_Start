#pragma once
#include "gap_sensor.h"
#include <winrt/Windows.UI.Xaml.Data.h>

namespace watcher {
// Own only a simple local Width value. Never replace bindings or expressions.
// If Explorer changes our value, relinquish ownership rather than overwrite it.
class PanelWidth {
    winrt::weak_ref<Panel> owner;
    winrt::Windows::Foundation::IInspectable original{nullptr};
    std::optional<double> applied;
public:
    bool owns() const {return applied.has_value();}
    double width() const {return applied.value_or(0);}
    bool current(Panel const& p) const {
        return applied && owner.get()==p && p.Width()==*applied &&
            !p.GetBindingExpression(FrameworkElement::WidthProperty());
    }
    void restore() {
        if (auto p=owner.get();p && current(p)) {
            if (original==DependencyProperty::UnsetValue()) p.ClearValue(FrameworkElement::WidthProperty());
            else p.SetValue(FrameworkElement::WidthProperty(),original);
        }
        owner={};original=nullptr;applied.reset();
    }
    bool apply(Panel const& p,double width) {
        if (owns() || !layout::positive(width) || width<=p.ActualWidth()+0.5 ||
            width>p.MaxWidth() || width<p.MinWidth() ||
            p.GetBindingExpression(FrameworkElement::WidthProperty())) return false;
        auto local=p.ReadLocalValue(FrameworkElement::WidthProperty());
        if (local!=DependencyProperty::UnsetValue()) {
            try { (void)winrt::unbox_value<double>(local); } catch (...) {return false;}
        }
        owner=winrt::make_weak(p);original=local;applied=width;
        p.Width(width);
        return true;
    }
};
class WidthExpansion {
    PanelWidth width;
    layout::GapStability stability;
    std::optional<layout::GapReading> attempted, rejected;
    layout::GapClock::time_point deadline{};
    bool confirmed=false, transition=false;
    const wchar_t* reason=L"idle";
    void rollback(const wchar_t* why) {
        if (attempted) rejected=attempted;
        width.restore();attempted.reset();confirmed=false;stability.reset();
        transition=true;reason=why;
    }
public:
    const wchar_t* status() const {return reason;}
    double appliedWidth() const {return width.width();}
    unsigned samples() const {return stability.samples();}
    bool expanded() const {return confirmed;}
    void reset() {
        width.restore();stability.reset();attempted.reset();rejected.reset();
        confirmed=false;transition=false;reason=L"idle";
    }
    // Called on the UI dispatcher before drawing, after read-only observation.
    void update(Panel const& panel,std::optional<layout::GapReading> const& reading,
                bool enabled,layout::GapClock::time_point now) {
        transition=false;
        if (!enabled || !panel) {
            const bool was=width.owns();
            reset();transition=was;reason=L"idle (no rich display)";return;
        }
        if (width.owns()) {
            if (!width.current(panel)) {rollback(L"width changed externally; relinquished");return;}
            if (!reading || !attempted || !attempted->matches(*reading,1.0)) {
                rollback(L"geometry changed; restored original width");return;
            }
            // Never accept a panel that reaches beyond the live StartButton.
            if (panel.ActualWidth()>reading->proposedWidth-layout::startClearance+0.5) {
                rollback(L"expanded panel exceeds clear gap; restored");return;
            }
            if (std::abs(panel.ActualWidth()-width.width())<=0.5) {
                confirmed=true;reason=L"expanded width confirmed";return;
            }
            if (confirmed || now>=deadline) {rollback(L"expanded width constrained; restored");return;}
            reason=L"awaiting expanded layout";return;
        }
        if (!stability.observe(reading,now)) {reason=reading?L"measuring stable gap":L"StartButton gap unavailable; original region";return;}
        if (rejected && rejected->matches(*reading,1.0)) {reason=L"unchanged rejected geometry; original region";return;}
        const auto target=layout::expansionWidth(*reading);
        if (target<=panel.ActualWidth()+0.5) {reason=L"no additional panel width";return;}
        attempted=reading;
        if (!width.apply(panel,target)) {
            rejected=reading;attempted.reset();reason=L"width unavailable or bound; original region";return;
        }
        confirmed=false;transition=true;deadline=now+std::chrono::seconds(1);
        reason=L"awaiting expanded layout";
    }
    std::optional<Region> region(GapSensor& sensor,Grid const& weather,FrameworkElement const& button,Panel const& panel) {
        // During an unverified layout transaction, do not draw against stale geometry.
        if (transition || (width.owns() && !confirmed)) return {};
        auto const& reading=sensor.measurement();
        if (!confirmed) {
            auto original=sensor.sample(weather,button,nullptr,panel);
            if (!original || !reading) return original;
            auto area=original->area;
            area.width=(std::min)(area.x+area.width,reading->proposedWidth-layout::startClearance)-area.x;
            return finishRegion(panel,area);
        }
        if (!reading || !width.current(panel)) return {};
        const auto w=bounds(weather,panel), b=bounds(button,panel);
        const double left=w.x+w.width+layout::preferredPeerGap;
        const double right=(std::min)(panel.ActualWidth(),reading->proposedWidth-layout::startClearance);
        if (!layout::validSize(right-left,b.height)) return {};
        return finishRegion(panel,layout::Box{left,b.y,right-left,b.height});
    }
};
}
