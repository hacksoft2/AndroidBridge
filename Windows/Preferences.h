#pragma once
// Keep the public registry names independent of the original dialog IDs.
// The desktop and PowerShell share this map. All paths are per Windows user.
namespace preferences {
struct Entry {
    const wchar_t *legacy,*section,*name;
    bool fromRoot=false;
};
constexpr Entry entries[]={
    {L"RestoreHotspot",L"WiFi",L"RestoreOnReturn"},
    {L"RestartIfAway",L"WiFi",L"RestartIfAway"},
    {L"ReconnectAdb",L"ADB",L"ReconnectOnHotspot"},
    {L"AdbPaused",L"ADB",L"RecoveryPaused"},
    {L"410",L"Scrcpy",L"LegacyLaunch"},
    {L"411",L"Scrcpy",L"AudioOnPC"},
    {L"412",L"Scrcpy",L"ViewOnly"},
    {L"413",L"Scrcpy",L"ScreenOff"},
    {L"414",L"Scrcpy",L"FitHeight"},
    {L"415",L"Scrcpy",L"AutoTrim"},
    {L"416",L"Scrcpy",L"Fullscreen"},
    {L"417",L"Scrcpy",L"Borderless"},
    {L"419",L"Scrcpy",L"MaxSize"},
    {L"420",L"Scrcpy",L"MaxFps"},
    {L"421",L"Scrcpy",L"WindowWidth"},
    {L"422",L"Scrcpy",L"WindowHeight"},
    {L"423",L"Scrcpy",L"TrimTop"},
    {L"424",L"Scrcpy",L"TrimBottom"},
    {L"Rotation",L"Scrcpy",L"Rotation"},
    {L"Scrcpy executable",L"Scrcpy",L"Executable"},
    {L"432",L"ADB",L"RemovePrivateData"},
    {L"Mode",L"ADB",L"Mode"},
    {L"Last address",L"ADB",L"LastAddress"},
    {L"433",L"WiFi",L"RequestHotspot"},
    {L"WiFi",L"WiFi",L"Profile"},
    {L"Profile selected",L"WiFi",L"ProfileSelected"},
    {L"Phone SSID",L"WiFi",L"PhoneSSID"},
    {L"Hotspot choice",L"WiFi",L"HotspotChoice"},
    {L"ScreenshotFolder",L"ADB",L"ScreenshotFolder",true},
    {L"ReceiveFolder",L"ADB",L"ReceiveFolder",true},
    {L"LogFolder",L"ADB",L"LogFolder",true},
    {L"ToolsVersion",L"ADB",L"ToolsVersion",true},
};
const Entry* find(const wstring& legacy){
    for(auto& entry:entries)if(legacy==entry.legacy)return &entry;
    return nullptr;
}
wstring path(const wstring& base,const Entry& entry){return base+L"\\"+entry.section;}
wstring source(const wstring& base,const Entry& entry){return entry.fromRoot?base:base+L"\\Mirror";}
LSTATUS query(const wstring& key,const wchar_t* name,wstring& value){
    wchar_t data[2048]{};DWORD bytes=sizeof data;
    auto result=RegGetValueW(HKEY_CURRENT_USER,key.c_str(),name,RRF_RT_REG_SZ,nullptr,data,&bytes);
    if(result==ERROR_SUCCESS)value=data;
    return result;
}
bool put(const wstring& key,const wchar_t* name,const wstring& value){
    return RegSetKeyValueW(HKEY_CURRENT_USER,key.c_str(),name,REG_SZ,value.c_str(),
        (DWORD)((value.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}
void migrate(const wstring& base){
    auto old=base+L"\\Mirror";
    for(auto& entry:entries){
        auto src=source(base,entry),dst=path(base,entry);
        wstring original,current,check;
        if(query(src,entry.legacy,original)!=ERROR_SUCCESS)continue;
        auto destinationStatus=query(dst,entry.name,current);
        if(destinationStatus==ERROR_FILE_NOT_FOUND&&!put(dst,entry.name,original))continue;
        // Never replace an existing preference or remove a conflicting legacy value.
        if(query(dst,entry.name,current)==ERROR_SUCCESS&&original==current&&
           query(src,entry.legacy,check)==ERROR_SUCCESS&&check==original)
            RegDeleteKeyValueW(HKEY_CURRENT_USER,src.c_str(),entry.legacy);
    }
    HKEY key{};
    if(RegOpenKeyExW(HKEY_CURRENT_USER,old.c_str(),0,KEY_READ,&key)==ERROR_SUCCESS){
        DWORD subkeys=0,values=0;
        auto result=RegQueryInfoKeyW(key,nullptr,nullptr,nullptr,&subkeys,nullptr,nullptr,&values,nullptr,nullptr,nullptr,nullptr);
        RegCloseKey(key);
        if(result==ERROR_SUCCESS&&!subkeys&&!values)RegDeleteKeyW(HKEY_CURRENT_USER,old.c_str());
    }
}
// Rename the whole tree atomically. Never merge two accounts' pairing data.
bool moveRoot(const wchar_t* publisher){
    HKEY parent{};
    auto result=RegOpenKeyExW(HKEY_CURRENT_USER,publisher,0,KEY_READ|KEY_WRITE,&parent);
    if(result==ERROR_FILE_NOT_FOUND)return true;
    if(result!=ERROR_SUCCESS)return false;
    HKEY current{};
    result=RegOpenKeyExW(parent,L"Android Bridge",0,KEY_READ,&current);
    if(result==ERROR_SUCCESS)RegCloseKey(current);
    else if(result==ERROR_FILE_NOT_FOUND){
        result=RegRenameKey(parent,L"Bridge",L"Android Bridge");
        if(result!=ERROR_SUCCESS&&result!=ERROR_FILE_NOT_FOUND){
            // Another Bridge process may have completed the rename first.
            result=RegOpenKeyExW(parent,L"Android Bridge",0,KEY_READ,&current);
            if(result==ERROR_SUCCESS)RegCloseKey(current);
        }else result=ERROR_SUCCESS;
    }
    RegCloseKey(parent);
    return result==ERROR_SUCCESS;
}
bool initialize(){
    static const bool ready=[](){
        if(!moveRoot(L"Software\\Hacksoft"))return false;
        migrate(store);return true;
    }();
    return ready;
}
wstring read(const wstring& legacy){
    auto e=find(legacy);wstring value;
    if(e&&query(path(store,*e),e->name,value)==ERROR_FILE_NOT_FOUND)
        query(source(store,*e),e->legacy,value);
    return value;
}
bool write(const wstring& legacy,const wstring& value){
    auto e=find(legacy);
    return e&&put(path(store,*e),e->name,value);
}
bool clearTools(){
    auto e=find(L"ToolsVersion");
    if(!e)return false;
    auto old=RegDeleteKeyValueW(HKEY_CURRENT_USER,store,e->legacy);
    if(old!=ERROR_SUCCESS&&old!=ERROR_FILE_NOT_FOUND)return false;
    auto result=RegDeleteKeyValueW(HKEY_CURRENT_USER,path(store,*e).c_str(),e->name);
    return result==ERROR_SUCCESS||result==ERROR_FILE_NOT_FOUND;
}
} // namespace preferences
