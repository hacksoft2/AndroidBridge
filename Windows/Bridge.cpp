#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <ws2bth.h>
#include <bluetoothapis.h>
#include <shellapi.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <bcrypt.h>
#include <ncrypt.h>
#include <atomic>
#include <thread>
#include <vector>
#include <array>
#include <string>
#include <mutex>
#include <stdexcept>
#include <algorithm>
#include "resource.h"
#pragma comment(lib,"user32")
#pragma comment(lib,"gdi32")
#pragma comment(lib,"shell32")
#pragma comment(lib,"advapi32")
#pragma comment(lib,"ws2_32")
#pragma comment(lib,"Bthprops")
#pragma comment(lib,"bcrypt")
#pragma comment(lib,"ncrypt")
#pragma comment(lib,"Dwmapi")
#pragma comment(lib,"Comctl32")
#pragma comment(linker,"/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

using std::wstring;
using std::array;
using std::vector;
constexpr GUID service={0xf04c84b3,0xeaa3,0x4037,{0x98,0xd6,0x7b,0x9c,0x24,0x70,0xee,0x62}};
constexpr wchar_t store[]=L"Software\\Hacksoft\\Android Bridge";
constexpr wchar_t keyName[]=L"Hacksoft.Bridge.Signing.1";
constexpr UINT Tray=WM_APP+1, Changed=WM_APP+2, KeyReady=WM_APP+3, Result=WM_APP+4;
enum State{Off, Waiting, Pairing, Online};
constexpr const wchar_t* bridgeStateLabels[]={L"Off",L"Waiting for phone",L"Verify pairing",L"Connected"};
constexpr COLORREF colors[]={RGB(107,124,137), RGB(211,122,10), RGB(49,112,199), RGB(0,144,105)};
static HWND window;
static NOTIFYICONDATAW tray{};
static UINT restartMessage;
static HICON icons[4],networkIcons[4];
static bool hotspotActive=false,joinedWifi=false,joiningHotspot=false;
static std::atomic<bool> adbActive{false},cancelJoin{false};
constexpr int connectivityIndex(bool hotspot,bool adb){return (hotspot?1:0)|(adb?2:0);}
constexpr COLORREF networkColors[]={RGB(106,119,135),RGB(24,131,236),RGB(163,92,238),RGB(0,172,104)};
struct UsbTarget {wstring id,serial,model;};
static vector<UsbTarget> trayUsb;
namespace connectivity { void cancel(); bool canConnectAdb(); bool adbBusy(); void tether(UsbTarget,bool); }
static HFONT heading,fontCode;
static HBRUSH background;
static bool dark, trayLaunch=false, runSetup=false;
static State state=Off;
static UINT generation=0;
static std::atomic<UINT> revision{0};
static std::atomic<bool> running{true};
// Use the trusted phone's report. A nearby network with the same name is not proof.
constexpr UINT SharingReport=WM_APP+82;
enum class Sharing:LPARAM {Unknown,Disabled,Enabled};
static Sharing phoneSharing=Sharing::Unknown;
Sharing reportedSharing(const array<BYTE,34>& hello){
    if(memcmp(hello.data()+1,"HBS2RATEAUTOOFF",15))return Sharing::Unknown;
    return hello[16]=='1'?Sharing::Enabled:hello[16]=='0'?Sharing::Disabled:Sharing::Unknown;
}
// H starts sharing, X stops it, R respects shutdown, T permits an out-of-range timeout.
static std::atomic<BYTE> sendHotspot{0};
static ULONGLONG phone=0;
static wstring computerCode;
static std::mutex codeLock;
static wstring pendingCode;
static bool active=false;
static vector<BLUETOOTH_DEVICE_INFO> devices;

