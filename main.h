#pragma once
// GENERATED from src by scripts/create_main.bat; do not edit manually.

// ===== shared =====
#include <windows.h>
#include <unknwn.h>
#include <string_view>
inline constexpr CLSID TapId={0x41e438b1,0x7914,0x4c6c,{0x92,0x4a,0x3f,0xb9,0x73,0x11,0x5e,0x82}};
inline constexpr wchar_t Greeting[]=L"你好。";
inline constexpr wchar_t Marker[]=L"WeatherStartHello";
inline constexpr bool WeatherButton(std::wstring_view name){return name==L"Taskbar.AugmentedEntryPointButton";}


// ===== diagnostics =====
#include <windows.h>
#include <string>
#include <string_view>
#include <filesystem>
#include <sstream>
#include <iomanip>

namespace diagnostics {
inline std::filesystem::path directory(HMODULE module=nullptr) {
    wchar_t path[32768]{};
    DWORD n=GetModuleFileNameW(module,path,32768);
    if(!n || n>=32768) return {};
    return std::filesystem::path(std::wstring(path,n)).parent_path();
}
inline std::wstring hr(HRESULT value) {
    std::wostringstream s;
    s<<L"0x"<<std::uppercase<<std::hex<<std::setw(8)<<std::setfill(L'0')
     <<static_cast<unsigned long>(value);
    return s.str();
}
inline void formatLine(std::wostream& output, SYSTEMTIME const& t, DWORD threadId,
                       std::wstring_view line) {
    output << t.wYear << L"-" << t.wMonth << L"-" << t.wDay << L"T" << t.wHour << L":"
           << t.wMinute << L":" << t.wSecond << L"." << t.wMilliseconds << L"Z pid="
           << GetCurrentProcessId() << L" tid=" << threadId << L" " << line << L"\r\n";
}
inline bool appendText(std::filesystem::path const& dir, wchar_t const* name,
                       std::wstring const& str) {
    if(dir.empty() || str.empty())return false;
    int n=WideCharToMultiByte(CP_UTF8,0,str.data(),static_cast<int>(str.size()),nullptr,0,nullptr,nullptr);
    if(n<=0)return false;
    std::string utf8(n,'\0');
    if(!WideCharToMultiByte(CP_UTF8,0,str.data(),static_cast<int>(str.size()),utf8.data(),n,nullptr,nullptr))return false;
    auto path=dir/name;
    HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                           nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE){OutputDebugStringW(L"Weather_Start: diagnostic file open failed\n");return false;}
    DWORD written=0;
    bool ok=WriteFile(file,utf8.data(),static_cast<DWORD>(utf8.size()),&written,nullptr) && written==utf8.size();
    CloseHandle(file);
    return ok;
}
inline bool append(std::filesystem::path const& dir, wchar_t const* name,
                   std::wstring_view line) noexcept {
    try {
        SYSTEMTIME now{};
        GetSystemTime(&now);
        std::wostringstream output;
        formatLine(output, now, GetCurrentThreadId(), line);
        return appendText(dir, name, output.str());
    } catch(...) { return false; }
}
inline std::wstring clean(std::wstring_view value) {
    std::wstring s(value);
    for(auto& ch:s)if(ch==L'\n'||ch==L'\r'||ch==L'\t')ch=L' ';
    return s;
}
}


// ===== async_log =====
#include <algorithm>
#include <cstdint>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

namespace diagnostics {
enum class LogFile { events, tree };
struct LogEntry {
    LogFile file;
    SYSTEMTIME time;
    DWORD thread;
    std::wstring text;
};

class LogQueue {
public:
    static constexpr size_t capacity = 4096;
    static constexpr size_t batchSize = 256;

