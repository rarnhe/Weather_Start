struct WeatherParts {
    Panel panel{nullptr};
    Grid grid{nullptr};
};
WeatherParts FindWeatherParts(FrameworkElement const& button) {
    for (int i=0; i<Media::VisualTreeHelper::GetChildrenCount(button); ++i) {
        auto panel=Media::VisualTreeHelper::GetChild(button,i).try_as<Panel>();
        if (!panel || panel.Name()!=L"ExperienceToggleButtonRootPanel") continue;
        for (auto const& child : panel.Children())
            if (auto g=child.try_as<Grid>(); g && layout::weatherGrid(g.Name())) return {panel,g};
    }
    return {};
}
void CountCards(DependencyObject const& node, unsigned depth, unsigned& budget, layout::WeatherSample& sample) {
    if (!budget || depth>24) return;
    --budget;
    if (get_class_name(node)==L"AdaptiveCards.Rendering.Uwp.WholeItemsPanel") {
        ++sample.cards;
        if (auto card=node.try_as<FrameworkElement>(); card && card.Visibility()==Visibility::Visible &&
            layout::validSize(card.ActualWidth(),card.ActualHeight())) ++sample.measuredCards;
        return; // Nested WholeItemsPanels belong to the same card.
    }
    for (int i=0; i<Media::VisualTreeHelper::GetChildrenCount(node) && budget; ++i)
        CountCards(Media::VisualTreeHelper::GetChild(node,i),depth+1,budget,sample);
}
layout::WeatherSample SampleWeather(FrameworkElement const& button, WeatherParts const& parts) {
    if (!parts.grid) return {};
    auto const& g=parts.grid;
    layout::WeatherSample result{button.ActualWidth(),button.ActualHeight(),
        parts.panel.ActualWidth(),parts.panel.ActualHeight(),g.ActualWidth(),g.ActualHeight(),
        g.Children().Size(),g.RowDefinitions().Size(),g.ColumnDefinitions().Size(),0,0};
    unsigned budget=256;
    CountCards(g,0,budget,result);
    if (!budget) return {};
    return result;
}
class WeatherWatch : public std::enable_shared_from_this<WeatherWatch> {
public:
    WeatherWatch(FrameworkElement const& target,std::shared_ptr<cleanup::Runtime> const& owner)
        : button(make_weak(target)), runtime(owner) {}
    weak_ref<FrameworkElement> button;

    void listen(FrameworkElement const& target) {
        auto weak=weak_from_this();
        timer.Interval(std::chrono::milliseconds(250));
        tickToken=timer.Tick([weak](auto const&, auto const&) {
            if (auto watch=weak.lock()) {
                try { watch->tick(); } catch (...) {
                    watch->stability.reset();
                    watch->pause();
                    LogException(L"Weather layout tick");
                }
            }
        });
        layoutToken=target.LayoutUpdated([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) watch->layoutChanged(); }
            catch (...) { LogException(L"Weather layout update"); }
        });
        unloadToken=target.Unloaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) {
                watch->suspended=true;
                watch->resetLayout();
                Log(L"Weather button unloaded");
            }} catch (...) { LogException(L"Weather button unload"); }
        });
        loadToken=target.Loaded([weak](auto const&, auto const&) {
            try { if (auto watch=weak.lock()) { watch->suspended=false; watch->start(); } }
            catch (...) { LogException(L"Weather button load"); }
        });
        start();
    }
    void close() {
        suspended=true;
        if (auto target=button.get()) {
            if (layoutToken.value) { target.LayoutUpdated(layoutToken); layoutToken={}; }
            if (loadToken.value) { target.Loaded(loadToken); loadToken={}; }
            if (unloadToken.value) { target.Unloaded(unloadToken); unloadToken={}; }
        }
        if (tickToken.value) { timer.Tick(tickToken); tickToken={}; }
        resetLayout();
    }
    void start() {
        if (!active()) return;
        if (!suspended && !running && !installed && !changing) {
            timer.Start();
            running=true;
        }
    }
