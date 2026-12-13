#pragma once
#include "identity.h"
#include "../interface/text.h"
#include "geometry/gap_sensor.h"
#include "normal/renderer.h"
#include "mosaic/renderer.h"
#include <memory>

namespace display {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
class Screen {
    winrt::weak_ref<Panel> parent;
    bool peer=false;
    const wchar_t* reason=L"not drawn";
    Canvas overlay{nullptr},viewport{nullptr};
    Media::RectangleGeometry clip{nullptr};
    std::unique_ptr<normal::Renderer> normalView;
    std::unique_ptr<mosaic::Renderer> mosaicView;
    std::optional<weather_ipc::Display> content;
    std::chrono::steady_clock::time_point styleAt{};
    void ensure(Panel const& host,bool usePeer) {
        uint32_t index{};
        if (parent.get()==host && peer==usePeer && overlay && host.Children().IndexOf(overlay,index)) {
            if (auto grid=host.try_as<Grid>();grid && !peer) {
                const auto cols=(std::max)(1u,grid.ColumnDefinitions().Size());
                const auto rows=(std::max)(1u,grid.RowDefinitions().Size());
                if (Grid::GetColumnSpan(overlay)!=static_cast<int>(cols)) Grid::SetColumnSpan(overlay,cols);
                if (Grid::GetRowSpan(overlay)!=static_cast<int>(rows)) Grid::SetRowSpan(overlay,rows);
            }
            return;
        }
        remove();
        for (auto const& child:host.Children())
            if (auto e=child.try_as<FrameworkElement>();e && e.Name()==Marker) return;
        overlay=Canvas{}; viewport=Canvas{}; clip=Media::RectangleGeometry{};
        overlay.Name(Marker);
        overlay.IsHitTestVisible(false); viewport.IsHitTestVisible(false);
        overlay.Opacity(0);
        peer=usePeer;
        overlay.HorizontalAlignment(peer?HorizontalAlignment::Left:HorizontalAlignment::Stretch);
        overlay.VerticalAlignment(peer?VerticalAlignment::Center:VerticalAlignment::Stretch);
        if (peer) overlay.RenderTransform(Media::TranslateTransform{});
        if (auto grid=host.try_as<Grid>();grid && !peer) {
            Grid::SetColumnSpan(overlay,(std::max)(1u,grid.ColumnDefinitions().Size()));
            Grid::SetRowSpan(overlay,(std::max)(1u,grid.RowDefinitions().Size()));
        }
        Canvas::SetZIndex(overlay,100);
        viewport.Clip(clip);
        overlay.Children().Append(viewport);
        host.Children().Append(overlay);
        parent=winrt::make_weak(host);
    }
public:
    const wchar_t* status() const { return reason; }
    void hide() { if (overlay && overlay.Opacity()!=0) overlay.Opacity(0); }
    void remove() {
        if (overlay) {
            auto p=geometry::parent(overlay).try_as<Panel>();
            if (!p) p=parent.get();
            if (p) {
                uint32_t i{};
                if (p.Children().IndexOf(overlay,i)) p.Children().RemoveAt(i);
            }
        }
        normalView.reset(); mosaicView.reset(); content.reset();
        overlay=nullptr; viewport=nullptr; clip=nullptr; parent={}; styleAt={};
    }
    bool draw(geometry::Region const& region,Grid const& weather,weather_ipc::Display const& value,double dt) {
        ensure(region.host,region.peer);
        if (!overlay) { reason=L"foreign display marker"; return false; }
        if (peer) {
            if (overlay.Width()!=region.area.width) overlay.Width(region.area.width);
            if (overlay.Height()!=region.area.height) overlay.Height(region.area.height);
        }
        // Wait until the overlay has been arranged; no guessed coordinates.
        if (!layout::validSize(overlay.ActualWidth(),overlay.ActualHeight())) {
            reason=L"overlay awaiting arrange"; hide(); return false;
        }
        auto origin=geometry::bounds(overlay,region.host);
        if (peer) {
            auto move=overlay.RenderTransform().as<Media::TranslateTransform>();
            const double dx=region.area.x-origin.x,dy=region.area.y-origin.y;
            if (std::abs(dx)>0.125) move.X(move.X()+dx);
            if (std::abs(dy)>0.125) move.Y(move.Y()+dy);
            origin=geometry::bounds(overlay,region.host);
            if (std::abs(origin.x-region.area.x)>0.5 || std::abs(origin.y-region.area.y)>0.5) {
                reason=L"weather peer awaiting position"; hide(); return false;
            }
        }
        auto area=layout::intersect(region.area,origin);
        if (!area) { reason=L"overlay outside measured region"; hide(); return false; }
        const auto x=area->x-origin.x,y=area->y-origin.y;
        normal::left(viewport,x); normal::top(viewport,y);
        if (viewport.Width()!=area->width || viewport.Height()!=area->height) {
            viewport.Width(area->width); viewport.Height(area->height);
            clip.Rect({0,0,static_cast<float>(area->width),static_cast<float>(area->height)});
        }
        const bool changed=!content || *content!=value;
        if (!content || content->mode!=value.mode) {
            viewport.Children().Clear();
            normalView.reset(); mosaicView.reset();
            if (value.mode==weather_ipc::Mode::normal) normalView=std::make_unique<normal::Renderer>(viewport);
            else mosaicView=std::make_unique<mosaic::Renderer>(viewport);
        }
        bool shown=false;
        if (normalView) {
            auto now=std::chrono::steady_clock::now();
            if (changed || now>=styleAt) {
                normalView->configure(weather,value.title,value.message);
                styleAt=now+std::chrono::seconds(1);
            }
            shown=normalView->draw(area->width,area->height,changed?0:dt);
        } else if (mosaicView) {
            if (changed) mosaicView->configure(value.title);
            shown=mosaicView->draw(area->width,area->height,region.scale,changed?0:dt);
        }
        content=value;
        reason=shown?L"renderer visible":L"renderer has insufficient height or width";
        if (overlay.Opacity()!=(shown?1:0)) overlay.Opacity(shown?1:0);
        return shown;
    }
    Canvas element() const { return overlay; }
};
}
