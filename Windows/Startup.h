#pragma once

namespace startup {
constexpr wchar_t runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t name[]=L"HacksoftBridge";
enum class Restore { None, Wifi, Adb };
constexpr wchar_t wifiArgs[]=L"--tray --hotspot";
constexpr wchar_t adbArgs[]=L"--tray --hotspot --adb";
Restore parse(const wstring& args){
    return args==adbArgs?Restore::Adb:args==wifiArgs?Restore::Wifi:Restore::None;
}
Restore preference(const wstring& entry){
    auto end=entry.rfind(L"\" ");
    return end==wstring::npos?Restore::None:parse(entry.substr(end+2));
}
wstring command(const wstring& path,Restore action=Restore::None){
    return L"\""+path+L"\" "+(action==Restore::Adb?adbArgs:action==Restore::Wifi?wifiArgs:L"--tray");
}
wstring executable(){
    wchar_t path[32768]{};
    DWORD count=GetModuleFileNameW(nullptr,path,32768);
    setup::require(count&&count<32768,L"Windows could not locate Hacksoft Android Bridge.");
    return path;
}
wstring registered(const wchar_t* subkey=runKey){
    wchar_t value[32768]{};DWORD bytes=sizeof value;
    auto result=RegGetValueW(HKEY_CURRENT_USER,subkey,name,RRF_RT_REG_SZ,nullptr,value,&bytes);
    setup::require(result==ERROR_SUCCESS||result==ERROR_FILE_NOT_FOUND,
        L"Windows could not read your startup preference.");
    return value;
}
// Only the Windows sign-in command requests reconnection. A normal launch does nothing.
inline Restore launchMode=Restore::None;
struct SignIn {
    Restore pending=Restore::None;
    ULONGLONG until=0;
    Restore take(ULONGLONG now,bool allowed){
        auto action=allowed&&now<=until?pending:Restore::None;
        pending=Restore::None;
        return action;
    }
};
void configure(bool enable,const wstring& path,const wchar_t* subkey=runKey,Restore action=Restore::None){
    const auto current=registered(subkey);
    if(!enable&&current.empty())return;
    const auto next=command(path,action);
    if(enable){
        setup::require(next.size()<260,L"Choose a shorter installation path to start Bridge with Windows.");
        if(current==next)return;
    }
    auto result=enable?RegSetKeyValueW(HKEY_CURRENT_USER,subkey,name,REG_SZ,next.c_str(),(DWORD)((next.size()+1)*sizeof(wchar_t))):
        RegDeleteKeyValueW(HKEY_CURRENT_USER,subkey,name);
    setup::require(result==ERROR_SUCCESS&&registered(subkey)==(enable?next:L""),
        L"Windows could not change the startup preference for this account.");
}
bool checked(HWND h,int id){return IsDlgButtonChecked(h,id)==BST_CHECKED;}
void update(HWND h,int parent,bool allowWifi){
    bool wifi=checked(h,parent)&&allowWifi;
    if(!wifi)CheckDlgButton(h,START_HOTSPOT,BST_UNCHECKED);
    EnableWindow(GetDlgItem(h,START_HOTSPOT),wifi);
    bool adb=wifi&&checked(h,START_HOTSPOT);
    if(!adb)CheckDlgButton(h,START_ADB,BST_UNCHECKED);
    EnableWindow(GetDlgItem(h,START_ADB),adb);
}
void load(HWND h,int parent,bool allowWifi){
    auto entry=registered();
    auto action=preference(entry);
    CheckDlgButton(h,parent,entry.empty()?BST_UNCHECKED:BST_CHECKED);
    CheckDlgButton(h,START_HOTSPOT,action==Restore::None?BST_UNCHECKED:BST_CHECKED);
    CheckDlgButton(h,START_ADB,action==Restore::Adb?BST_CHECKED:BST_UNCHECKED);
    update(h,parent,allowWifi);
}
void commit(HWND h,int parent,bool allowWifi){
    update(h,parent,allowWifi);
    auto action=checked(h,START_ADB)?Restore::Adb:checked(h,START_HOTSPOT)?Restore::Wifi:Restore::None;
    configure(checked(h,parent),executable(),runKey,action);
}
}
namespace onboarding {void open(HWND owner);}