    void push(LogEntry entry) {
        if (entries.size() == capacity) {
            ++dropped;
        } else {
            entries.push_back(std::move(entry));
        }
    }
    std::vector<LogEntry> take(uint64_t& lost) {
        std::vector<LogEntry> batch;
        const auto count = (std::min)(entries.size(), batchSize);
        batch.reserve(count);
        for (size_t i = 0; i < count; ++i) {
            batch.push_back(std::move(entries.front()));
            entries.pop_front();
        }
        lost = std::exchange(dropped, 0);
        return batch;
    }
    bool empty() const { return entries.empty(); }
private:
    std::deque<LogEntry> entries;
    uint64_t dropped = 0;
};

class AsyncLog {
public:
    void push(LogFile file, std::wstring_view message) noexcept {
        try {
            SYSTEMTIME time{};
            GetSystemTime(&time);
            LogEntry entry{file, time, GetCurrentThreadId(), std::wstring(message)};
            std::lock_guard lock(mutex);
            queue.push(std::move(entry));
            if (!scheduled) schedule();
        } catch (...) {}
    }
private:
    std::mutex mutex;
    LogQueue queue;
    bool scheduled = false;
    HMODULE module = nullptr;

    // Called under the mutex. A one-shot timer owns one module reference until
    // the callback has returned, including in a host that releases its COM objects.
    void schedule() {
        HMODULE hold{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                reinterpret_cast<LPCWSTR>(&flush), &hold)) return;
        auto timer = CreateThreadpoolTimer(flush, this, nullptr);
        if (!timer) { FreeLibrary(hold); return; }
        module = hold;
        scheduled = true;
        LARGE_INTEGER due{};
        due.QuadPart = -500LL * 10000;
        FILETIME when{due.LowPart, static_cast<DWORD>(due.HighPart)};
        SetThreadpoolTimer(timer, &when, 0, 0);
    }
    static void CALLBACK flush(PTP_CALLBACK_INSTANCE instance, void* context, PTP_TIMER timer) noexcept {
        auto& self = *static_cast<AsyncLog*>(context);
        HMODULE hold;
        { std::lock_guard lock(self.mutex); hold = self.module; }
        FreeLibraryWhenCallbackReturns(instance, hold);
        CloseThreadpoolTimer(timer);
        try {
            const auto dir = directory(hold);
            for (;;) {
                uint64_t dropped;
                std::vector<LogEntry> batch;
                {
                    std::lock_guard lock(self.mutex);
                    if (self.queue.empty()) { self.scheduled = false; return; }
                    batch = self.queue.take(dropped);
                }
                std::wostringstream events, tree;
                for (auto const& line : batch)
                    formatLine(line.file == LogFile::events ? events : tree, line.time, line.thread, line.text);
                if (dropped) {
                    SYSTEMTIME now{};
                    GetSystemTime(&now);
                    formatLine(events, now, GetCurrentThreadId(), L"Log queue dropped=" + std::to_wstring(dropped));
                }
                if (events.tellp() > 0) appendText(dir, L"WeatherXaml.log", events.str());
                if (tree.tellp() > 0) appendText(dir, L"XamlTree.txt", tree.str());
            }
        } catch (...) {
            std::lock_guard lock(self.mutex);
            self.scheduled = false;
        }
    }
};
}


// ===== layout_policy =====
#include <cmath>
#include <string_view>
#include <optional>
namespace layout {
inline bool positive(double value){return std::isfinite(value)&&value>0;}
inline bool validSize(double w,double h){return positive(w)&&positive(h);}
inline bool inside(double x,double y,double w,double h,double outerW,double outerH){
    constexpr double epsilon=0.5;
    return validSize(w,h)&&validSize(outerW,outerH)&&std::isfinite(x)&&std::isfinite(y)&&
        x>=-epsilon&&y>=-epsilon&&x+w<=outerW+epsilon&&y+h<=outerH+epsilon;
}
struct Box { double x, y, width, height; };
inline bool fits(Box item, Box outer) {
    return inside(item.x-outer.x,item.y-outer.y,item.width,item.height,outer.width,outer.height);
}
inline std::optional<Box> besideWeather(Box button, Box weather, double width, double height) {
    if (!fits(weather,button)) return {};
    const double right=weather.x+weather.width;
    const double spare=button.x+button.width-right-width;
    if (!std::isfinite(spare) || spare<2) return {};
    const double gap=spare<6 ? spare : 6;
    Box desired{right+gap,button.y+(button.height-height)/2,width,height};
    if (!fits(desired,button)) return {};
    return desired;
}
inline constexpr bool weatherGrid(std::wstring_view name){return name==L"AugmentedEntryPointContentGrid";}
}


// ===== weather_state =====
#include <optional>

