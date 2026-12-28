#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#pragma comment(lib,"user32")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

int WINAPI wWinMain(HINSTANCE app,HINSTANCE,LPWSTR args,int){
    wchar_t file[32768]{};
    DWORD count=GetModuleFileNameW(nullptr,file,32768);
    if(!count||count>=32768)return 1;
    std::wstring path(file);
    path.resize(path.find_last_of(L'\\')+1);
    path+=L"HacksoftBridge.Core.dll";
    auto core=LoadLibraryExW(path.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    using Desktop=int (WINAPI*)(HINSTANCE,LPWSTR);
    auto run=core?reinterpret_cast<Desktop>(GetProcAddress(core,"HB_RunDesktopV1")):nullptr;
    if(!run){
        if(wcscmp(args,L"--self-test"))
            MessageBoxW(nullptr,L"Keep HacksoftBridge.Core.dll next to HacksoftBridge.exe. Extract both files from the same release or run setup again.",L"Hacksoft Android Bridge",MB_ICONERROR);
        return 1;
    }
    return run(app,args);
}
