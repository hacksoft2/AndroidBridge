#pragma once
#include <map>
#include <future>

namespace connectivity {
using namespace setup;
using mirror::Wifi;
using mirror::read;
using mirror::write;
using Names=std::map<wstring,wstring>; // exact SSID -> Windows profile, empty if new
constexpr UINT_PTR tickId=807;
inline bool standalone=false;
using startup::Restore;
inline startup::SignIn signIn;
inline recovery::Watch watch;
inline bool returning=false;
inline Restore requestMode=Restore::None;
void armSignIn(){
    if(startup::launchMode!=Restore::None)signIn={startup::launchMode,GetTickCount64()+120000};
}
inline constexpr bool joinOnResponse(bool direct,bool disabled,LPARAM status){return direct&&!disabled&&(status=='O'||status=='M');}
inline ULONGLONG confirmedUntil=0;
inline Names before;
inline wstring preferred(){return read(L"Hotspot choice");}
inline bool manualOnly(){return preferred()==L"off";}
inline wstring cachedName(){return read(L"Phone SSID");}
inline wstring explicitProfile(){
    auto choice=preferred();
    return choice.find(L"profile:")==0?choice.substr(8):L"";
}
bool validName(const wstring& name){
    if(name.empty()||name.size()>32||name==L"<unknown ssid>"||name==L"<redacted>")return false;
    for(auto c:name)if(c<32||c==127||c==0xfffd)return false;
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,name.c_str(),(int)name.size(),nullptr,0,nullptr,nullptr);
    return bytes>0&&bytes<=32;
}
wstring phoneName(const wstring& id,const std::atomic<bool>& cancel){
    require(!id.empty()&&id.find_first_not_of(L"0123456789")==wstring::npos,L"Choose an authorized phone.");
    // Extract only the configured tethering SSID on Android, never the Wi-Fi dump or passphrase.
    auto args=L"-t "+id+LR"( shell dumpsys wifi | sed -n 's/^[[:space:]]*WifiApConfigStore config: ssid = \"\([^\"]*\)\".*/\1/p')";
    auto value=wide(runAdb(adbPath(),args,cancel,8500));
    while(!value.empty()&&(value.back()==L'\n'||value.back()==L'\r'))value.pop_back();
    require(validName(value),L"This phone did not expose its hotspot name. Choose a saved Wi-Fi profile or use automatic discovery.");
    return value;
}
wstring singlePhoneName(const std::atomic<bool>& cancel){
    auto rows=mirror::phones(wide(runAdb(adbPath(),L"devices -l",cancel,5000)));
    require(rows.size()==1,L"Connect one authorized phone by USB or ADB, then select Read from phone.");
    return phoneName(rows.front().id,cancel);
}
Names nearby(Wifi& wifi){
    Names names;
    for(auto id:wifi.adapters){
        WLAN_AVAILABLE_NETWORK_LIST* list=nullptr;
        if(WlanGetAvailableNetworkList(wifi.client,&id,0,nullptr,&list))continue;
        for(DWORD i=0;i<list->dwNumberOfItems;++i){
            const auto& entry=list->Network[i];
            if(!entry.uNumberOfBssids||!entry.dot11Ssid.uSSIDLength||entry.dot11Ssid.uSSIDLength>32)continue;
            auto ssid=wide(string((const char*)entry.dot11Ssid.ucSSID,entry.dot11Ssid.uSSIDLength));
            if(!validName(ssid))continue;
            auto& profile=names[ssid];
            if(entry.strProfileName[0])profile=entry.strProfileName;
        }
        WlanFreeMemory(list);
    }
    return names;
}
wstring profileFor(const wstring& name,const Names& available,const Wifi& wifi){
    auto it=available.find(name);
    if(it!=available.end()&&!it->second.empty())return it->second;
    for(auto& item:wifi.profiles)if(item.second==name)return name;
    return {};
}
vector<wstring> candidates(const Names& previous,const Names& now){
    vector<wstring> names;
    for(auto& item:now)if(!previous.count(item.first))names.push_back(item.first);
    return names;
}
struct Choice {
    vector<wstring> names;
    bool known=false;
    int selected=-1;
    static INT_PTR CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l){
        auto c=(Choice*)GetWindowLongPtr(h,DWLP_USER);
        if(msg==WM_INITDIALOG){
            c=(Choice*)l;SetWindowLongPtr(h,DWLP_USER,l);
            BOOL on=dark;DwmSetWindowAttribute(h,20,&on,sizeof on);
            SetDlgItemTextW(h,NET_INFO,c->known?
                L"Your phone supplied this hotspot name. Windows needs a saved network before it can join automatically.":
                L"These Wi-Fi names appeared after the request. Select your phone’s hotspot. A new network alone does not establish its identity.");
            for(auto& name:c->names)SendDlgItemMessage(h,NET_CHOICE,CB_ADDSTRING,0,(LPARAM)name.c_str());
            if(c->names.size()==1)SendDlgItemMessage(h,NET_CHOICE,CB_SETCURSEL,0,0);
            EnableWindow(GetDlgItem(h,NET_OPEN),c->names.size()==1);
            desktop::attach(h);return TRUE;
        }
        if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
        if(msg==WM_CTLCOLORSTATIC){
            auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);SetTextColor(dc,dark?RGB(234,243,251):RGB(17,45,63));
            return (INT_PTR)background;
        }
        if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)){EndDialog(h,0);return TRUE;}
        if(msg==WM_COMMAND&&LOWORD(w)==NET_CHOICE&&HIWORD(w)==CBN_SELCHANGE)EnableWindow(GetDlgItem(h,NET_OPEN),TRUE);
        if(msg==WM_COMMAND&&LOWORD(w)==NET_OPEN){
            c->selected=(int)SendDlgItemMessage(h,NET_CHOICE,CB_GETCURSEL,0,0);
            if(c->selected>=0)EndDialog(h,1);
            return TRUE;
        }
        return FALSE;
    }
};
struct Outcome {
    wstring message;
    vector<wstring> choices;
    bool known=false;
    bool connected=false;
};
void rememberJoined(const wstring& profile){
    if(!profile.empty()&&read(L"WiFi").empty()&&read(L"Profile selected")!=L"none")write(L"WiFi",profile);
}
inline std::future<Outcome> joinJob;
inline UINT joinGeneration=0;
// Reuse only a transport on the confirmed phone gateway. Never select another USB or LAN phone.
wstring gatewayEndpoint(const wstring& gateway,const vector<wstring>& addresses){
    auto prefix=gateway+L":";
    for(const auto& addr:addresses)if(addr.find(prefix)==0&&mirror::validAddress(addr))return addr;
    return prefix+L"5555";
}
Outcome restoreAdb(Wifi& wifi,const wstring& profile,const wstring& gateway){
    try{
        mirror::Operation op{{},cancelJoin,adbPath(),{}};
        op.scan();
        auto target=gatewayEndpoint(gateway,op.out.addresses);
        auto stillJoined=[&]{
            for(auto id:wifi.adapters)if(!cancelJoin&&wifi.gateway(id,profile)==gateway)return true;
            return false;
        };
        require(stillJoined(),L"The Wi-Fi connection changed.");
        for(auto& row:op.out.rows)if(row.serial==target){
            op.verified(row);
            return {L"Hotspot Wi-Fi connected. ADB is already connected to the phone."};
        }
        if(recovery::paused())return {L"ADB recovery paused. Use Connect ADB to resume."};
        op.connect(target);
        return {L"Hotspot Wi-Fi and ADB connected."};
    }catch(const Stop& e){return {L"Wi-Fi joined. ADB could not reconnect. "+e.why};}
    catch(...){return {L"Wi-Fi joined. Check ADB setup and phone authorization."};}
}
Outcome connectPC(bool confirmed,const Names& previous,const wstring& chosen={},bool windowsPrompt=false,Restore mode=Restore::None){
    try{
        auto network=chosen;
        auto profile=explicitProfile();
        if(network.empty()&&profile.empty()){
            network=cachedName();
            // An authorized, single phone can supply the current SSID even after a rename.
            if(mode==Restore::None&&adbActive&&network.empty()&&read(L"WiFi").empty()){
                try{
                    auto detected=singlePhoneName(cancelJoin);
                    if(!cancelJoin){network=detected;write(L"Phone SSID",network);}
                }catch(const Stop&){}
            }
            if(network.empty())profile=read(L"WiFi");
        }
        Wifi wifi;
        require(!wifi.adapters.empty(),L"No Windows Wi-Fi adapter is available. Turn on the PC’s Wi-Fi and retry.");
        auto visible=nearby(wifi);
        if(!network.empty())profile=profileFor(network,visible,wifi);
        if(mode!=Restore::None&&profile.empty())
            return {L"To reconnect at sign-in, join the phone hotspot once and select its saved Wi-Fi profile in Settings."};
        if(profile.empty()&&network.empty()){
            for(auto id:wifi.adapters)WlanScan(wifi.client,&id,nullptr,nullptr,nullptr);
            for(int tries=0;tries<16&&!cancelJoin;++tries){
                Sleep(450);
                visible=nearby(wifi);
                if(tries>=5&&!candidates(previous,visible).empty())break;
            }
            auto found=candidates(previous,visible);
            if(!found.empty())return {L"Confirm your phone’s Wi-Fi name.",found,false};
            return {L"No new Wi-Fi network detected. Open Settings to read the name over USB or choose your saved hotspot profile."};
        }
        if(profile.empty()&&!windowsPrompt){
            if(!chosen.empty()){
                if((INT_PTR)ShellExecuteW(window,L"open",L"ms-availablenetworks:",nullptr,nullptr,SW_SHOWNORMAL)<=32)
                    ShellExecuteW(window,L"open",L"ms-settings:network-wifi",nullptr,nullptr,SW_SHOWNORMAL);
                windowsPrompt=true;
            }else return {L"Windows needs the hotspot password once.",{network},true};
        }
        if(windowsPrompt){
            for(int i=0;i<150&&!cancelJoin;++i){
                Wifi updated;
                auto actual=profileFor(network,nearby(updated),updated);
                for(auto id:updated.adapters)if(!actual.empty()&&!updated.gateway(id,actual).empty()){
                    rememberJoined(actual);
                    return {L"Wi-Fi connected to "+actual+L". Windows has the saved profile."};
                }
                Sleep(600);
            }
            return {L"Could not confirm the first connection. Join the phone’s network in Windows Wi-Fi, then retry."};
        }
        if(!confirmed){
            bool seen=false;
            for(auto& item:visible)if(item.second==profile||item.first==profile)seen=true;
            for(auto id:wifi.adapters)if(wifi.connected(id)==profile)seen=true;
            if(!seen)return {L"Phone did not confirm sharing. Check the hotspot or the Samsung routine."};
        }
        if(cancelJoin)return {};
        auto gateway=wifi.join(profile,false,cancelJoin);
        if(cancelJoin||gateway.empty())return {};
        rememberJoined(profile);
        if(mode==Restore::Adb&&!recovery::paused())return restoreAdb(wifi,profile,gateway);
        return {L"Wi-Fi connected to "+profile+L". The hotspot gateway is ready.",{},false,true};
    }catch(const Stop& e){return {e.why};}
    catch(...){return {L"Windows could not connect to the hotspot. Check Settings and Wi-Fi access."};}
}