namespace layout {
struct WeatherSample {
    double width, height, panelWidth, panelHeight, gridWidth, gridHeight;
    unsigned children, rows, columns, cards, measuredCards;
    bool ready() const {
        return validSize(width,height) && validSize(panelWidth,panelHeight) &&
               validSize(gridWidth,gridHeight) && children && cards && measuredCards;
    }
    bool matches(WeatherSample const& other) const {
        const auto close=[](double a, double b) { return std::abs(a-b) < 0.5; };
        return close(width,other.width) && close(height,other.height) &&
               close(panelWidth,other.panelWidth) && close(panelHeight,other.panelHeight) &&
               close(gridWidth,other.gridWidth) && close(gridHeight,other.gridHeight) &&
               children==other.children && rows==other.rows && columns==other.columns &&
               cards==other.cards && measuredCards==other.measuredCards;
    }
};
enum class Readiness { waiting, measuring, ready };
class Stability {
public:
    void reset() { baseline.reset(); count=0; }
    Readiness observe(WeatherSample const& sample) {
        if (!sample.ready()) { reset(); return Readiness::waiting; }
        if (!baseline || !baseline->matches(sample)) { baseline=sample; count=0; }
        if (count<4) ++count;
        return count==4 ? Readiness::ready : Readiness::measuring;
    }
private:
    std::optional<WeatherSample> baseline;
    unsigned count=0;
};
}



// ===== greeting =====
#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>

namespace greeting {
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
inline bool hasMarker(Panel const& parent) {
    for (auto const& child : parent.Children())
        if (auto e=child.try_as<FrameworkElement>(); e && e.Name()==Marker) return true;
    return false;
}
inline TextBlock appendPeer(Panel const& panel, Grid const& weather) {
    if (hasMarker(panel) || hasMarker(weather)) return nullptr;
    TextBlock text;
    text.Name(Marker);
    text.Text(Greeting);
    text.FontSize(12);
    text.TextWrapping(TextWrapping::NoWrap);
    text.HorizontalAlignment(HorizontalAlignment::Left);
    text.VerticalAlignment(VerticalAlignment::Center);
    text.IsHitTestVisible(false);
    text.Opacity(0);
    text.RenderTransform(Media::TranslateTransform{});
    panel.Children().Append(text);
    return text;
}
class Attachment {
public:
    bool install(Panel const& panel, Grid const& weather) {
        if (auto existing=parent.get(); existing && existing==panel && content.get()==weather &&
            present(panel,weather)) return false;
        remove();
        auto text=appendPeer(panel,weather);
        parent=winrt::make_weak(panel);
        content=winrt::make_weak(weather);
        if (text) peer=winrt::make_weak(text);
        owned=static_cast<bool>(text);
        return owned;
    }
    bool intact(Panel const& panel, Grid const& grid) const {
        if (!panel || !grid || parent.get()!=panel || content.get()!=grid) return false;
        uint32_t index{};
        return panel.Children().IndexOf(grid,index) && present(panel,grid);
    }
    void remove() {
        if (auto text=peer.get()) {
            auto p=Media::VisualTreeHelper::GetParent(text);
            auto panel=p ? p.try_as<Panel>() : parent.get();
            if (p && !panel) throw winrt::hresult_error(E_UNEXPECTED,L"Owned greeting has an unsupported parent");
            uint32_t index{};
            if (panel && panel.Children().IndexOf(text,index)) panel.Children().RemoveAt(index);
        }
        peer={}; parent={}; content={}; owned=false;
    }
    TextBlock text() const { return peer.get(); }
    Panel panel() const { return parent.get(); }
    Grid grid() const { return content.get(); }
private:
    winrt::weak_ref<Panel> parent;
    winrt::weak_ref<Grid> content;
    winrt::weak_ref<TextBlock> peer;
    bool owned=false;
    bool present(Panel const& panel, Grid const& grid) const {
        if (!owned) return hasMarker(panel) || hasMarker(grid);
        auto text=peer.get();
        uint32_t index{};
        return text && panel.Children().IndexOf(text,index);
    }
};
inline layout::Box bounds(FrameworkElement const& element, UIElement const& relative) {
    winrt::Windows::Foundation::Rect local{0,0,static_cast<float>(element.ActualWidth()),
                                              static_cast<float>(element.ActualHeight())};
    auto r=element.TransformToVisual(relative).TransformBounds(local);
    return {r.X,r.Y,r.Width,r.Height};
}
enum class Placement { pending, visible, noSpace };
inline Placement position(TextBlock const& text, Panel const& panel, Grid const& weather,
                          FrameworkElement const& button) {
    auto hide=[&](Placement state) { if (text.Opacity()!=0) text.Opacity(0); return state; };
    const auto current=bounds(text,panel);
    if (!layout::validSize(current.width,current.height)) return hide(Placement::pending);
    const auto outer=bounds(button,panel);
    const auto content=bounds(weather,panel);
    auto wanted=layout::besideWeather(outer,content,current.width,current.height);
    if (!wanted) return hide(Placement::noSpace);
    // Account for explicit clips that apply to the peer, in the same coordinates.
    for (DependencyObject n=panel; n; n=Media::VisualTreeHelper::GetParent(n)) {
        if (auto ui=n.try_as<UIElement>()) {
            if (auto clip=ui.Clip()) {
                auto r=clip.Bounds();
                r=ui.TransformToVisual(panel).TransformBounds(r);
                if (!layout::fits(*wanted,{r.X,r.Y,r.Width,r.Height})) return hide(Placement::noSpace);
            }
        }
        if (n==button) break;
    }
    auto move=text.RenderTransform().as<Media::TranslateTransform>();
    const double dx=wanted->x-current.x, dy=wanted->y-current.y;
    if (std::abs(dx)>0.125) move.X(move.X()+dx);
    if (std::abs(dy)>0.125) move.Y(move.Y()+dy);
    const auto actual=bounds(text,panel);
    if (!layout::fits(actual,outer) || actual.x<content.x+content.width-0.5 ||
        std::abs(actual.x-wanted->x)>0.5 || std::abs(actual.y-wanted->y)>0.5)
        return hide(Placement::pending);
    if (text.Opacity()!=1) text.Opacity(1);
    return Placement::visible;
}
}


