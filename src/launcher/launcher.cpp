#include "../diagnostics/diagnostics.h"
#include "../ui/identity.h"
#include "../interface/text.h"
#include <filesystem>
#include <iostream>
#include <winrt/base.h>
#include <xamlom.h>
int wmain(int argc,wchar_t** argv){
    if(argc==2 && std::wstring_view(argv[1])==L"--self-test"){
        auto h=LoadLibraryExW(L"Windows.UI.Xaml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!h)return 1;
        auto ok=GetProcAddress(h,"InitializeXamlDiagnosticsEx")!=nullptr;
        FreeLibrary(h);return ok?0:1;
    }
    const std::wstring_view option=argc>1 ? argv[1] : L"";
    if ((argc==3 && (option==L"--text" || option==L"--mosaic")) ||
        (argc==4 && option==L"--normal")) {
        auto result=option==L"--text" ? weather_ipc::sendToTaskbar(argv[2]) :
            weather_ipc::sendDisplay({option==L"--mosaic" ? weather_ipc::Mode::mosaic : weather_ipc::Mode::normal,
                                      argv[2],argc==4 ? argv[3] : L""});
        switch (result) {
        case weather_ipc::SendResult::accepted: std::wcout<<L"Text accepted (visibility depends on layout).\n"; return 0;
        case weather_ipc::SendResult::absent: std::wcerr<<L"No active Weather_Start endpoint.\n"; return 3;
        default: std::wcerr<<L"Text rejected or receiver timed out.\n"; return 4;
        }
    }
    if (argc != 1) {
        std::wcerr << L"Usage: Weather_Start.exe [--text \"message\" | --normal \"Title\" \"Message\" | --mosaic \"text\"]\nUse WeatherXamlUnload.exe to remove the greeting.\n";
        return 2;
    }
    try{
        winrt::init_apartment();
        DWORD pid=0;
        auto tray=FindWindowW(L"Shell_TrayWnd",nullptr);
        if(!tray || !GetWindowThreadProcessId(tray,&pid))return 2;
        wchar_t exe[32768]{};
        if(!GetModuleFileNameW(nullptr,exe,32768))return 3;
        auto dir=std::filesystem::path(exe).parent_path();
        auto dll=dir/L"WeatherXaml.dll";
        if(!diagnostics::append(dir,L"WeatherXaml.log",L"Launcher: Explorer PID="+std::to_wstring(pid)))std::wcerr<<L"Cannot write diagnostic log\n";
        std::wcout<<L"Log: "<<(dir/L"WeatherXaml.log").wstring()<<L"\nTree: "<<(dir/L"XamlTree.txt").wstring()<<L"\n";
        if(!std::filesystem::exists(dll)){std::wcerr<<L"Missing WeatherXaml.dll\n";return 4;}
        auto module=LoadLibraryExW(L"Windows.UI.Xaml.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)return 5;
        using Init=HRESULT(WINAPI*)(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,CLSID,LPCWSTR);
        auto init=reinterpret_cast<Init>(GetProcAddress(module,"InitializeXamlDiagnosticsEx"));
        if(!init)return 6;
        wchar_t system[32768]{};
        if(!GetSystemDirectoryW(system,32768))return 7;
        auto xaml=std::filesystem::path(system)/L"Windows.UI.Xaml.dll";
        HRESULT hr=E_FAIL;
        unsigned connected=0;
        for(int i=1;i<=20;++i){
            auto endpoint=L"VisualDiagConnection"+std::to_wstring(i);
            hr=init(endpoint.c_str(),pid,xaml.c_str(),dll.c_str(),TapId,L"");
            diagnostics::append(dir,L"WeatherXaml.log",endpoint+L" HRESULT="+diagnostics::hr(hr));
            if(SUCCEEDED(hr))++connected;
            // Other names may refer to separate XAML diagnostic endpoints.
            // Keep the search bounded; log every result, not just the first success.
        }
        std::wcout<<L"Last endpoint HRESULT: 0x"<<std::hex<<static_cast<unsigned>(hr)<<L"\n";
        std::wcout<<L"Successful endpoints: "<<std::dec<<connected<<L"/20 (not proof of target discovery)\n";
        return connected?0:8;
    }catch(winrt::hresult_error const& e){diagnostics::append(diagnostics::directory(),L"WeatherXaml.log",L"Launcher exception HRESULT="+diagnostics::hr(e.code())+L" "+e.message().c_str());return 9;}catch(...){diagnostics::append(diagnostics::directory(),L"WeatherXaml.log",L"Launcher unknown exception");return 9;}
}