private:
    std::weak_ptr<cleanup::Runtime> runtime;
    bool active() const {
        auto owner=runtime.lock();
        return owner && !owner->stopping();
    }
    DispatcherTimer timer;
    event_token tickToken{}, layoutToken{}, unloadToken{}, loadToken{};
    weak_ref<Grid> sampledGrid;
    weak_ref<Panel> sampledPanel;
    greeting::Attachment attachment;
    layout::Stability stability;
    std::optional<greeting::Placement> lastPlacement;
    std::optional<layout::Readiness> lastState;
    bool running=false, installed=false, suspended=false, changing=false;
    struct Change {
        bool& flag;
        explicit Change(bool& changing) : flag(changing) { flag=true; }
        ~Change() { flag=false; }
    };

    void pause() { timer.Stop(); running=false; }
    void resetLayout() {
        pause();
        installed=false;
        stability.reset();
        sampledGrid={}; sampledPanel={};
        lastState.reset(); lastPlacement.reset();
        attachment.remove();
    }
    void updatePosition(FrameworkElement const& target) {
        auto text=attachment.text();
        if (!text) return;
        try {
            auto result=greeting::position(text,attachment.panel(),attachment.grid(),target);
            if (lastPlacement==result) return;
            lastPlacement=result;
            switch (result) {
            case greeting::Placement::pending: Log(L"Weather peer awaiting layout"); break;
            case greeting::Placement::noSpace: Log(L"Weather peer hidden: insufficient clear space"); break;
            case greeting::Placement::visible: Log(L"Weather peer fits beside content; visualProof=manual"); break;
            }
        } catch (...) { text.Opacity(0); LogException(L"Weather peer placement"); }
    }
    void layoutChanged() {
        if (!active() || suspended || changing) return;
        if (!installed) { start(); return; }
        auto target=button.get();
        if (!target) return;
        {
            Change guard(changing);
            auto current=FindWeatherParts(target);
            if (attachment.intact(current.panel,current.grid)) { updatePosition(target); return; }
            resetLayout();
            Log(L"Weather template or peer replaced; waiting for stable layout");
        }
        start();
    }
    void tick() {
        auto target=button.get();
        if (!active() || !target || suspended) { pause(); return; }
        if (changing) return;
        Change guard(changing);
        auto owner=runtime.lock();
        if (!owner || owner->stopping()) { pause(); return; }
        if (installed) {
            // Only the UI thread touches the TextBlock. LayoutUpdated repositions it.
            if (attachment.updateText(owner->displayText())) lastPlacement.reset();
            return;
        }
        auto parts=FindWeatherParts(target);
        if (sampledGrid.get()!=parts.grid || sampledPanel.get()!=parts.panel) {
            stability.reset();
            sampledGrid=parts.grid ? make_weak(parts.grid) : weak_ref<Grid>{};
            sampledPanel=parts.panel ? make_weak(parts.panel) : weak_ref<Panel>{};
        }
        auto state=stability.observe(SampleWeather(target,parts));
        if (lastState!=state) {
            lastState=state;
            switch (state) {
            case layout::Readiness::waiting: Log(L"Weather waiting for measured cards"); break;
            case layout::Readiness::measuring: Log(L"Weather measuring stable layout"); break;
            case layout::Readiness::ready: Log(L"Weather layout stable (4 samples)"); break;
            }
        }
        if (state==layout::Readiness::waiting) { pause(); return; }
        if (state==layout::Readiness::ready) {
            DumpWeather(target,L"stable");
            bool added=attachment.install(parts.panel,parts.grid,owner->displayText());
            installed=true;
            Log(added ? L"Weather peer appended beside ContentGrid" : L"Weather peer skipped: marker already present");
            updatePosition(target);
        }
    }
};
struct ThreadWeather {
    std::vector<std::shared_ptr<WeatherWatch>> watches;
    std::vector<weak_ref<DependencyObject>> roots;
    bool observedRoot=false;
};
std::shared_ptr<ThreadWeather> const& LocalWeather() {
    static thread_local auto state=std::make_shared<ThreadWeather>();
    return state;
}
Windows::Foundation::IAsyncAction ClearDispatcher(Windows::UI::Core::CoreDispatcher dispatcher) {
    HRESULT cleared=E_PENDING;
    co_await dispatcher.RunAsync(Windows::UI::Core::CoreDispatcherPriority::Normal,[&cleared]() {
        auto& state=*LocalWeather();
        cleared=S_OK;
        std::erase_if(state.watches,[&](auto const& watch) {
            try { watch->close(); return true; }
            catch (...) { cleared=to_hresult(); LogException(L"Weather teardown"); return false; }
        });
        state.roots.clear();
        state.observedRoot=false;
    });
    LogHr(L"Weather UI cleanup",cleared);
    check_hresult(cleared);
}