// Ask the already-running local SDK server for its transport list. A status
// refresh must not start a server, launch an ADB console, or attach a phone.
wstring adbModels(const string& reply,notices::Links* activeLinks=nullptr){
    std::istringstream lines(reply);string line;
    wstring labels;
    while(std::getline(lines,line)){
        std::istringstream item(line);string serial,status,field,model;
        if(!(item>>serial>>status)||status!="device"||serial.find("emulator-")==0)continue;
        while(item>>field)if(field.find("model:")==0){model=field.substr(6);break;}
        std::replace(model.begin(),model.end(),'_',' ');
        if(!labels.empty())labels+=L", ";
        wstring label=model.empty()?L"Android":wide(model);
        labels+=label;
        if(activeLinks)activeLinks->emplace(wide(serial),label);
    }
    return labels;
}
string adbQuery(const string& transport={}){
    struct Socket {SOCKET s;~Socket(){if(s!=INVALID_SOCKET)closesocket(s);}} local{socket(AF_INET,SOCK_STREAM,IPPROTO_TCP)};
    SOCKET s=local.s;if(s==INVALID_SOCKET)return {};
    sockaddr_in dest{};dest.sin_family=AF_INET;dest.sin_port=htons(5037);dest.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    u_long async=1;if(ioctlsocket(s,FIONBIO,&async))return {};
    if(connect(s,(sockaddr*)&dest,sizeof dest)!=0){
        if(WSAGetLastError()!=WSAEWOULDBLOCK)return {};
        fd_set ready,err;FD_ZERO(&ready);FD_ZERO(&err);FD_SET(s,&ready);FD_SET(s,&err);
        timeval wait{0,350000};
        if(select(0,nullptr,&ready,&err,&wait)<=0||FD_ISSET(s,&err))return {};
    }
    async=0;if(ioctlsocket(s,FIONBIO,&async))return {};
    DWORD timeout=500;
    if(setsockopt(s,SOL_SOCKET,SO_RCVTIMEO,(char*)&timeout,sizeof timeout))return {};
    auto request=[&](const string& query){
        char header[5]{};
        sprintf_s(header,"%04x",(unsigned)query.size());
        auto message=string(header)+query;
        return send(s,message.data(),(int)message.size(),0)==(int)message.size();
    };
    auto receive=[&](char* buffer,int count){
        auto until=GetTickCount64()+950;
        while(count>0&&GetTickCount64()<until){
            int n=recv(s,buffer,count,0);if(n<=0)return false;
            count-=n;buffer+=n;
        }
        return count==0;
    };
    if(!transport.empty()){
        if(transport.size()>15||transport.find_first_not_of("0123456789")!=string::npos)return {};
        auto selectService=[&](const string& query){
            char ack[4];
            return request(query)&&receive(ack,4)&&!memcmp(ack,"OKAY",4);
        };
        if(!selectService("host:transport-id:"+transport)||
           !selectService("localabstract:ca.hacksoft.bridge.status.v1"))return {};
        string tag(12,0);
        return receive(tag.data(),12)?tag:string{};
    }
    if(!request("host:devices-l"))return {};
    char header[9]{};
    if(!receive(header,8)||memcmp(header,"OKAY",4)||strspn(header+4,"0123456789abcdefABCDEF")!=4)return {};
    int length=(int)strtoul(header+4,nullptr,16);
    string response(length,0);
    return (!length||receive(response.data(),length))?response:string{};
}
// Only report the transports that reach this Bluetooth session. A different
// phone, an offline entry or a model-name match alone is not sufficient.
template<class Match>
BYTE transportFlags(const vector<mirror::Phone>& rows,const wstring& gateway,Match match){
    BYTE flags=0;
    for(const auto& row:rows){
        if(!match(row))continue;
        if(!row.wireless)flags|=1;
        else if(!gateway.empty()&&row.serial.find(gateway+L":")==0)flags|=4;
        else flags|=2;
    }
    return !flags&&!rows.empty()?0x10:flags;
}
struct RouteCache {
    string session;
    std::map<wstring,bool> matches;
    ULONGLONG expires=0;
    BYTE checkRoutes(const string& tag,const string& listing,const wstring& gateway){
        auto now=GetTickCount64();
        if(tag!=session||now>=expires){
            session=tag;matches.clear();expires=now+30000;
        }
        if(tag.empty())return 0;
        auto rows=mirror::phones(wide(listing));
        std::map<wstring,bool> live;
        BYTE flags=transportFlags(rows,gateway,[&](const mirror::Phone& row){
            auto key=row.id+L" "+row.serial;
            auto cached=matches.find(key);
            bool found=cached!=matches.end()?cached->second:
                adbQuery(std::to_string(_wcstoui64(row.id.c_str(),nullptr,10)))==tag;
            if(found)live[key]=true;
            return found;
        });
        matches.swap(live);
        return flags;
    }
};
// Include visible mirrors started outside this process, including PowerShell.
// Ignore consoles, launchers and background scrcpy processes without a video window.
BOOL CALLBACK mirrorWindow(HWND h,LPARAM result){
    if(!IsWindowVisible(h)||GetWindow(h,GW_OWNER))return TRUE;
    wchar_t type[128]{};
    if(!GetClassNameW(h,type,_countof(type))||_wcsnicmp(type,L"SDL",3))return TRUE;
    DWORD pid=0;GetWindowThreadProcessId(h,&pid);
    Handle process;
    process.h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    wchar_t path[2048]{};DWORD length=_countof(path);
    if(!process.h||!QueryFullProcessImageNameW(process.h,0,path,&length)||
       _wcsicmp(PathFindFileNameW(path),L"scrcpy.exe"))return TRUE;
    wchar_t title[150]{};
    GetWindowTextW(h,title,_countof(title));
    auto& mirrors=*reinterpret_cast<notices::Links*>(result);
    mirrors.emplace(std::to_wstring(pid),title[0]?title:L"Android");
    return TRUE;
}
struct Snapshot {
    wstring models,network,mirrors;
    notices::Links adbLinks,mirrorLinks;
    vector<UsbTarget> usb;
    StatusFrame rates;
    bool joined=false,visible=false,gatewayAdb=false;
    wstring profile,gateway;
    string session;
};
Snapshot inspect(){
    Snapshot snapshot;
    // tick starts only one probe at a time. Keep the last positive match
    // briefly to avoid waking the phone on every tray refresh.
    static RouteCache cache;
    auto session=statusChannel.current();snapshot.session=session;
    try{
        EnumWindows(mirrorWindow,(LPARAM)&snapshot.mirrorLinks);
        for(auto& link:snapshot.mirrorLinks){
            if(!snapshot.mirrors.empty())snapshot.mirrors+=L", ";
            snapshot.mirrors+=link.second;
        }
        auto listing=adbQuery();
        snapshot.models=adbModels(listing,&snapshot.adbLinks);
        snapshot.usb=usbTether::candidates(wide(listing));
        wstring gateway;
        auto name=cachedName(),profile=explicitProfile();
        const bool automatic=profile.empty();
        Wifi wifi;auto list=nearby(wifi);
        if(profile.empty())profile=name.empty()?read(L"WiFi"):profileFor(name,list,wifi);
        for(auto& pair:list)if((!profile.empty()&&pair.second==profile)||
            (automatic&&!name.empty()&&name==pair.first)){
            snapshot.visible=true;snapshot.network=pair.first;break;
        }
        StatusFrame rates;
        for(auto id:wifi.adapters){
            if(profile.empty()&&name.empty())break;
            wstring ssid;
            auto current=wifi.connected(id,&ssid,&rates);
            if((!profile.empty()&&current==profile)||(automatic&&!name.empty()&&ssid==name)){
                snapshot.joined=true;snapshot.rates=rates;
                snapshot.network=validName(ssid)?ssid:current;
                if(!session.empty()){
                    gateway=wifi.gateway(id,current);
                    snapshot.profile=current;snapshot.gateway=gateway;
                    if(!gateway.empty())for(auto& item:snapshot.adbLinks)
                        if(item.first.find(gateway+L":")==0)snapshot.gatewayAdb=true;
                }
                break;
            }
        }
        auto routes=cache.checkRoutes(session,listing,gateway);
        statusChannel.publish(session,(BYTE)(0x80|(snapshot.joined?8:0)|routes),snapshot.joined?rates.rx:0,snapshot.joined?rates.tx:0);
    }catch(...){statusChannel.publish(session,0x90);}
    return snapshot;
}
inline std::future<Snapshot> probe;
inline ULONGLONG nextProbe=0;
inline bool trayRequest=false,stopping=false;
void stopSharing(){
    standalone=trayRequest=stopping=true;
    button(HOTSPOT,false);
    detail(L"Waiting for the phone to turn off the hotspot…");
    sendHotspot='X';
}
void begin(Restore mode=Restore::None,bool fromTray=false){
    trayRequest=fromTray;
    requestMode=mode;
    standalone=true;
    before.clear();
    if(mode==Restore::None&&!manualOnly()&&explicitProfile().empty()&&read(L"WiFi").empty()&&cachedName().empty()){
        Wifi wifi;before=nearby(wifi);
    }
    sendHotspot=mode==Restore::None?'H':recovery::Options::load().request();
    button(HOTSPOT,false);
    detail(L"Waiting for your phone to turn on the hotspot…");
}
void onLostConnection(){
    if(trayRequest)notices::post(L"Bluetooth disconnected. Check the phone’s hotspot status.",true);
    trayRequest=stopping=false;
    watch.lost();returning=false;
    if(joiningHotspot)cancelJoin=true;
}
void onTrustedConnection(){
    auto back=watch.trusted();
    nextProbe=0;
    auto mode=signIn.take(GetTickCount64(),!manualOnly()&&!joiningHotspot);
    try{
        auto opts=recovery::Options::load();
        if(back&&opts.wifi&&!manualOnly()&&!joiningHotspot&&!adbBusy()){
            returning=true;
            mode=opts.adb?Restore::Adb:Restore::Wifi;
        }else{
            if(mode==Restore::None||startup::registered()!=startup::command(startup::executable(),mode))return;
        }
        if(explicitProfile().empty()&&cachedName().empty()&&read(L"WiFi").empty()){
            returning=false;detail(L"To reconnect automatically, select a saved phone hotspot in Settings.");return;
        }
        if(mode==Restore::Adb&&recovery::paused())mode=Restore::Wifi;
        begin(mode);
    }catch(...){returning=false;detail(L"Check the reconnect settings and Windows Wi-Fi access.");}
}
void launch(bool confirmed,const wstring& chosen={},bool windowsPrompt=false,Restore mode=Restore::None){
    joiningHotspot=true;cancelJoin=false;joinGeneration=generation;
    button(HOTSPOT,false);
    detail(windowsPrompt?L"Choose the phone’s network in Windows Wi-Fi. Waiting for the connection…":
        L"Checking the phone’s hotspot and connecting Windows Wi-Fi…");
    try{
        joinJob=std::async(std::launch::async,[confirmed,names=before,chosen,windowsPrompt,mode]{
            return connectPC(confirmed,names,chosen,windowsPrompt,mode);
        });
    }catch(...){joiningHotspot=false;button(HOTSPOT,state==Online);detail(L"Unable to start Wi-Fi connection.");}
}
void reply(LPARAM response){
    bool mainRequest=standalone;standalone=false;
    auto mode=requestMode;requestMode=Restore::None;
    bool back=returning;returning=false;
    if(stopping){
        stopping=trayRequest=false;
        button(HOTSPOT,state==Online&&!joiningHotspot);
        if(response=='X'){
            phoneSharing=Sharing::Disabled;
            confirmedUntil=0;nextProbe=0;
        }
        auto message=response=='X'?L"Mobile hotspot turned off.":
            response=='R'?L"The phone is busy. Try again in a few seconds.":
            L"Could not confirm that the hotspot turned off. Check the Off routine in Set up automatic hotspot.";
        detail(message);notices::post(message,response!='X');
        return;
    }
    if(response=='S'||response=='U'){
        trayRequest=false;
        button(HOTSPOT,state==Online&&!joiningHotspot);
        detail(response=='S'?L"Hotspot recovery paused. Turn on the hotspot manually to resume.":
            L"Update the Android companion for automatic reconnection.");
        return;
    }
    if(back){
        auto opts=recovery::Options::load();
        mainRequest=mainRequest&&opts.wifi;
        if(!opts.adb)mode=Restore::Wifi;
    }
    if(response=='O')confirmedUntil=GetTickCount64()+14000;
    nextProbe=0;
    if(joinOnResponse(mainRequest,manualOnly(),response)){
        launch(response=='O',{},false,mode);
    }else{
        button(HOTSPOT,state==Online&&!joiningHotspot);
        detail(response=='R'?L"Please wait 10 seconds before requesting the hotspot again.":
               response=='M'?L"Hotspot unconfirmed. Check the phone or the Samsung routine.":
               mainRequest?L"Phone hotspot on. Automatic Wi-Fi joining is off in Settings.":
                           L"Phone hotspot on. Connecting to Wi-Fi for ADB.");
    }
    if(trayRequest&&!joiningHotspot){
        trayRequest=false;
        notices::post(response=='O'?L"Mobile hotspot turned on.":
            response=='R'?L"Wait 10 seconds before requesting the hotspot again.":
            L"Hotspot not confirmed. Check the phone and the Samsung routine.",response!='O');
    }
}
// The tray shortcut uses the same Auto operation as the ADB window. Do not
// inherit a manual endpoint, start scrcpy, or overwrite the user's mode.
inline std::future<mirror::Reply> quickJob;
inline std::atomic<bool> cancelQuick{false};
inline std::future<usbTether::Result> usbJob;
bool adbBusy(){return quickJob.valid()||usbJob.valid();}
void tether(UsbTarget selected,bool enable){
    try{
        usbJob=std::async(std::launch::async,[selected,enable]{
            std::atomic<bool> cancel{false};
            return usbTether::run(selected,enable,cancel);
        });
        detail(enable?L"Starting USB tethering…":L"Stopping USB tethering…");
    }catch(...){notices::post(L"Could not start the USB request.",true);}
}
bool canConnectAdb(){
    return !adbBusy()&&!joiningHotspot&&!standalone&&!sendHotspot&&state!=Pairing;
}
mirror::Settings quickSettings(bool online,bool joined){
    mirror::Settings settings;
    if(manualOnly()&&!joined)return settings;
    settings.profile=explicitProfile();
    if(settings.profile.empty()&&read(L"Profile selected")!=L"none"){
        auto ssid=cachedName();
        if(ssid.empty())settings.profile=read(L"WiFi");
        else{
            Wifi wifi;
            settings.profile=profileFor(ssid,nearby(wifi),wifi);
        }
    }
    settings.request=online&&!joined&&read(std::to_wstring(M_BRIDGE))==L"1";
    return settings;
}
void adbResult(bool success,const wstring& status){
    detail(status.c_str());
    if(!success)notices::post(L"Could not connect ADB. Open Hacksoft Android Bridge for details.",true);
    else if(adbActive&&notices::changes.pending[notices::Adb].empty())
        notices::post(L"ADB connected."); // New connections also have a device-specific notification.
}
void connectAdb(){
    if(!canConnectAdb())return;
    cancelQuick=false;
    try{
        quickJob=std::async(std::launch::async,[online=state==Online,joined=joinedWifi]{
            auto settings=quickSettings(online,joined);
            return mirror::Operation{settings,cancelQuick,{},{}}.run(M_GO);
        });
        detail(L"Connecting ADB in Auto mode…");
    }catch(...){adbResult(false,L"Could not start the ADB connection. Try again.");}
}
void checkRecovery(const Snapshot& snap,ULONGLONG now){
    if(state!=Online||snap.session.empty()||snap.session!=statusChannel.current())return;
    auto events=watch.observe(!snap.gateway.empty(),snap.gatewayAdb,now);
    if(events.pause&&!recovery::paused()){
        recovery::pause(true);
        detail(L"ADB disconnected while Wi-Fi stayed on. Use Connect ADB to resume automatic recovery.");
    }
    if(!events.join||snap.gatewayAdb||manualOnly()||recovery::paused()||
       !recovery::Options::load().adb||!canConnectAdb()||joinJob.valid())return;
    joiningHotspot=true;cancelJoin=false;joinGeneration=generation;
    button(HOTSPOT,false);
    try{
        joinJob=std::async(std::launch::async,[profile=snap.profile,gateway=snap.gateway]{
            Wifi wifi;return restoreAdb(wifi,profile,gateway);
        });
        detail(L"Hotspot Wi-Fi is back. Reconnecting ADB…");
    }catch(...){joiningHotspot=false;button(HOTSPOT,state==Online);detail(L"Could not start ADB recovery.");}
}
void tick(){
    using namespace std::chrono;
    if(usbJob.valid()&&usbJob.wait_for(milliseconds(0))==std::future_status::ready){
        bool failed=false;
        wstring message;
        try{message=usbJob.get().message;}
        catch(const Stop& error){message=error.why;failed=true;}
        catch(...){message=L"USB tethering failed. Check the phone.";failed=true;}
        detail(message.c_str());notices::post(message,failed);nextProbe=0;
    }
    if(quickJob.valid()&&quickJob.wait_for(milliseconds(0))==std::future_status::ready){
        try{
            auto result=quickJob.get();
            if(!cancelQuick)adbResult(result.success,result.status);
        }catch(...){if(!cancelQuick)adbResult(false,L"Could not check ADB. Open ADB setup and check Platform-Tools.");}
        nextProbe=0;
    }
    if(joinJob.valid()&&joinJob.wait_for(milliseconds(0))==std::future_status::ready){
        auto result=joinJob.get();joiningHotspot=false;
        button(HOTSPOT,state==Online);
        if(generation==joinGeneration&&!cancelJoin){
            detail(result.message.c_str());
            if(trayRequest){
                trayRequest=false;
                if(!result.choices.empty())
                    notices::post(L"Open Bridge and select Turn on mobile hotspot to finish Wi-Fi setup.",true);
                else if(!result.connected)notices::post(result.message.empty()?L"Wi-Fi connection not confirmed.":result.message,true);
                else if(joinedWifi&&notices::changes.pending[notices::Hotspot].empty())
                    notices::post(L"Mobile hotspot connected.");
            }else if(!result.choices.empty()){
                Choice choice{std::move(result.choices),result.known};
                if(DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_NETWORK),window,Choice::proc,(LPARAM)&choice)==1){
                    auto name=choice.names.at(choice.selected);
                    write(L"Phone SSID",name);
                    if(choice.known){
                        if((INT_PTR)ShellExecuteW(window,L"open",L"ms-availablenetworks:",nullptr,nullptr,SW_SHOWNORMAL)<=32)
                            ShellExecuteW(window,L"open",L"ms-settings:network-wifi",nullptr,nullptr,SW_SHOWNORMAL);
                    }
                    launch(true,name,choice.known);
                }else detail(L"Wi-Fi connection canceled. The phone hotspot may still be on.");
            }
            nextProbe=0;
        }
    }
    if(probe.valid()&&probe.wait_for(milliseconds(0))==std::future_status::ready){
        auto observation=probe.get();
        trayUsb=std::move(observation.usb);
        notices::Links joined;
        if(observation.joined)joined.emplace(observation.network,observation.network);
        auto now=GetTickCount64();
        try{checkRecovery(observation,now);}catch(...){detail(L"Check the automatic recovery settings.");}
        notices::changes.observe(notices::Hotspot,joined,now);
        notices::changes.observe(notices::Adb,observation.adbLinks,now);
        notices::changes.observe(notices::Mirror,observation.mirrorLinks,now);
        bool detected=observation.joined||observation.visible||GetTickCount64()<confirmedUntil;
        if(wifiRates!=observation.rates||mirrorLabel!=observation.mirrors||
           adbLabel!=observation.models||hotspotLabel!=observation.network||
           hotspotActive!=detected||joinedWifi!=observation.joined){
            mirrorLabel=observation.mirrors;wifiRates=observation.rates;
            adbLabel=observation.models;hotspotLabel=observation.network;
            adbActive=!adbLabel.empty();hotspotActive=detected;joinedWifi=observation.joined;
            iconUpdate();
        }
    }
    if(!probe.valid()&&GetTickCount64()>=nextProbe){
        nextProbe=GetTickCount64()+3500;
        try{probe=std::async(std::launch::async,inspect);}catch(...){}
    }
}
void cancel(){
    cancelQuick=true;
    watch={};returning=false;
    signIn={};requestMode=Restore::None;
    trayRequest=stopping=false;
    cancelJoin=true;standalone=false;confirmedUntil=0;nextProbe=0;
}
} // namespace connectivity