// ===== cleanup_request =====
#include <windows.h>
#include <iostream>
#include <vector>

namespace cleanup {
inline constexpr wchar_t windowClass[]=L"WeatherStart.Weather.Cleanup.v1";
inline constexpr UINT removeMessage=WM_APP+49;
enum class Result { absent, removed, failed };

inline Result request(DWORD ownerPid) {
    std::vector<HWND> receivers;
    HWND after=nullptr;
    while ((after=FindWindowExW(HWND_MESSAGE,after,windowClass,nullptr))!=nullptr) {
        DWORD pid{};
        GetWindowThreadProcessId(after,&pid);
        if (pid==ownerPid) receivers.push_back(after);
    }
    for (auto receiver : receivers) {
        DWORD_PTR acknowledged=0;
        SetLastError(ERROR_SUCCESS);
        auto sent=SendMessageTimeoutW(receiver,removeMessage,0,0,SMTO_BLOCK|SMTO_ABORTIFHUNG,
                                      15000,&acknowledged);
        if (!sent || acknowledged!=1) {
            DWORD pid{};
            if (!GetWindowThreadProcessId(receiver,&pid) || pid!=ownerPid) continue;
            return Result::failed;
        }
    }
    return receivers.empty() ? Result::absent : Result::removed;
}
inline int removeCurrentGreeting() {
    DWORD pid{};
    if (!GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd",nullptr),&pid) || !pid) {
        std::wcerr<<L"Could not identify the taskbar in this session.\n";
        return 2;
    }
    switch (request(pid)) {
    case Result::absent: std::wcout<<L"No active Weather_Start cleanup endpoint in this taskbar session.\n"; return 0;
    case Result::removed: std::wcout<<L"Greeting removed and XAML observers disconnected.\n"; return 0;
    default: std::wcerr<<L"Cleanup did not complete. Run WeatherXamlUnload.exe again to retry.\n"; return 1;
    }
}
}


