void QueueWeather(FrameworkElement const& target,std::shared_ptr<cleanup::Runtime> const& runtime) {
    if (runtime->stopping()) return;
    auto& watches=LocalWeather()->watches;
    std::erase_if(watches, [](auto const& watch) {
        if (watch->button.get()) return false;
        watch->close(); return true;
    });
    for (auto const& watch : watches)
        if (watch->button.get()==target) { watch->start(); return; }
    auto watch=std::make_shared<WeatherWatch>(target,runtime);
    watches.push_back(watch);
    try { watch->listen(target); }
    catch (...) { watch->close(); std::erase(watches,watch); throw; }
}
// Scan an observed visual root once, including non-FrameworkElement nodes.
// Descendant notifications still handle templates created later.
void ScanRoot(DependencyObject const& node,unsigned depth,unsigned& budget,std::shared_ptr<cleanup::Runtime> const& runtime){
    if(!node||!budget||depth>80)return;
    --budget;
    if(auto e=node.try_as<FrameworkElement>();e&&WeatherButton(get_class_name(e))){
        Log(L"P1 WeatherButton found by root scan");QueueWeather(e,runtime);return;
    }
    for(int i=0;i<Media::VisualTreeHelper::GetChildrenCount(node)&&budget;++i)
        ScanRoot(Media::VisualTreeHelper::GetChild(node,i),depth+1,budget,runtime);
}
void QueueRoot(DependencyObject const& node,FrameworkElement const& dispatcherSource,
               std::shared_ptr<cleanup::Runtime> const& runtime){
    auto& roots=LocalWeather()->roots;
    auto root=node;
    for(unsigned i=0;i<80;++i){
        auto parent=Media::VisualTreeHelper::GetParent(root);
        if(!parent)break;
        root=parent;
    }
    for(auto it=roots.begin();it!=roots.end();){
        auto old=it->get();
        if(!old)it=roots.erase(it);
        else{if(old==root)return;++it;}
    }
    if(roots.size()>=128){Log(L"P1 root scan limit reached");return;}
    auto weak=make_weak(root);roots.push_back(weak);
    dispatcherSource.Dispatcher().RunAsync(Windows::UI::Core::CoreDispatcherPriority::Low,[weak,owner=std::weak_ptr(runtime)](){
        auto runtime=owner.lock();
        if (!runtime || runtime->stopping()) return;
        try{if(auto r=weak.get()){
            unsigned budget=4096;
            Log(L"P1 observed root class="+std::wstring(get_class_name(r).c_str()));
            ScanRoot(r,0,budget,runtime);
            if(!budget)Log(L"P1 root scan truncated");
        }}catch(...){LogException(L"P1 root scan");}
    });
}
void ObserveElement(FrameworkElement const& element,bool candidate,bool rootEvent,
                    std::shared_ptr<cleanup::Runtime> const& runtime) {
    if (runtime->stopping()) return;
    auto& seen=LocalWeather()->observedRoot;
    if (seen && !rootEvent && !candidate) return;
    auto dispatcher=element.Dispatcher();
    if (!runtime->trackUi(reinterpret_cast<uintptr_t>(get_abi(dispatcher)),LocalWeather(),[dispatcher] { return ClearDispatcher(dispatcher); })) return;
    if (candidate) {
        for (DependencyObject node=element; node; node=Media::VisualTreeHelper::GetParent(node)) {
            if (auto f=node.try_as<FrameworkElement>(); f && WeatherButton(get_class_name(f))) {
                QueueWeather(f,runtime); break;
            }
        }
    }
    if (!seen || rootEvent) { QueueRoot(element,element,runtime); seen=true; }
}