void check(bool ok){ if(!ok)throw std::runtime_error("Failed"); }
array<BYTE,32> sha(BYTE* data,ULONG size){
    array<BYTE,32> out{};
    check(BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,data,size,out.data(),32)==0);
    return out;
}
struct Key{
    NCRYPT_PROV_HANDLE provider{};
    NCRYPT_KEY_HANDLE handle{};
    Key()=default;
    Key(const Key&)=delete;
    void Open(bool create,bool test=false){
        check(NCryptOpenStorageProvider(&provider,MS_KEY_STORAGE_PROVIDER,0)==0);
        auto err=test?NTE_BAD_KEYSET:NCryptOpenKey(provider,&handle,keyName,0,0);
        if(err==NTE_BAD_KEYSET && create){
            check(NCryptCreatePersistedKey(provider,&handle,NCRYPT_ECDSA_P256_ALGORITHM,test?nullptr:keyName,0,0)==0);
            DWORD policy=0;
            check(NCryptSetProperty(handle,NCRYPT_EXPORT_POLICY_PROPERTY,(PBYTE)&policy,sizeof policy,0)==0);
            check(NCryptFinalizeKey(handle,0)==0);
        }else check(err==0);
    }
    array<BYTE,64> Pub(){
        array<BYTE,72> blob{}; DWORD n{};
        check(NCryptExportKey(handle,0,BCRYPT_ECCPUBLIC_BLOB,nullptr,blob.data(),72,&n,0)==0 && n==72);
        array<BYTE,64> result{};
        memcpy(result.data(),blob.data()+sizeof(BCRYPT_ECCKEY_BLOB),64);return result;
    }
    wstring Code(){
        auto pub=Pub(); auto digest=sha(pub.data(),64);
        wchar_t buf[32]{};
        swprintf_s(buf,L"%02X%02X  %02X%02X  %02X%02X",digest[0],digest[1],digest[2],digest[3],digest[4],digest[5]);
        return buf;
    }
    template<size_t N> array<BYTE,64> Sign(array<BYTE,N>& challenge){
        auto digest=sha(challenge.data(),(ULONG)N);
        array<BYTE,64> result{};DWORD n{};
        check(NCryptSignHash(handle,nullptr,digest.data(),32,result.data(),64,&n,0)==0 && n==64);
        return result;
    }
    ~Key(){if(handle) NCryptFreeObject(handle);if(provider) NCryptFreeObject(provider);}
};
vector<BLUETOOTH_DEVICE_INFO> paired(){
    BLUETOOTH_DEVICE_SEARCH_PARAMS p{};p.dwSize=sizeof p;p.fReturnAuthenticated=TRUE;
    BLUETOOTH_DEVICE_INFO info{};info.dwSize=sizeof info;
    vector<BLUETOOTH_DEVICE_INFO> list;
    auto h=BluetoothFindFirstDevice(&p,&info);
    if(h){do{ if(info.fAuthenticated)list.push_back(info); }
        while(BluetoothFindNextDevice(h,&info));BluetoothFindDeviceClose(h);}
    return list;
}
template<typename T> T get(const wchar_t* name,DWORD kind,T fallback){
    DWORD n=sizeof(T); T v{};
    return RegGetValueW(HKEY_CURRENT_USER,store,name,kind,nullptr,&v,&n)==ERROR_SUCCESS?v:fallback;
}
template<typename T> void save(const wchar_t* name,T value){
    RegSetKeyValueW(HKEY_CURRENT_USER,store,name,sizeof(T)==8?REG_QWORD:REG_DWORD,&value,sizeof(T));
}
struct Link {
    SOCKET s=INVALID_SOCKET;
    UINT rev;
    explicit Link(UINT r):rev(r){}
    ~Link(){if(s!=INVALID_SOCKET)closesocket(s);}
    bool current() const {return running && revision==rev;}
    bool ready(bool write,unsigned ms){
        auto until=GetTickCount64()+ms;
        do{
            check(current());
            fd_set f,err;FD_ZERO(&f);FD_SET(s,&f);err=f;
            timeval tv{0,100000};
            int n=select(0,write?nullptr:&f,write?&f:nullptr,&err,&tv);
            check(n>=0&&!FD_ISSET(s,&err));
            if(n) return true;
        }while(GetTickCount64()<until);
        return false;
    }
    void Open(ULONGLONG address){
        BLUETOOTH_DEVICE_INFO peer{};peer.dwSize=sizeof peer;peer.Address.ullLong=address;
        check(BluetoothGetDeviceInfo(nullptr,&peer)==ERROR_SUCCESS && peer.fAuthenticated);
        s=socket(AF_BTH,SOCK_STREAM,BTHPROTO_RFCOMM);check(s!=INVALID_SOCKET);
        ULONG yes=TRUE;
        for (auto opt:{(int)SO_BTH_AUTHENTICATE,(int)SO_BTH_ENCRYPT})
            check(setsockopt(s,SOL_RFCOMM,opt,(char*)&yes,sizeof yes)==0);
        u_long nonblock=1;check(ioctlsocket(s,FIONBIO,&nonblock)==0);
        SOCKADDR_BTH a{};a.addressFamily=AF_BTH;a.btAddr=address;a.serviceClassId=service;a.port=0;
        if(connect(s,(sockaddr*)&a,sizeof a)!=0){
            check(WSAGetLastError()==WSAEWOULDBLOCK && ready(true,10000));
            int code=0,n=sizeof code;
            check(getsockopt(s,SOL_SOCKET,SO_ERROR,(char*)&code,&n)==0 && code==0);
        }
    }
    void read(BYTE* p,int len,unsigned ms=12000){
        auto until=GetTickCount64()+ms;
        while(len>0){
            auto now=GetTickCount64();check(now<until && ready(false,(unsigned)(until-now)));
            int n=recv(s,(char*)p,len,0);check(n>0);p+=n;len-=n;
        }
    }
    void write(BYTE* p,int len){
        while(len>0){check(ready(true,3000));int n=send(s,(char*)p,len,0);check(n>0);p+=n;len-=n;}
    }
};
// Sharing a status snapshot never delays a signed hotspot request.
struct StatusFrame {
    BYTE flags='C';
    DWORD rx=0,tx=0;
    bool operator!=(const StatusFrame& other)const{return flags!=other.flags||rx!=other.rx||tx!=other.tx;}
    bool operator==(BYTE other)const{return flags==other;}
};
// RATE is advertised by the phone. Legacy peers still exchange the original 34-byte message.
array<BYTE,42> withRates(const array<BYTE,34>& hello,StatusFrame frame){
    array<BYTE,42> packet{};
    std::copy(hello.begin(),hello.end(),packet.begin());
    packet[33]|=0x20;
    memcpy(packet.data()+34,&frame.rx,4);memcpy(packet.data()+38,&frame.tx,4);
    return packet;
}
struct StatusChannel {
    std::mutex lock;
    std::string session;
    StatusFrame frame{}; // Keep the normal heartbeat until the first full observation.
    StatusFrame read(const std::string& tag){
        std::lock_guard<std::mutex> guard(lock);
        if(session!=tag){session=tag;frame={};}
        return frame;
    }
    std::string current(){
        std::lock_guard<std::mutex> guard(lock);
        return session;
    }
    void publish(const std::string& tag,BYTE next,DWORD rx=0,DWORD tx=0){
        std::lock_guard<std::mutex> guard(lock);
        if(tag==session)frame={next,rx,tx};
    }
};
static StatusChannel statusChannel;
namespace incoming {
    constexpr UINT Offer=WM_APP+71,Done=WM_APP+72;
    bool available();
    void receive(Link& link);
}
void worker(UINT rev,ULONGLONG address,bool pairing){
    try{
        Key key;key.Open(pairing);
        {
            auto code=key.Code();
            std::lock_guard<std::mutex> lock(codeLock);
            if(revision!=rev || !running)return;
            pendingCode=code;
            PostMessage(window,KeyReady,rev,0);
        }
        while(running && revision==rev){
            bool trusted=false;
            try{
                Link link(rev);
                link.Open(address);
                std::string marker;
                StatusFrame lastStatus{};
                Sharing lastSharing=Sharing::Unknown;
                while(link.current()){
                    array<BYTE,34> hello{};
                    link.read(hello.data(),33);
                    if(hello[0]=='P'){
                        if(!pairing){PostMessage(window,Result,rev,'D');return;}
                        hello[33]='P';
                    }else{
                        check(hello[0]=='B');
                        const bool reports=trusted&&!memcmp(hello.data()+1,"HBS2",4);
                        const bool files=trusted&&!memcmp(hello.data()+1,"HBS2RATEFILE",12);
                        if(trusted&&!files){
                            auto sharing=reportedSharing(hello);
                            if(sharing!=lastSharing){
                                lastSharing=sharing;
                                PostMessage(window,SharingReport,rev,(LPARAM)sharing);
                            }
                            auto end=GetTickCount64()+(sharing==Sharing::Unknown?10000:2000);
                            while(GetTickCount64()<end && !sendHotspot){
                                if(reports&&statusChannel.read(marker)!=lastStatus)break;
                                if(link.ready(false,100))throw std::runtime_error("Link closed");
                            }
                        }
                        if(files)hello[33]='F';
                        else if(trusted&&sendHotspot.load()){
                            auto cmd=sendHotspot.exchange(0);
                            if(!cmd)hello[33]='C';
                            else if(cmd=='X'&&reportedSharing(hello)!=Sharing::Enabled){
                                PostMessage(window,Result,rev,'N');hello[33]='C';
                            }else if(cmd!='H'&&memcmp(hello.data()+1,"HBS2RATEAUTO",12)){
                                // An older companion cannot distinguish a manual stop.
                                PostMessage(window,Result,rev,'U');hello[33]='C';
                            }else hello[33]=cmd;
                        }
                        else if(reports){lastStatus=statusChannel.read(marker);hello[33]=lastStatus.flags;}
                        else hello[33]='C';
                    }
                    if((hello[33]&0xe8)==0x88 && !memcmp(hello.data()+1,"HBS2RATE",8) && (lastStatus.rx||lastStatus.tx)){
                        auto packet=withRates(hello,lastStatus);
                        auto sig=key.Sign(packet);
                        link.write(packet.data()+33,9);
                        link.write(sig.data(),64);
                    }else{
                        auto sig=key.Sign(hello);
                        link.write(&hello[33],1);
                        if(hello[33]=='P'){auto pub=key.Pub();link.write(pub.data(),64);}
                        link.write(sig.data(),64);
                    }
                    BYTE reply=0;
                    link.read(&reply,1,hello[33]=='P'?95000:13500);
                    if(reply=='D'){PostMessage(window,Result,rev,'D');return;}
                    if(!trusted){
                        check(reply==(hello[33]=='P'?'A':'O'));
                        marker.assign((const char*)hello.data()+1,12);
                        trusted=true;pairing=false;
                        PostMessage(window,Changed,rev,Online);
                    } else if(hello[33]=='F'){
                        check(reply=='O');incoming::receive(link);
                    } else if(hello[33]=='X'){
                        check(reply=='X'||reply=='N'||reply=='R');
                        PostMessage(window,Result,rev,reply);
                    } else if(hello[33]=='H'||hello[33]=='R'||hello[33]=='T'){
                        check(reply=='O'||reply=='M'||reply=='R'||reply=='S');
                        PostMessage(window,Result,rev,reply);
                    } else check(reply=='O');
                }
            }catch(...){
                if(!running || revision!=rev)return;
                sendHotspot=0;
                if(pairing) {PostMessage(window,Result,rev,'F');return;}
                PostMessage(window,Changed,rev,Waiting);
                for(int i=0;i<100 && revision==rev && running;i++)Sleep(100);
            }
        }
    }catch(...){PostMessage(window,Result,rev,'K');}
}