// ===== cleanup_runtime =====
#include <winrt/Windows.Foundation.h>
#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace cleanup {
// One receiver for all subscriptions to this DLL. Its MTA worker can wait for
// individual XAML apartments without blocking any of their message pumps.
class Runtime : public std::enable_shared_from_this<Runtime> {
public:
    using Action=std::function<winrt::Windows::Foundation::IAsyncAction()>;
    static std::shared_ptr<Runtime> subscribe(uintptr_t key, Action disconnect) {
        std::lock_guard lock(mutex);
        auto active=current.lock();
        if (!active || active->retired) {
            active=std::make_shared<Runtime>();
            active->start();
            current=active;
        }
        if (active->closing) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_BUSY));
        active->sites.emplace(key,Registration{std::move(disconnect),{}});
        return active;
    }
    bool stopping() const { return closing.load(); }
    bool trackUi(uintptr_t dispatcher, std::weak_ptr<void> owner, Action clear) {
        std::lock_guard lock(mutex);
        if (closing) return false;
        dispatchers.try_emplace(dispatcher,Registration{std::move(clear),std::move(owner)});
        return true;
    }
    void forget(uintptr_t key, bool closeWhenEmpty) {
        std::lock_guard lock(mutex);
        sites.erase(key);
        if (sites.empty() && closeWhenEmpty && !closing.exchange(true))
            PostMessageW(window,removeMessage,0,0);
    }
private:
    struct Registration {
        Action close;
        std::optional<std::weak_ptr<void>> owner;
        bool expired() const { return owner && owner->expired(); }
    };
    using Actions=std::map<uintptr_t,Registration>;
    inline static std::mutex classMutex;
    inline static std::mutex mutex;
    inline static std::weak_ptr<Runtime> current;
    Actions sites,dispatchers;
    std::atomic_bool closing=false;
    bool retired=false;
    HWND window=nullptr;

    static LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM w,LPARAM l) noexcept {
        if (msg==WM_NCCREATE) {
            auto create=reinterpret_cast<CREATESTRUCTW*>(l);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        if (msg==removeMessage && w==0 && l==0) {
            auto runtime=reinterpret_cast<Runtime*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
            try {
                if (!runtime || !runtime->clean()) return 0;
                // Retire the receiver before the sender can start the next session.
                DestroyWindow(hwnd);
                PostQuitMessage(0);
                return 1;
            } catch (...) { return 0; }
        }
        // End this worker only after the owned resources have been released.
        if (msg==WM_CLOSE) return 0;
        return DefWindowProcW(hwnd,msg,w,l);
    }
    void start() {
        std::promise<HWND> ready;
        auto opened=ready.get_future();
        std::thread([self=shared_from_this(),ready=std::move(ready)]() mutable {
            HMODULE module{};
            HWND hwnd=nullptr;
            bool initialized=false;
            try {
                winrt::init_apartment(winrt::apartment_type::multi_threaded);
                initialized=true;
                winrt::check_bool(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&windowProc),&module));
                {
                    std::lock_guard classLock(classMutex);
                    WNDCLASSW wc{};
                    wc.hInstance=module; wc.lpfnWndProc=windowProc; wc.lpszClassName=windowClass;
                    if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) winrt::throw_last_error();
                    hwnd=CreateWindowExW(0,windowClass,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,module,self.get());
                    winrt::check_bool(hwnd!=nullptr);
                }
                ready.set_value(hwnd);
                MSG msg{};
                while (GetMessageW(&msg,nullptr,0,0)>0) DispatchMessageW(&msg);
            } catch (...) {
                if (!hwnd) ready.set_exception(std::current_exception());
            }
            {
                std::lock_guard classLock(classMutex);
                if (hwnd && GetWindowThreadProcessId(hwnd,nullptr)==GetCurrentThreadId()) DestroyWindow(hwnd);
                if (module) UnregisterClassW(windowClass,module);
            }
            if (initialized) winrt::uninit_apartment();
        }).detach();
        window=opened.get();
    }
    void drain(Actions& registered) {
        Actions pending;
        { std::lock_guard lock(mutex); pending=registered; }
        for (auto const& [key,registration] : pending) {
            if (!registration.expired()) {
                try { registration.close().get(); }
                catch (...) { if (!registration.expired()) continue; }
            }
            std::lock_guard lock(mutex);
            registered.erase(key);
        }
    }
    bool clean() {
        closing=true;
        drain(sites);
        drain(dispatchers);
        std::lock_guard lock(mutex);
        if (!sites.empty() || !dispatchers.empty()) return false;
        retired=true;
        return true;
    }
};
}
