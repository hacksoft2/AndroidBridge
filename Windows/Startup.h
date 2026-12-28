#pragma once

namespace startup {
constexpr wchar_t runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t name[]=L"HacksoftBridge";
wstring command(const wstring& path){
    return L"\""+path+L"\" --tray";
}
wstring executable(){
    wchar_t path[32768]{};
    DWORD count=GetModuleFileNameW(nullptr,path,32768);
    setup::require(count&&count<32768,L"Windows could not locate Hacksoft Bridge.");
    return path;
}
wstring registered(const wchar_t* subkey=runKey){
    wchar_t value[32768]{};DWORD bytes=sizeof value;
    auto result=RegGetValueW(HKEY_CURRENT_USER,subkey,name,RRF_RT_REG_SZ,nullptr,value,&bytes);
    setup::require(result==ERROR_SUCCESS||result==ERROR_FILE_NOT_FOUND,
        L"Windows could not read your startup preference.");
    return value;
}
bool enabled(){
    return !registered().empty();
}
void configure(bool enable,const wstring& path,const wchar_t* subkey=runKey){
    const auto current=registered(subkey);
    if(!enable&&current.empty())return;
    const auto next=command(path);
    if(enable){
        setup::require(next.size()<260,L"Choose a shorter installation path to start Bridge with Windows.");
        if(current==next)return;
    }
    auto result=enable?RegSetKeyValueW(HKEY_CURRENT_USER,subkey,name,REG_SZ,next.c_str(),(DWORD)((next.size()+1)*sizeof(wchar_t))):
        RegDeleteKeyValueW(HKEY_CURRENT_USER,subkey,name);
    setup::require(result==ERROR_SUCCESS&&registered(subkey)==(enable?next:L""),
        L"Windows could not change the startup preference for this account.");
}
void set(bool enabled){configure(enabled,executable());}
}
namespace onboarding {void open(HWND owner);}
