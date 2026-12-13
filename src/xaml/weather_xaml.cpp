#include "../shared/all.h"
// XAML DLL entry points (MSVC x64 C linkage)
#pragma comment(linker, "/EXPORT:DllGetClassObject")
#pragma comment(linker, "/EXPORT:DllCanUnloadNow")
#include <algorithm>



#include <memory>
#include <chrono>
#include <vector>
#include <cstring>
#include <ocidl.h>
#include <xamlom.h>
#undef GetCurrentTime
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.Foundation.Collections.h>
using namespace winrt;
using namespace Windows::UI::Xaml;
using namespace Windows::UI::Xaml::Controls;
namespace {
#include "../diagnostics/xaml_logging.inc"
#include "../ui/weather_watch.inc"
#include "observer.inc"
#include "tap.inc"