HICON drawIcon(COLORREF color){
    const int n=32;
    HDC dc=CreateCompatibleDC(nullptr);
    BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth=n;bi.bmiHeader.biHeight=-n;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biPlanes=1;
    DWORD* bits=nullptr;
    HBITMAP b=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,(void**)&bits,nullptr,0);
    DWORD maskbits[n]{};
    for(int y=0;y<n;y++)for(int x=0;x<n;x++){
        int r=(2*x-31)*(2*x-31)+(2*y-31)*(2*y-31);
        bool rib=(y>=9&&y<=23&&((x>=7&&x<=9)||(x>=22&&x<=24)))||
                 (y>=19&&y<=21&&x>=5&&x<=26)||
                 (x>=9&&x<=22&&abs(y-(16-(x-16)*(x-16)/9))<=1);
        DWORD rgb=(GetRValue(color)<<16)|(GetGValue(color)<<8)|GetBValue(color);
        bits[y*n+x]=r>945?0:((rib||r>851)?0xffffffff:(0xff000000|rgb));
    }
    HBITMAP m=CreateBitmap(n,n,1,1,maskbits);
    ICONINFO ii{TRUE,0,0,m,b};auto icon=CreateIconIndirect(&ii);
    DeleteObject(m);DeleteObject(b);DeleteDC(dc);return icon;
}
bool savingLog=false;
static wstring hotspotLabel,adbLabel;
wstring bluetoothLabel(){
    if(state==Online&&phone)for(const auto& d:devices)
        if(d.Address.ullLong==phone)return d.szName;
    return {};
}
static StatusFrame wifiRates;
static wstring mirrorLabel;
wstring linkRate(DWORD kbps){
    if(!kbps)return {};
    wchar_t number[32]{};
    swprintf_s(number,L"%.2f",kbps>=1000000?kbps/1000000.0:kbps/1000.0);
    wstring value=number;
    while(value.back()=='0')value.pop_back();
    if(value.back()==L'.')value.pop_back();
    return value+(kbps>=1000000?L" Gbps":L" Mbps");
}
wstring speedText(StatusFrame speed){
    wstring value;
    if(speed.rx)value=L"↓ "+linkRate(speed.rx);
    if(speed.tx)value+=(value.empty()?L"":L"   ")+wstring(L"↑ ")+linkRate(speed.tx);
    return value;
}
array<bool,4> lights{};
void setStatus(int row,bool connected,const wchar_t* label,wstring name){
    for(auto& c:name)if(c<32||c==127||c==0x2028||c==0x2029)c=L' ';
    wstring line=label;
    if(!name.empty())line+=L" · "+name;
    auto id=ROW_BT+row;
    wchar_t old[512]{};
    GetDlgItemTextW(window,id,old,_countof(old));
    if(line!=old)SetDlgItemTextW(window,id,line.c_str());
    if(lights[row]!=connected){
        lights[row]=connected;
        InvalidateRect(GetDlgItem(window,LED_BT+row),nullptr,TRUE);
    }
}
void drawSection(const DRAWITEMSTRUCT& item){
    auto dc=item.hDC;
    auto r=item.rcItem;
    FillRect(dc,&r,background);
    int saved=SaveDC(dc);
    auto font=(HFONT)SendMessageW(item.hwndItem,WM_GETFONT,0,0);
    LOGFONTW lf{};
    GetObjectW(font,sizeof lf,&lf);
    lf.lfWeight=FW_SEMIBOLD;
    auto strong=CreateFontIndirectW(&lf);
    SelectObject(dc,strong?strong:font);
    SetTextColor(dc,dark?RGB(130,220,209):RGB(0,96,88));
    SetBkMode(dc,TRANSPARENT);
    wchar_t title[96]{};GetWindowTextW(item.hwndItem,title,_countof(title));
    DrawTextW(dc,title,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
    SIZE size{};
    GetTextExtentPoint32W(dc,title,(int)wcslen(title),&size);
    int middle=(r.top+r.bottom)/2;
    RECT rule{r.left+size.cx+size.cy,middle,r.right,middle+1};
    SetDCBrushColor(dc,dark?RGB(62,92,108):RGB(176,198,210));
    if(rule.left<rule.right)FillRect(dc,&rule,(HBRUSH)GetStockObject(DC_BRUSH));
    RestoreDC(dc,saved);
    if(strong)DeleteObject(strong);
}
void drawLight(const DRAWITEMSTRUCT& item){
    auto dc=item.hDC;
    auto r=item.rcItem;
    FillRect(dc,&r,background);
    bool green=lights[item.CtlID-LED_BT];
    COLORREF color=green?(dark?RGB(62,218,155):RGB(0,134,84)):(dark?RGB(255,107,112):RGB(200,43,52));
    int radius=std::max(2L,std::min(r.right-r.left,r.bottom-r.top)/4);
    int x=(r.left+r.right)/2,y=(r.top+r.bottom)/2;
    int saved=SaveDC(dc);
    SelectObject(dc,GetStockObject(NULL_PEN));
    SelectObject(dc,GetStockObject(DC_BRUSH));SetDCBrushColor(dc,color);
    Ellipse(dc,x-radius,y-radius,x+radius+1,y+radius+1);
    RestoreDC(dc,saved);
}
wstring trayText(State bluetooth,const wstring& device,bool detected,bool joined,const wstring& ssid,
                 const wstring& models,bool logging,const wstring& speed={}){
    wstring title=logging?L"Hacksoft Android Bridge · Logging":L"Hacksoft Android Bridge";
    array<wstring,3> lines{
        wstring(L"\nBluetooth: ")+bridgeStateLabels[bluetooth],
        wstring(L"\nHotspot: ")+(joined?L"Connected":detected?L"Detected":L"Not detected"),
        wstring(L"\nADB: ")+(models.empty()?L"Disconnected":L"Connected")
    };
    array<wstring,3> names{bluetooth==Online?device:L"",joined||detected?ssid:L"",models};
    // Reserve room for every status before fitting names into the shell's single buffer.
    size_t room=_countof(tray.szTip)-1-title.size();
    for(size_t i=0;i<names.size();++i){
        for(auto& c:names[i])if(c<32||c==127||c==0x2028||c==0x2029)c=L' ';
        if(!names[i].empty())lines[i]+=L" · ";
        room-=lines[i].size();
    }
    wstring suffix;
    if(joined&&!speed.empty()&&room>=speed.size()+9){
        suffix=L"  "+speed;
        room-=suffix.size();
    }
    size_t limit=0;
    while(limit<room){
        size_t used=0;
        for(const auto& name:names)used+=std::min(limit+1,name.size());
        if(used>room)break;
        ++limit;
    }
    for(size_t i=0;i<names.size();++i){
        auto& name=names[i];
        if(name.size()>limit){
            name.resize(limit-1);
            if(!name.empty()&&IS_HIGH_SURROGATE(name.back()))name.pop_back();
            name+=L"…";
        }
        title+=lines[i]+name;
        if(i==1)title+=suffix;
    }
    return title;
}
void iconUpdate(bool add=false){
    tray.cbSize=sizeof tray;tray.hWnd=window;tray.uID=1;tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
    tray.uCallbackMessage=Tray;tray.hIcon=networkIcons[connectivityIndex(hotspotActive,adbActive)];
    auto speed=joinedWifi?speedText(wifiRates):L"";
    auto device=bluetoothLabel();
    auto tip=trayText(state,device,hotspotActive,joinedWifi,hotspotLabel,adbLabel,savingLog,speed);
    wcscpy_s(tray.szTip,tip.c_str());
    setStatus(0,state==Online,bridgeStateLabels[state],device);
    setStatus(1,joinedWifi,joinedWifi?L"Connected":hotspotActive?L"Detected":L"Disconnected",hotspotLabel);
    setStatus(2,adbActive,adbActive?L"Connected":L"Disconnected",adbLabel);
    setStatus(3,!mirrorLabel.empty(),mirrorLabel.empty()?L"Disconnected":L"Mirroring",mirrorLabel);
    SetDlgItemTextW(window,WIFI_RATE,speed.c_str());
    if(!Shell_NotifyIcon(add?NIM_ADD:NIM_MODIFY,&tray)&&!add)Shell_NotifyIcon(NIM_ADD,&tray);
    SendMessage(window,WM_SETICON,ICON_SMALL,(LPARAM)tray.hIcon);
}
void detail(const wchar_t* text){SetDlgItemText(window,DETAILS,text);}
void show(){ShowWindow(window,SW_RESTORE);SetForegroundWindow(window);}
void button(int id,bool on){EnableWindow(GetDlgItem(window,id),on);}
#include "Notifications.h"
void apply(State next){
    state=next;
    if(next!=Online)phoneSharing=Sharing::Unknown;
    notices::Links connected;
    if(next==Online)connected.emplace(std::to_wstring(phone),bluetoothLabel());
    notices::changes.observe(notices::Bluetooth,connected,GetTickCount64());
    SetDlgItemText(window,STATE,bridgeStateLabels[next]);
    SetDlgItemText(window,POWER,next==Pairing?L"Cancel pairing":active?L"Turn off bridge":L"Turn on bridge");
    SetDlgItemText(window,TRUST,next==Pairing?L"Compare this code on your phone":L"Computer verification code");
    SetDlgItemText(window,CODE,computerCode.empty()?L"—":computerCode.c_str());
    button(SETUP_AUTO,next!=Pairing);
    button(DEV,!phone&&!active);button(RESCAN,!phone&&!active);
    button(PAIR,!phone&&!active&&!devices.empty());button(FORGETPC,phone!=0);
    button(POWER,phone||active);button(HOTSPOT,next==Online&&!joiningHotspot);
    InvalidateRect(GetDlgItem(window,MARK),nullptr,TRUE);
    iconUpdate();
}
void listPhones(){
    auto box=GetDlgItem(window,DEV);
    SendMessage(box,CB_RESETCONTENT,0,0);
    devices=paired();
    int preferred=0;
    for(size_t i=0;i<devices.size();++i){
        const auto& d=devices[i];
        wchar_t suffix[18]{};
        swprintf_s(suffix,L"  ·  %02X:%02X",d.Address.rgBytes[1],d.Address.rgBytes[0]);
        wstring title=wstring(d.szName)+suffix;
        SendMessage(box,CB_ADDSTRING,0,(LPARAM)title.c_str());
        if(d.Address.ullLong==phone||(!phone && wstring(d.szName).find(L"S23")!=wstring::npos))preferred=(int)i;
    }
    if(phone&& (devices.empty()||devices[preferred].Address.ullLong!=phone)){
        preferred=(int)SendMessage(box,CB_ADDSTRING,0,(LPARAM)L"Saved phone · unavailable");
    }
    if(!phone && devices.empty())SendMessage(box,CB_ADDSTRING,0,(LPARAM)L"No paired Bluetooth devices");
    SendMessage(box,CB_SETCURSEL,preferred,0);
}
void reset(){
    connectivity::cancel();
    statusChannel.read({});
    revision=++generation;sendHotspot=0;active=false;
}
void start(ULONGLONG addr,bool pairing){
    reset();active=true;
    if(pairing)computerCode.clear();
    apply(pairing?Pairing:Waiting);
    detail(pairing?L"On the phone, choose Pair a computer and select this PC. Approve only if both codes match.":
        L"Turn on the Hacksoft Android Bridge tile on your phone. The PC will reconnect automatically.");
    std::thread(worker,generation,addr,pairing).detach();
}
constexpr UINT usbFirst=5000;
HMENU trayMenu(bool blocked,const vector<UsbTarget>& devicesUsb={}){
    HMENU m=CreatePopupMenu();
    AppendMenu(m,MF_STRING,HEAD,L"Open Hacksoft Android Bridge");
    AppendMenu(m,MF_STRING,SCREEN_TOOLS,L"ADB && screen mirror");
    AppendMenu(m,MF_STRING,PACKAGE_TOOLS,L"Package manager");
    AppendMenu(m,MF_STRING,LOG_TOOLS,L"Android message log");
    AppendMenu(m,MF_STRING|(savingLog?MF_CHECKED:MF_UNCHECKED),LOG_TOGGLE,L"Save Android log to PC");
    AppendMenu(m,MF_STRING,DEV_TOOLS,L"Device and files");
    if(incoming::available())AppendMenu(m,MF_STRING|(blocked?MF_GRAYED:0),RECEIVE_FILES,L"Receive files…");
    AppendMenu(m,MF_STRING,SETUP_TOOLS,L"ADB setup");
    AppendMenu(m,MF_STRING,SETTINGS_TOOLS,L"Settings…");
    AppendMenu(m,MF_STRING,MANUAL_OPEN,L"User manual");
    AppendMenu(m,MF_SEPARATOR,0,nullptr);
    // Separate IDs preserve the user's choice if state changes while the menu is open.
    bool stop=phoneSharing==Sharing::Enabled;
    AppendMenu(m,MF_STRING|(state==Online&&!connectivity::adbBusy()&&IsWindowEnabled(GetDlgItem(window,HOTSPOT))?0:MF_GRAYED),
        stop?TRAY_STOP_HOTSPOT:TRAY_START_HOTSPOT,stop?L"Turn off mobile hotspot":L"Turn on mobile hotspot");
    AppendMenu(m,MF_STRING|(connectivity::canConnectAdb()?0:MF_GRAYED),TRAY_ADB,
               connectivity::adbBusy()?L"Connecting ADB…":L"Connect ADB");
    for(size_t i=0;i<devicesUsb.size()&&i<64;i++){
        const auto& usb=devicesUsb[i];
        auto label=L"USB tethering · "+usb.model;
        if(devicesUsb.size()>1)label+=L" · "+usb.serial;
        std::replace(label.begin(),label.end(),L'&',L'_');
        auto actions=CreatePopupMenu();
        AppendMenu(actions,MF_STRING,usbFirst+2*i,L"Turn on USB tethering");
        AppendMenu(actions,MF_STRING,usbFirst+2*i+1,L"Turn off USB tethering");
        AppendMenu(m,MF_POPUP|(!blocked&&connectivity::canConnectAdb()?0:MF_GRAYED),(UINT_PTR)actions,label.c_str());
    }
    AppendMenu(m,MF_STRING|(state==Pairing?MF_GRAYED:0),SETUP_AUTO,L"Set up automatic hotspot");
    AppendMenu(m,MF_STRING|(phone||active?0:MF_GRAYED),POWER,active?L"Turn off bridge":L"Turn on bridge");
    AppendMenu(m,MF_SEPARATOR,0,nullptr);
    AppendMenu(m,MF_STRING,QUITAPP,L"Exit");
    if(blocked)for(auto id:{HEAD,SCREEN_TOOLS,PACKAGE_TOOLS,DEV_TOOLS,SETUP_TOOLS,SETTINGS_TOOLS,MANUAL_OPEN,TRAY_START_HOTSPOT,TRAY_STOP_HOTSPOT,TRAY_ADB,SETUP_AUTO,POWER,QUITAPP})
        EnableMenuItem(m,id,MF_BYCOMMAND|MF_GRAYED);
    return m;
}
void menu(){
    const bool blocked=!IsWindowEnabled(window);
    POINT pt;GetCursorPos(&pt);SetForegroundWindow(blocked?GetLastActivePopup(window):window);
    auto usb=trayUsb; // Freeze the menu targets while Windows dispatches timer events.
    HMENU m=trayMenu(blocked,usb);
    UINT cmd=TrackPopupMenu(m,TPM_RIGHTBUTTON|TPM_RETURNCMD,pt.x,pt.y,0,window,nullptr);
    DestroyMenu(m);
    if(cmd>=usbFirst&&cmd<usbFirst+2*usb.size()){
        if(IsWindowEnabled(window)&&connectivity::canConnectAdb())
            connectivity::tether(usb[(cmd-usbFirst)/2],(cmd-usbFirst)%2==0);
    }else if(cmd)SendMessage(window,WM_COMMAND,cmd,0);
}
DWORD themePreference(){
    auto pref=get<DWORD>(L"Theme",RRF_RT_REG_DWORD,0);
    return pref<=2?pref:0;
}
bool useDark(DWORD choice,DWORD light){return choice==1||(choice!=2&&!light);}
void theme(){
    DWORD light=1,n=sizeof light;
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&n);
    dark=useDark(themePreference(),light);
    BOOL value=dark;DwmSetWindowAttribute(window,20,&value,sizeof value);
    if(background)DeleteObject(background);
    background=CreateSolidBrush(dark?RGB(18,32,45):RGB(243,248,252));
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_ERASE);
}
HFONT face(int size){
    return CreateFontW(-MulDiv(size,GetDpiForWindow(window),72),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");
}
#include "Preferences.h"
#include "Desktop.h"
#include "HotspotSetup.h"
#include "AndroidTools.h"
HWND bridgeWindow(){
    auto found=FindWindowW(L"#32770",L"Hacksoft Android Bridge 1.7.1");
    if(!found)found=FindWindowW(L"#32770",L"Hacksoft Android Bridge 1.7.0");
    if(!found)found=FindWindowW(L"#32770",L"Hacksoft Android Bridge 1.6.1");
    if(!found)found=FindWindowW(L"#32770",L"Hacksoft Android Bridge 1.6.0");
    if(!found)found=FindWindowW(L"#32770",L"Hacksoft Android Bridge 1.5.0");
    return found?found:FindWindowW(L"#32770",L"Hacksoft Android Bridge");
}
#include "Recovery.h"
#include "Standalone.h"
#include "Mirror.h"
#include "UsbTether.h"
#include "Startup.h"
#include "Connectivity.h"
#include "ToolsUi.h"
#include "Incoming.h"
#include "Manual.h"
#include "Onboarding.h"
#include "Logcat.h"
INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    if(restartMessage && msg==restartMessage){iconUpdate(true);return TRUE;}
    switch(msg){
    case WM_INITDIALOG:{
        window=h;restartMessage=RegisterWindowMessageW(L"TaskbarCreated");theme();
        if(!trayLaunch&&(runSetup||!get<DWORD>(L"WelcomeComplete",RRF_RT_REG_DWORD,0)))
            PostMessage(h,WM_APP+57,0,0);
        heading=face(14);fontCode=face(14);
        SendDlgItemMessage(h,HEAD,WM_SETFONT,(WPARAM)heading,0);
        SendDlgItemMessage(h,CODE,WM_SETFONT,(WPARAM)fontCode,0);
        desktop::attach(h);
        for(int i=0;i<4;i++){icons[i]=drawIcon(colors[i]);networkIcons[i]=drawIcon(networkColors[i]);}
        SetTimer(h,connectivity::tickId,250,nullptr);
        phone=get<ULONGLONG>(L"Phone",RRF_RT_REG_QWORD,0);
        listPhones();iconUpdate(true);
        if(phone&&get<DWORD>(L"On",RRF_RT_REG_DWORD,1)){
            start(phone,false);
            connectivity::armSignIn();
        }
        else {
            apply(Off);
            detail(phone?L"Turn on the bridge to reconnect to your phone.":L"In Hacksoft Android Bridge on your phone, tap Pair a computer and select this PC. Then select the phone here and click Pair.");
        }
        return TRUE;
    }
    case WM_TIMER:if(w==connectivity::tickId){connectivity::tick();notices::post(notices::changes.take(GetTickCount64()));return TRUE;}break;
    case WM_SETTINGCHANGE:theme();return TRUE;
    case WM_CTLCOLORDLG:return (INT_PTR)background;
    case WM_CTLCOLORSTATIC:{
        auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);
        int id=GetDlgCtrlID((HWND)l);
        SetTextColor(dc,id==CODE?(dark?RGB(100,227,207):RGB(0,107,88)):(dark?RGB(234,243,251):RGB(17,45,63)));
        return (INT_PTR)background;
    }
    case WM_DRAWITEM:{
        auto d=(DRAWITEMSTRUCT*)l;
        if(d->CtlID>=SECTION_STATUS&&d->CtlID<=SECTION_TOOLS){drawSection(*d);return TRUE;}
        if(d->CtlID>=LED_BT&&d->CtlID<=LED_MIRROR){drawLight(*d);return TRUE;}
        if(d->CtlID!=MARK)break;
        FillRect(d->hDC,&d->rcItem,background);
        int sz=std::min(d->rcItem.right,d->rcItem.bottom);
        DrawIconEx(d->hDC,0,0,icons[state],sz,sz,0,nullptr,DI_NORMAL);return TRUE;
    }
    case KeyReady:{
        if(w==generation){
            {std::lock_guard<std::mutex> lock(codeLock);computerCode=pendingCode;}
            SetDlgItemText(h,CODE,computerCode.c_str());
        }
        return TRUE;
    }
    case Changed:
        if(w!=generation)return TRUE;
        if(l==Online){
            if(!phone){
                auto idx=SendDlgItemMessage(h,DEV,CB_GETCURSEL,0,0);
                if(idx<0||(size_t)idx>=devices.size())return TRUE;
                phone=devices[(size_t)idx].Address.ullLong;
                save(L"Phone",phone);save(L"On",DWORD(1));
            }
            apply(Online);
            detail(L"The bridge is ready.");
            connectivity::onTrustedConnection();
        }else{
            statusChannel.read({});
            connectivity::standalone=false;
            connectivity::requestMode=startup::Restore::None;
            connectivity::onLostConnection();
            apply(Waiting);
            detail(L"Waiting for a Bluetooth connection. Check the phone tile and keep Bluetooth on. Retrying every 10 seconds.");
        }
        return TRUE;
    case SharingReport:
        if(w==generation&&state==Online)phoneSharing=(Sharing)l;
        return TRUE;
    case Result:
        if(w!=generation)return TRUE;
        if(l=='O'||l=='M'||l=='R'||l=='S'||l=='U'||l=='X'||l=='N'){
            connectivity::reply(l);
        }else{
            reset();apply(Off);
            detail(l=='K'?L"Windows could not open the signing key. Check your Windows account or pair again.":
                   l=='D'?L"Approval is missing. Forget the computer on the phone and pair both devices again.":
                   L"Could not pair. On the phone select this PC in Hacksoft Android Bridge, then click Pair here within 90 seconds.");
        }
        return TRUE;
    case incoming::Offer:incoming::notify();return TRUE;
    case incoming::Done:
        if(w==generation)notices::post(l==1?L"Files saved from Android.":L"Transfer stopped. Check the destination for completed files.",l!=1);
        return TRUE;
    case WM_APP+57:
        if(IsWindowEnabled(h)){show();onboarding::open(h);}
        return TRUE;
    case WM_APP+18:
        if(state==Online&&IsWindowEnabled(GetDlgItem(h,HOTSPOT))) {
            connectivity::standalone=false;sendHotspot='H';button(HOTSPOT,false);
            SetWindowLongPtrW(h,DWLP_MSGRESULT,1);
        }else SetWindowLongPtrW(h,DWLP_MSGRESULT,0);
        return TRUE;
    case WM_COMMAND:{
        if(!IsWindowEnabled(h)&&LOWORD(w)!=LOG_TOGGLE&&LOWORD(w)!=LOG_TOOLS)return TRUE;
        switch(LOWORD(w)){
        case SCREEN_TOOLS:mirror::open(h);break;
        case PACKAGE_TOOLS:androidTools::openManager(h);break;
        case LOG_TOOLS:logcat::open();break;
        case LOG_TOGGLE:logcat::toggle();break;
        case DEV_TOOLS:fileTools::open(h);break;
        case RECEIVE_FILES:incoming::accept();break;
        case SETUP_TOOLS:installer::open(h);break;
        case MANUAL_OPEN:manual::open(h);break;
        case SETTINGS_TOOLS:folders::open(h);break;
        case SETUP_AUTO:
            if(state!=Pairing)setup::open(h);
            break;
        case RESCAN:listPhones();apply(state);break;
        case HEAD:show();break;
        case PAIR:{
            auto idx=SendDlgItemMessage(h,DEV,CB_GETCURSEL,0,0);
            if(!active&&!phone&&idx>=0&&(size_t)idx<devices.size())start(devices[(size_t)idx].Address.ullLong,true);
            break;
        }
        case FORGETPC:{
            if(MessageBoxW(h,L"Remove the saved phone and this Windows account’s signing key? Also forget the computer on the phone.",L"Forget phone",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)break;
            reset();
            try {Key key;key.Open(false);if(!NCryptDeleteKey(key.handle,0))key.handle=0;}catch(...){}
            phone=0;save(L"Phone",phone);computerCode.clear();listPhones();apply(Off);
            detail(L"Phone removed. Forget this computer on your phone before pairing again.");break;
        }
        case POWER:
            if(active){reset();save(L"On",DWORD(0));apply(Off);detail(L"Bluetooth bridge off on this PC. The phone hotspot is unchanged.");}
            else if(phone){save(L"On",DWORD(1));start(phone,false);}
            break;
        case TRAY_ADB:connectivity::connectAdb();break;
        case TRAY_STOP_HOTSPOT:
            if(state==Online&&phoneSharing==Sharing::Enabled&&!connectivity::adbBusy()&&IsWindowEnabled(GetDlgItem(h,HOTSPOT)))
                connectivity::stopSharing();
            break;
        case TRAY_START_HOTSPOT:
        case HOTSPOT:
            if(state==Online&&!connectivity::adbBusy()&&IsWindowEnabled(GetDlgItem(h,HOTSPOT))){
                connectivity::begin(startup::Restore::None,LOWORD(w)==TRAY_START_HOTSPOT);
            }break;
        case HIDEAPP:case IDCANCEL:ShowWindow(h,SW_HIDE);break;
        case QUITAPP:KillTimer(h,connectivity::tickId);logcat::shutdown();running=false;reset();Shell_NotifyIcon(NIM_DELETE,&tray);DestroyWindow(h);PostQuitMessage(0);break;
        }
        return TRUE;
    }
    case Tray:
        if(!IsWindowEnabled(h)&&l!=WM_RBUTTONUP){SetForegroundWindow(GetLastActivePopup(h));return TRUE;}
        if(l==NIN_BALLOONUSERCLICK&&incoming::available())incoming::accept();
        if(l==WM_LBUTTONUP){
            if(IsWindowVisible(h)&&!IsIconic(h))ShowWindow(h,SW_HIDE);
            else show();
        }
        if(l==WM_RBUTTONUP)menu();
        return TRUE;
    case WM_SIZE:if(w==SIZE_MINIMIZED)ShowWindow(h,SW_HIDE);break;
    case WM_CLOSE:ShowWindow(h,SW_HIDE);return TRUE;
    }
    return FALSE;
}
#include "NativeApi.h"

