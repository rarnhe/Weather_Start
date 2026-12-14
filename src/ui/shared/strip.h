#pragma once
#include "motion.h"
#include "peer_set.h"
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>

namespace motion {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
namespace comp=winrt::Windows::UI::Composition;
using Preview=Hosting::ElementCompositionPreview;

// Only the inner track moves. The outer peer owns a fixed, host-relative clip.
class Strip {
    Canvas viewport,track;
    Media::TranslateTransform fallback;
    comp::Visual visual{nullptr};
    Loop current{};
    double elapsed=0;

    void start(Loop loop) {
        stop();
        current=loop;
        try {
            Preview::SetIsTranslationEnabled(track,true);
            auto target=Preview::GetElementVisual(track);
            auto compositor=target.Compositor();
            auto animation=compositor.CreateVector3KeyFrameAnimation();
            comp::CompositionEasingFunction easing{nullptr};
            if (loop.steps) {
                auto step=compositor.CreateStepEasingFunction(loop.steps);
                step.IsFinalStepSingleFrame(true);
                easing=step;
            } else easing=compositor.CreateLinearEasingFunction();
            animation.InsertKeyFrame(0.0f,{0,0,0});
            animation.InsertKeyFrame(1.0f,{-static_cast<float>(loop.distance),0,0},easing);
            animation.Duration(winrt::Windows::Foundation::TimeSpan{static_cast<int64_t>(loop.seconds*10000000)});
            animation.IterationBehavior(comp::AnimationIterationBehavior::Forever);
            target.StartAnimation(L"Translation",animation);
            visual=target;
        } catch (winrt::hresult_error const&) {
            // Unsupported host: use the existing UI tick, without retrying every frame.
        }
    }
public:
    void attach(native_peer::PeerSet& peers,FrameworkElement const& a,FrameworkElement const& b) {
        peers.append(viewport);
        track.RenderTransform(fallback);
        track.IsHitTestVisible(false);
        viewport.Children().Append(track);
        for (auto const& child:{a,b}) {
            child.IsHitTestVisible(false);
            track.Children().Append(child);
        }
    }
    void stop() {
        if (visual) {
            try {
                visual.StopAnimation(L"Translation");
                visual.Properties().InsertVector3(L"Translation",{0,0,0});
            } catch (winrt::hresult_error const&) {} // host already disconnected
            visual=nullptr;
        }
        if (elapsed) fallback.X(0);
        current={}; elapsed=0;
    }
    void hide() { stop(); native_peer::hide(viewport); }
    bool animated() const { return visual!=nullptr; }
    bool draw(watcher::Region const& region,double y,double width,double height,
              double contentWidth,Loop loop,double dt) {
        if (viewport.Width()!=width) viewport.Width(width);
        if (viewport.Height()!=height) viewport.Height(height);
        const bool moving=contentWidth>width;
        auto copy=track.Children().GetAt(1);
        if (copy.Opacity()!=(moving?1:0)) copy.Opacity(moving?1:0);
        if (Canvas::GetLeft(copy)!=loop.distance) Canvas::SetLeft(copy,loop.distance);
        const double extent=moving?loop.distance+contentWidth:contentWidth;
        if (track.Width()!=extent) track.Width(extent);
        if (track.Height()!=height) track.Height(height);
        if (!native_peer::placeClipped(viewport,region,region.area.x,y,width,height)) {
            stop(); return false;
        }
        if (!moving) { stop(); return true; }
        if (current!=loop) start(loop);
        if (!visual) {
            elapsed+=(std::max)(0.0,dt);
            fallback.X(-loop.offset(elapsed));
        }
        return true;
    }
};
}
