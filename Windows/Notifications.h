#pragma once
#include <map>

namespace notices {
// Keep connection identities in memory. Display labels only. A speed or title
// change is not a new connection. Coalesce events from a single reconnect.
using Links=std::map<wstring,wstring>;
enum Kind { Bluetooth, Hotspot, Adb, Mirror, Count };
struct Changes {
    array<Links,Count> current{},pending{};
    ULONGLONG due=0;
    void observe(Kind kind,const Links& links,ULONGLONG now){
        auto& queue=pending[kind];
        for(auto it=queue.begin();it!=queue.end();){
            if(!links.count(it->first))it=queue.erase(it);else ++it;
        }
        for(const auto& [id,name]:links){
            if(!current[kind].count(id)){
                queue[id]=name;
                if(!due)due=now+700;
            }
        }
        current[kind]=links;
    }
    wstring take(ULONGLONG now){
        if(!due||now<due)return {};
        due=0;
        const wchar_t* captions[]={L"Bluetooth connected",L"Hotspot connected",L"ADB connected",L"scrcpy started"};
        wstring body;
        for(int kind=0;kind<Count;kind++){
            auto& entries=pending[kind];
            if(entries.empty())continue;
            if(!body.empty())body+=L"\n";
            body+=captions[kind];
            auto value=entries.begin()->second;
            for(auto& ch:value)if(ch<32||ch==127||ch==0x2028||ch==0x2029)ch=L' ';
            if(value.size()>32){
                value.resize(31);
                if(IS_HIGH_SURROGATE(value.back()))value.pop_back();
                value+=L"…";
            }
            if(!value.empty())body+=L" · "+value;
            if(entries.size()>1)body+=L" +"+std::to_wstring(entries.size()-1);
            entries.clear();
        }
        return body;
    }
};
inline Changes changes;
void post(const wstring& message,bool warning=false){
    if(message.empty())return;
    NOTIFYICONDATAW note{};
    note.cbSize=sizeof note;note.hWnd=window;note.uID=tray.uID;note.uFlags=NIF_INFO;
    note.dwInfoFlags=(warning?NIIF_WARNING:NIIF_INFO)|NIIF_NOSOUND|NIIF_RESPECT_QUIET_TIME;
    wcscpy_s(note.szInfoTitle,L"Hacksoft Android Bridge");
    wcsncpy_s(note.szInfo,message.c_str(),_TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY,&note);
}
}