extern "C" __declspec(dllexport) int WINAPI HB_RunDesktopV1(HINSTANCE app,LPWSTR argv){
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data))return 2;
    if(wstring(argv)==L"--self-test"){
        try{
            Key key;key.Open(true,true);auto pub=key.Pub();auto code=key.Code();
            array<BYTE,34> message{};message[0]='B';message[33]='C';
            check(BCryptGenRandom(nullptr,&message[1],32,BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0);
            auto sig=key.Sign(message);
            auto hash=sha(message.data(),34);
            check(!NCryptVerifySignature(key.handle,nullptr,hash.data(),32,sig.data(),64,0));
            message[33]='H';hash=sha(message.data(),34);
            check(NCryptVerifySignature(key.handle,nullptr,hash.data(),32,sig.data(),64,0)!=0);
            check(code.size()==16 && pub.size()==64);
            Link link(0);
            SOCKET test=socket(AF_BTH,SOCK_STREAM,BTHPROTO_RFCOMM);check(test!=INVALID_SOCKET);
            link.s=test; ULONG yes=1;
            check(setsockopt(test,SOL_RFCOMM,(int)SO_BTH_AUTHENTICATE,(char*)&yes,4)==0);
            check(setsockopt(test,SOL_RFCOMM,(int)SO_BTH_ENCRYPT,(char*)&yes,4)==0);
            check(!paired().empty());
            return 0;
        }catch(...){return 3;}
    }
    startup::launchMode=startup::parse(argv);
    trayLaunch=wstring(argv)==L"--tray"||startup::launchMode!=startup::Restore::None;
    runSetup=wstring(argv)==L"--setup";
    auto singleton=CreateMutexW(nullptr,FALSE,L"Local\\Hacksoft.Bridge.Client.1");
    if(singleton && GetLastError()==ERROR_ALREADY_EXISTS){
        auto prev=bridgeWindow();
        if(prev&&!trayLaunch){
            ShowWindow(prev,SW_RESTORE);SetForegroundWindow(GetLastActivePopup(prev));
            if(runSetup)PostMessage(prev,WM_APP+57,0,0);
        }
        return 0;
    }
    if(!preferences::initialize()){
        MessageBoxW(nullptr,L"Could not move your settings. Check access to HKCU\\Software\\Hacksoft and try again.",L"Hacksoft Android Bridge",MB_ICONERROR);
        return 4;
    }
    InitCommonControls();
    auto mainWindow=CreateDialogParamW(app,MAKEINTRESOURCEW(IDD_MAIN),nullptr,dialog,0);
    if(!mainWindow)return 1;
    if(!trayLaunch)ShowWindow(mainWindow,SW_SHOWNORMAL);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0){
        if(logcat::current&&IsDialogMessageW(logcat::current->h,&msg))continue;
        if(IsDialogMessageW(mainWindow,&msg))continue;
        TranslateMessage(&msg);DispatchMessageW(&msg);
    }
    ExitProcess(0);
}
