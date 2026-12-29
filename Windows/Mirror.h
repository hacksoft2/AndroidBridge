#pragma once
#include <ws2tcpip.h>
#include <wincodec.h>
#include <iphlpapi.h>
#include <wlanapi.h>
#include <set>
#include <cwctype>
#pragma comment(lib,"iphlpapi")
#pragma comment(lib,"wlanapi")
#pragma comment(lib,"windowscodecs")

namespace pairing { bool open(HWND); }
namespace mirror {
using namespace setup;
using std::to_wstring;
using preferences::read;
using preferences::write;
struct Phone {
    wstring id,serial,label;
    bool wireless=false;
    wstring hardware;
    wstring model()const{
        auto start=label.find_first_not_of(L" ",label.find(L' ')),end=label.rfind(L"  ·  ");
        return start<end?label.substr(start,end-start):L"";
    }
};
bool validAddress(const wstring& address){
    auto split=address.rfind(L':');
    if(split==wstring::npos||split==0||split+1==address.size())return false;
    auto port=address.substr(split+1),ip=address.substr(0,split);
    if(port.size()>5||port.find_first_not_of(L"0123456789")!=wstring::npos||_wtoi(port.c_str())<1||_wtoi(port.c_str())>65535)return false;
    IN_ADDR v4{};IN6_ADDR v6{};
    if(ip.front()=='['&&ip.back()==']')return InetPtonW(AF_INET6,ip.substr(1,ip.size()-2).c_str(),&v6)==1;
    return InetPtonW(AF_INET,ip.c_str(),&v4)==1;
}
vector<Phone> phones(const wstring& list){
    vector<Phone> rows;
    for(auto& device:parseDevices(list)){
        auto mark=device.label.rfind(L"  ·  ");
        if(mark==wstring::npos)continue;
        auto s=device.label.substr(mark+5);
        if(s.empty()||s.front()=='-'||s.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.:%[]-")!=wstring::npos||
           s.find(L"emulator-")==0)continue;
        bool net=s.find(L':')!=wstring::npos||s.find(L"._tcp")!=wstring::npos;
        rows.push_back({device.transport,s,(net?L"Wi-Fi    ":L"USB    ")+device.label,net});
    }
    return rows;
}
// Keep an association intact while Windows obtains an address. Retry only
// when the selected network is still disconnected.
template<class Joined,class Gateway,class Connect,class Wait>
wstring awaitNetwork(bool requested,const std::atomic<bool>& cancel,Joined joined,Gateway gateway,Connect connect,Wait wait){
    for(int i=0;i<72&&!cancel;++i){
        auto address=gateway();
        if(!address.empty())return address;
        if(i%16==(requested?6:0)&&!joined()&&!cancel)connect();
        wait();
    }
    return cancel?wstring{}:gateway();
}
struct Wifi{
    HANDLE client=nullptr;
    vector<std::pair<GUID,wstring>> profiles;
    vector<GUID> adapters;
    Wifi(){
        DWORD version=0;if(WlanOpenHandle(2,nullptr,&version,&client)!=0)return;
        WLAN_INTERFACE_INFO_LIST* interfaces=nullptr;
        if(WlanEnumInterfaces(client,nullptr,&interfaces))return;
        for(DWORD i=0;i<interfaces->dwNumberOfItems;++i){
            auto id=interfaces->InterfaceInfo[i].InterfaceGuid;
            adapters.push_back(id);
            WLAN_PROFILE_INFO_LIST* names=nullptr;
            if(WlanGetProfileList(client,&id,nullptr,&names))continue;
            for(DWORD j=0;j<names->dwNumberOfItems;++j)profiles.emplace_back(id,names->ProfileInfo[j].strProfileName);
            WlanFreeMemory(names);
        }
        WlanFreeMemory(interfaces);
    }
    ~Wifi(){if(client)WlanCloseHandle(client,nullptr);}
    wstring connected(GUID id,wstring* ssid=nullptr,StatusFrame* rates=nullptr){
        WLAN_CONNECTION_ATTRIBUTES* attr=nullptr;DWORD n=0;
        if(WlanQueryInterface(client,&id,wlan_intf_opcode_current_connection,nullptr,&n,(void**)&attr,nullptr))return {};
        wstring current=attr->isState==wlan_interface_state_connected?attr->strProfileName:L"";
        if(rates&&!current.empty()){
            rates->rx=attr->wlanAssociationAttributes.ulRxRate;
            rates->tx=attr->wlanAssociationAttributes.ulTxRate;
        }
        if(ssid&&!current.empty()){
            const auto& network=attr->wlanAssociationAttributes.dot11Ssid;
            if(network.uSSIDLength&&network.uSSIDLength<=sizeof(network.ucSSID))
                *ssid=wide(string((const char*)network.ucSSID,network.uSSIDLength));
        }
        WlanFreeMemory(attr);
        return current;
    }
    wstring gateway(GUID id,const wstring& name){
        if(connected(id)!=name)return {};
        ULONG size=32768;
        vector<BYTE> memory(size);
        for(int i=0;i<2;++i){
            auto first=(IP_ADAPTER_ADDRESSES*)memory.data();
            auto e=GetAdaptersAddresses(AF_INET,GAA_FLAG_INCLUDE_GATEWAYS,nullptr,first,&size);
            if(e==ERROR_BUFFER_OVERFLOW){memory.resize(size);continue;}
            if(e!=NO_ERROR)break;
            for(auto it=first;it;it=it->Next){
                GUID guid{};if(ConvertInterfaceLuidToGuid(&it->Luid,&guid)||!IsEqualGUID(guid,id))continue;
                if(it->OperStatus!=IfOperStatusUp||!it->FirstGatewayAddress)continue;
                auto addr=(sockaddr_in*)it->FirstGatewayAddress->Address.lpSockaddr;
                wchar_t ip[64]{};
                if(addr&&addr->sin_family==AF_INET&&addr->sin_addr.S_un.S_addr&&InetNtopW(AF_INET,&addr->sin_addr,ip,64))return ip;
            }
            break;
        }
        return {};
    }
    wstring join(const wstring& name,bool request,const std::atomic<bool>& cancel){
        auto match=std::find_if(profiles.begin(),profiles.end(),[&](auto& p){return name==p.second;});
        require(!name.empty()&&match!=profiles.end(),L"Select a saved Wi-Fi profile for your phone. If the list is empty, check Wi-Fi and Windows location access.");
        auto id=match->first;
        for(const auto& entry:profiles)
            if(entry.second==name&&connected(entry.first)==name){id=entry.first;break;}
        auto address=gateway(id,name);if(!address.empty())return address;
        if(request){
            DWORD_PTR result=0;
            auto host=window?window:bridgeWindow();
            if(!host)standalone::request();
            else require(SendMessageTimeoutW(host,WM_APP+18,0,0,SMTO_ABORTIFHUNG,1500,&result)&&result,
                L"Connect Bluetooth in the running Bridge app or exit it to use standalone Bluetooth.");
        }
        WLAN_CONNECTION_PARAMETERS params{};params.wlanConnectionMode=wlan_connection_mode_profile;
        params.strProfile=name.c_str();params.dot11BssType=dot11_BSS_type_infrastructure;
        address=awaitNetwork(request,cancel,[&]{return connected(id)==name;},[&]{return gateway(id,name);},[&]{
            auto error=WlanConnect(client,&id,&params,nullptr);
            require(error!=ERROR_ACCESS_DENIED,L"Windows did not allow the Wi-Fi request. Check location access or connect to the saved profile in Windows.");
        },[]{Sleep(500);});
        if(!address.empty())return address;
        throw Stop{L"Could not confirm the selected Wi-Fi profile and gateway. Check the profile, Windows location access and the phone hotspot."};
    }
};
constexpr wchar_t scrcpyFolder[]=L"scrcpy-win64-v5.2";
constexpr wchar_t scrcpyKey[]=L"Scrcpy executable";
wstring managedScrcpy(){return managedRoot()+L"\\"+scrcpyFolder+L"\\scrcpy.exe";}
bool validScrcpy(const wstring& path){
    if(path.empty()||path.size()>=1024||PathIsRelativeW(path.c_str())||PathIsUNCW(path.c_str())||
       path.find(L'"')!=wstring::npos||_wcsicmp(PathFindFileNameW(path.c_str()),L"scrcpy.exe"))return false;
    auto attributes=GetFileAttributesW(path.c_str());
    return attributes!=INVALID_FILE_ATTRIBUTES&&!(attributes&FILE_ATTRIBUTE_DIRECTORY);
}
wstring automaticScrcpy(){
    wchar_t value[32768]{};
    auto len=GetEnvironmentVariableW(L"PATH",value,32768);
    if(len&&len<32768){
        std::wistringstream list(value);wstring entry;
        while(std::getline(list,entry,L';')){
            entry=tidy(entry);
            if(entry.size()>1&&entry.front()=='"'&&entry.back()=='"')entry=entry.substr(1,entry.size()-2);
            if(entry.empty()||PathIsRelativeW(entry.c_str())||PathIsUNCW(entry.c_str()))continue;
            auto file=entry+L"\\scrcpy.exe";
            if(validScrcpy(file))return file;
        }
    }
    wstring file=L"C:\\Tools\\ADB\\SCRCPY\\scrcpy.exe";
    if(validScrcpy(file))return file;
    file=managedScrcpy();
    return validScrcpy(file)?file:L"";
}
wstring scrcpy(){
    auto path=read(scrcpyKey);
    if(path.empty())path=automaticScrcpy();
    require(validScrcpy(path),L"Run Install-Scrcpy in PowerShell or choose scrcpy.exe in Settings.");
    return path;
}
struct Frame{int w=0,h=0;int edge[4]{};};
struct ComInit{HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);~ComInit(){if(SUCCEEDED(result))CoUninitialize();}};
Frame measurePixels(const vector<BYTE>& pixels,UINT w,UINT h){
    Frame frame{(int)w,(int)h,{}};
    for(int i=0;i<4;++i){
        int length=i<2?h:w,span=i<2?w:h,seen=0;frame.edge[i]=-1;
        for(int depth=0;depth<length*46/100;++depth){
            int pos=i%2?length-depth-1:depth,bright=0;
            for(int sample=1;sample<=32&&bright<4;++sample){
                int t=sample*span/33;
                auto index=4*(i<2?pos*w+t:t*w+pos);
                if(std::max({pixels[index],pixels[index+1],pixels[index+2]})>12)++bright;
            }
            seen=bright>=4?seen+1:0;
            if(seen==4){frame.edge[i]=depth-3;break;}
        }
    }
    return frame;
}
Frame measure(const string& png){
    ComInit com;
    ComPtr<IWICImagingFactory> factory;ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> image;ComPtr<IWICFormatConverter> format;
    ComPtr<IStream> stream;stream.Attach(SHCreateMemStream((BYTE*)png.data(),(UINT)png.size()));
    UINT w=0,h=0;
    require(stream&&SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))&&
        SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder))&&
        SUCCEEDED(decoder->GetFrame(0,&image))&&SUCCEEDED(image->GetSize(&w,&h))&&w>=32&&h>=32&&w<=10000&&h<=10000&&w*h<30000000&&
        SUCCEEDED(factory->CreateFormatConverter(&format))&&SUCCEEDED(format->Initialize(image.Get(),GUID_WICPixelFormat32bppBGRA,
        WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)),L"Cannot read a screen capture for auto-trim. Check the screen and try again.");
    vector<BYTE> pixels(w*h*4);
    require(SUCCEEDED(format->CopyPixels(nullptr,4*w,(UINT)pixels.size(),pixels.data())),L"Cannot read captured pixels.");
    return measurePixels(pixels,w,h);
}
struct Size {int width=0,height=0;wstring crop;};
Size crop(const Frame& a,const Frame& b,int naturalWidth,int naturalHeight){
    bool sideways=a.w==naturalHeight&&a.h==naturalWidth&&naturalWidth!=naturalHeight;
    if(a.w!=b.w||a.h!=b.h||(!sideways&&(a.w!=naturalWidth||a.h!=naturalHeight)))return {};
    int remove[4]{};
    for(int i:{0,2}){
        int length=i==0?a.h:a.w;
        int start=std::min(a.edge[i],b.edge[i]),end=std::min(a.edge[i+1],b.edge[i+1]);
        if(std::min(start,end)>=std::max(8,length/200)&&std::abs(a.edge[i]-b.edge[i])<=std::max(4,length/400)&&
          std::abs(a.edge[i+1]-b.edge[i+1])<=std::max(4,length/400)&&length-start-end>=length/5){
            remove[i]=start;remove[i+1]=end;
        }
    }
    int w=a.w-remove[2]-remove[3],h=a.h-remove[0]-remove[1];
    if(w==a.w&&h==a.h)return {};
    return {w,h,to_wstring(sideways?h:w)+L":"+to_wstring(sideways?w:h)+L":"+to_wstring(sideways?remove[0]:remove[2])+L":"+to_wstring(sideways?remove[2]:remove[0])};
}
struct Settings{
    int mode=0,angle=0,limit=0,fps=0,width=0,height=0,top=0,bottom=0;
    bool audio=false,view=false,darkScreen=false,fit=false,trim=false,full=false,borderless=false,request=false;
    Phone phone;
    wstring endpoint,profile,record,mirrorModel;
    DWORD expectedMirror=0;
};
// Mirroring must never run adb connect, change transport, or request a hotspot.
Phone existing(const vector<Phone>& rows,const Phone& selected,const wstring& address){
    if(!selected.id.empty()){
        for(auto& p:rows)if(p.id==selected.id&&p.serial==selected.serial)return p;
        throw Stop{L"The selected phone disconnected. Refresh devices or connect ADB first."};
    }
    if(!address.empty()){
        for(auto& p:rows)if(p.serial==address)return p;
        throw Stop{L"This address is not connected. Connect ADB first or choose a connected phone."};
    }
    require(!rows.empty(),L"No authorized phone. Connect ADB first and approve debugging on the phone.");
    require(rows.size()==1,L"Choose the phone to mirror from the connected devices.");
    return rows.front();
}
#include "MirrorSessions.h"
wstring argsFor(const Settings& s,Size visible){
    wstring args;
    if(!s.audio)args+=L" --no-audio";
    if(s.view)args+=L" --no-control";
    if(s.darkScreen)args+=L" --turn-screen-off";
    if(s.full)args+=L" --fullscreen";
    if(s.borderless||s.fit)args+=L" --window-borderless";
    if(s.angle)args+=L" --display-orientation="+to_wstring(s.angle);
    if(s.limit)args+=L" --max-size="+to_wstring(s.limit);
    if(s.fps)args+=L" --max-fps="+to_wstring(s.fps);
    if(!visible.crop.empty())args+=L" --crop="+visible.crop;
    if(!s.full&&s.fit){
        RECT area{};
        require(visible.width>0&&visible.height>0&&SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0),L"Could not determine screen dimensions.");
        if(s.angle==90||s.angle==270)std::swap(visible.width,visible.height);
        int height=std::min<int>(area.bottom-area.top,(area.right-area.left)*visible.height/visible.width);
        int width=height*visible.width/visible.height;
        args+=L" --window-height="+to_wstring(height)+L" --window-x="+to_wstring(area.left+(area.right-area.left-width)/2)+L" --window-y="+to_wstring(area.top);
    }else if(!s.full){
        if(s.width)args+=L" --window-width="+to_wstring(s.width);
        if(s.height)args+=L" --window-height="+to_wstring(s.height);
    }
    if(!s.record.empty())args+=L" --record=\""+s.record+L"\"";
    return args;
}

struct Reply {
    vector<Phone> rows;
    vector<wstring> profiles,addresses;
    wstring status,summary,extra,help,detectedProfile;
    Phone target;
    bool scanned=false,success=false;
};
// Give scrcpy the SDK path without changing the host process environment.
vector<wchar_t> childEnvironment(const wstring& adb){
    auto block=GetEnvironmentStringsW();
    require(block!=nullptr,L"Cannot read the Windows environment.");
    std::unique_ptr<wchar_t,decltype(&FreeEnvironmentStringsW)> guard(block,FreeEnvironmentStringsW);
    vector<wstring> entries{L"ADB="+adb};
    for(auto p=block;*p;p+=wcslen(p)+1)
        if(_wcsnicmp(p,L"ADB=",4)!=0)entries.emplace_back(p);
    std::sort(entries.begin(),entries.end(),[](auto& a,auto& b){return _wcsicmp(a.c_str(),b.c_str())<0;});
    vector<wchar_t> data;
    for(auto& item:entries)data.insert(data.end(),item.c_str(),item.c_str()+item.size()+1);
    data.push_back(0);
    return data;
}
struct Operation {
    Settings s;
    const std::atomic<bool>& cancel;
    wstring adb;
    Reply out;
    string raw(const wstring& command,DWORD wait=16000){
        return runAdb(adb,command,cancel,wait);
    }
    wstring call(const wstring& command,DWORD wait=16000){return tidy(wide(raw(command,wait)));}
    void identify(Phone& p){
        try{
            auto value=call(L"-t "+p.id+L" shell getprop ro.serialno",2500);
            if(!value.empty()&&value.size()<256&&!same(value,L"unknown")&&value.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==wstring::npos)p.hardware=value;
        }catch(const Stop&){}
    }
    void scan(){
        auto list=call(L"devices -l");
        out.rows=phones(list);out.scanned=true;
        if(window)for(auto& row:out.rows)identify(row);
        for(auto& row:out.rows)if(validAddress(row.serial))out.addresses.push_back(row.serial);
        try{
            std::wistringstream lines(call(L"mdns services",5000));wstring line;
            while(std::getline(lines,line)){
                std::wistringstream parse(line);wstring name,kind,addr;parse>>name>>kind>>addr;
                if((kind==L"_adb._tcp"||kind==L"_adb-tls-connect._tcp")&&validAddress(addr)&&
                  std::find(out.addresses.begin(),out.addresses.end(),addr)==out.addresses.end())out.addresses.push_back(addr);
            }
        }catch(const Stop&){if(cancel)throw;}
        Wifi wifi;
        for(auto& p:wifi.profiles){
            out.profiles.push_back(p.second);
            if(out.rows.empty())continue;
            auto gateway=wifi.gateway(p.first,p.second);
            if(!gateway.empty())for(const auto& row:out.rows)
                if(row.wireless&&row.serial.find(gateway+L":")==0)out.detectedProfile=p.second;
        }
        out.summary=to_wstring(out.rows.size())+(out.rows.size()==1?L" authorized ADB connection. ":L" authorized ADB connections. ");
        if(list.find(L"unauthorized")!=wstring::npos)out.summary+=L"Unlock the other phone and approve USB debugging. ";
        if(list.find(L"offline")!=wstring::npos)out.summary+=L"A device is offline. ";
        if(out.rows.empty())out.summary+=L"Attach a USB cable or enter a paired wireless address.";
        else out.summary+=L"Auto prefers USB, then wireless ADB, then the selected hotspot.";
        out.status=out.summary;
    }
    Phone verified(const Phone& p){
        require(!p.id.empty()&&call(L"-t "+p.id+L" get-state")==L"device",L"ADB connection lost. Refresh devices.");
        return p;
    }
    Phone connect(const wstring& endpoint){
        require(validAddress(endpoint),L"Enter a numeric IP address and port, such as 192.168.1.25:37111.");
        for(int attempt=0;attempt<3&&!cancel;++attempt){
            try{
                auto result=call(L"connect "+endpoint,6500);
                auto list=call(L"devices -l");
                for(auto& p:phones(list))if(p.serial==endpoint)return verified(p);
                if(list.find(endpoint+L"\tunauthorized")!=wstring::npos||result.find(L"authenticate")!=wstring::npos)break;
            }catch(const Stop&){if(cancel)throw;}
            Sleep(650);
        }
        throw Stop{L"Could not connect. Approve debugging, verify the port or pair in Wireless debugging first. For legacy hotspot ADB, enable port 5555 via an authorized USB connection."};
    }
    Phone resolve(){
        auto listing=call(L"devices -l");
        auto current=phones(listing);
        auto pick=[&](bool network)->Phone{
            Phone candidate;
            for(auto& p:current)if(p.wireless==network){
                require(candidate.id.empty(),L"Several devices are available. Select the intended phone first.");
                candidate=p;
            }
            return candidate;
        };
        if(!s.phone.id.empty()){
            auto it=std::find_if(current.begin(),current.end(),[&](auto& p){return p.id==s.phone.id&&p.serial==s.phone.serial;});
            require(it!=current.end(),L"The selected device changed. Refresh and select it again.");
            require(s.mode!=1||!it->wireless,L"Select a USB device or Automatic selection.");
            require(s.mode!=2||it->wireless,L"Select a wireless device or Automatic selection.");
            if(s.mode!=3)return verified(*it);
            require(it->wireless,L"Choose Automatic selection or a connected hotspot address in Hotspot mode.");
        }
        auto address=s.endpoint;
        if(s.mode==1||(s.mode==0&&address.empty())){
            auto usb=pick(false);if(!usb.id.empty())return verified(usb);
            if(s.mode==1)throw Stop{L"Connect the USB data cable and approve debugging on the phone."};
        }
        if(s.mode!=3){
            if(!address.empty())return connect(address);
            auto wireless=pick(true);if(!wireless.id.empty())return verified(wireless);
            if(listing.find(L"unauthorized")!=wstring::npos)throw Stop{L"Unlock the phone and approve ADB before connecting."};
            if(out.addresses.size()==1){
                try{return connect(out.addresses.front());}
                catch(const Stop&){if(cancel||s.mode==2||s.profile.empty())throw;}
            }
            if(s.mode==2||out.addresses.size()>1)throw Stop{L"Enter the phone’s Wireless debugging IP address and port or choose an address from the list."};
        }
        require(!s.profile.empty(),L"Choose a saved Wi-Fi profile for Hotspot mode. You can also specify a wireless address or connect by USB.");
        Wifi wifi;
        auto gateway=wifi.join(s.profile,s.request,cancel);
        auto prefix=gateway+L":";
        if(!s.phone.id.empty()){
            require(s.phone.serial.find(prefix)==0,L"The selected device does not match the hotspot gateway.");
            return verified(s.phone);
        }
        if(address.empty()){
            for(const auto& entry:out.addresses)if(entry.find(prefix)==0){address=entry;break;}
            if(address.empty())address=prefix+L"5555";
        }
        require(address.find(prefix)==0,L"Wireless address differs from the hotspot gateway. Clear the address to detect it.");
        return connect(address);
    }
    // Compare the selected transport with the saved phone network, not a
    // USB device or a different wireless phone. The GUI and DLL share this path.
    bool onHotspot(const Phone& p){
        if(!p.wireless||!validAddress(p.serial))return false;
        auto choice=read(L"Hotspot choice");
        bool pinned=choice.find(L"profile:")==0;
        auto profile=pinned?choice.substr(8):read(L"WiFi");
        Wifi wifi;
        for(auto id:wifi.adapters){
            wstring ssid;
            auto current=wifi.connected(id,&ssid);
            if(current.empty()||(current!=profile&&(pinned||ssid.empty()||ssid!=read(L"Phone SSID"))))continue;
            auto gateway=wifi.gateway(id,current);
            if(!gateway.empty()&&p.serial.find(gateway+L":")==0)return true;
        }
        return false;
    }
    void change(int action){
        auto p=verified(s.phone);
        bool stop=(action==M_DROP||action==M_USB)&&onHotspot(p);
        if(action==M_DROP){
            require(p.wireless&&validAddress(p.serial),L"Select an IP-based wireless connection to disconnect.");
            auto answer=call(L"disconnect "+p.serial);
            require(answer.find(L"disconnected")!=wstring::npos,L"ADB did not confirm the disconnection.");
        }else{
            require(action==M_TCP?!p.wireless:(p.wireless&&p.serial.size()>5&&p.serial.substr(p.serial.size()-5)==L":5555"),
                    L"Use an authorized USB connection to enable port 5555. Select the port 5555 connection to stop it.");
            auto answer=call(L"-t "+p.id+(action==M_TCP?L" tcpip 5555":L" usb"));
            require(answer.find(L"restarting")!=wstring::npos,L"ADB did not confirm the mode change.");
        }
        if(stop)recovery::pause(true);
        Sleep(800);
        scan();
        out.status=action==M_DROP?L"Disconnected this PC. Debugging is still enabled on the phone.":
            action==M_USB?L"ADB requested USB mode. Android Wireless debugging is a separate setting.":
            L"ADB requested TCP mode on port 5555. Switch to Wireless or Hotspot and connect.";
    }
    Size geometry(const Phone& p){
        if(!(s.fit||s.trim||s.top||s.bottom))return {};
        auto dev=L"-t "+p.id;
        auto sizes=call(dev+L" shell wm size");
        int width=0,height=0;
        auto colon=sizes.rfind(L':');
        require(colon!=wstring::npos&&swscanf_s(sizes.c_str()+colon+1,L" %dx%d",&width,&height)==2&&width>0&&height>0&&width<32768&&height<32768,
                L"Could not read the phone’s display size.");
        Size size{width,height,L""};
        if(s.trim){
            auto sample=[&](){return measure(raw(dev+L" exec-out screencap -p",22000));};
            auto prev=sample();
            for(int i=0;i<3&&!cancel;++i){
                Sleep(400);auto next=sample();
                auto result=crop(prev,next,width,height);
                if(!result.crop.empty())return result;
                prev=next;
            }
            size.width=prev.w;size.height=prev.h;
            out.extra=L" No stable black bars found. Showing the full frame.";
        }else{
            if(s.top||s.bottom){
                size.height-=s.top+s.bottom;
                require(size.height>=16,L"Manual trim removes too much of the image.");
                size.crop=to_wstring(width)+L":"+to_wstring(size.height)+L":0:"+to_wstring(s.top);
            }
            auto lines=call(dev+L" shell dumpsys window displays | grep DisplayFrames");
            auto pos=lines.find(L" r=");
            if(pos!=wstring::npos&&(_wtoi(lines.c_str()+pos+3)%2))std::swap(size.width,size.height);
        }
        return size;
    }
    void launch(const Phone& p,MirrorTable& table,MirrorRecord previous={}){
        bool recheck=previous.pid!=0;
        require(p.serial.size()<256,L"ADB serial is too long.");
        if(!recheck&&table.find(p).pid){
            out.status=L"Already mirroring this device. Existing settings are unchanged. No new recording started.";
            return;
        }
        auto exe=scrcpy();
        auto environment=childEnvironment(adb);
        auto picture=geometry(p);
        auto cmd=L"\""+exe+L"\" --serial \""+p.serial+L"\""+argsFor(s,picture);
        require(!cancel,L"Canceled.");
        if(recheck)previous.close();
        if(!s.record.empty()){
            require(s.record.size()>4&&!PathIsRelativeW(s.record.c_str())&&s.record.find(L'"')==wstring::npos&&
                (same(s.record.substr(s.record.size()-4),L".mp4")||same(s.record.substr(s.record.size()-4),L".mkv")),
                L"Choose a full recording path ending in .mp4 or .mkv.");
            Handle file;
            file.h=CreateFileW(s.record.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            require(file.h!=INVALID_HANDLE_VALUE,L"Choose an unused recording filename. Existing files are never overwritten.");
        }
        STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
        if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,FALSE,CREATE_NO_WINDOW|CREATE_UNICODE_ENVIRONMENT,environment.data(),
                exe.substr(0,exe.rfind(L'\\')).c_str(),&si,&pi)){
            if(!s.record.empty())DeleteFileW(s.record.c_str());
            throw Stop{L"Windows could not start scrcpy."};
        }
        CloseHandle(pi.hThread);
        Handle process;process.h=pi.hProcess;
        table.add(process.h,p,s);
        require(WaitForSingleObject(process.h,1100)==WAIT_TIMEOUT,L"scrcpy exited during startup. Check the phone and mirror options.");
        out.status=(recheck?L"Reopened the mirror on the existing ADB connection.":L"Mirror started on the existing ADB connection.")+out.extra;
    }
    Reply run(int action){
        try{
            if(action==M_KEYS){
                auto text=wide(runAdb(scrcpy(),L"--help",cancel));
                auto pos=text.find(L"Shortcuts:");
                out.help=pos==wstring::npos?text:text.substr(pos);
                out.success=true;out.status=L"Showing the installed scrcpy shortcuts.";return out;
            }
            if(action!=M_STOP)adb=adbPath();
            if(action==M_SCAN)scan();
            else if(action==M_GO){
                scan();
                out.target=resolve();
                if(recovery::paused()&&onHotspot(out.target))recovery::pause(false);
                out.status=L"Connected to "+out.target.label+L".";
                if(std::none_of(out.rows.begin(),out.rows.end(),[&](auto& row){return row.id==out.target.id;}))
                    out.rows.push_back(out.target);
                if(validAddress(out.target.serial))write(L"Last address",out.target.serial);
            }else if(action==M_START){
                out.target=verified(existing(phones(call(L"devices -l")),s.phone,s.endpoint));
                identify(out.target);
                MirrorLock lock;MirrorTable table;table.load();
                launch(out.target,table);
            }else if(action==M_STOP||action==M_RECHECK){
                MirrorLock lock;MirrorTable table;table.load();
                auto session=table.find(s.phone,s.mirrorModel);
                require(!s.expectedMirror||session.pid==s.expectedMirror,L"The selected mirror changed. Check the device and try again.");
                require(session.pid,L"No matching Bridge mirror is running.");
                if(action==M_STOP){
                    session.close();
                    out.status=L"Mirror stopped. The ADB connection is unchanged.";
                }else{
                    require(!session.recording(),L"Stop recording before rechecking the crop.");
                    s=session.settings();
                    out.target=verified(existing(phones(call(L"devices -l")),{},session.serial));
                    identify(out.target);
                    require(session.matches(out.target),L"The phone changed. Start a new mirror.");
                    launch(out.target,table,session);
                }
            }else change(action);
            out.success=true;
        }catch(const Stop& failure){out.status=failure.why;}
        catch(...){out.status=L"Operation failed. Refresh the devices and try again.";}
        return out;
    }
};

struct Panel {
    HWND h{};
    std::future<Reply> job;
    std::atomic<bool> cancel{false};
    bool busy=false,closing=false,profileInitialized=false;
    vector<Phone> rows;
    vector<wstring> notices;
    wstring last;
    Phone target;
    bool checked(int id)const{return IsDlgButtonChecked(h,id)==BST_CHECKED;}
    void flag(int id,bool value){CheckDlgButton(h,id,value?BST_CHECKED:BST_UNCHECKED);}
    void enable(int id,bool ok){EnableWindow(GetDlgItem(h,id),ok);}
    void text(int id,const wstring& s){SetDlgItemTextW(h,id,s.c_str());}
    wstring field(int id)const{
        wchar_t buf[2048]{};GetWindowTextW(GetDlgItem(h,id),buf,2048);return tidy(buf);
    }
    int index(int id)const{return (int)SendDlgItemMessage(h,id,CB_GETCURSEL,0,0);}
    void pick(int id,int i){SendDlgItemMessage(h,id,CB_SETCURSEL,i,0);}
    void add(int id,const wstring& value){SendDlgItemMessage(h,id,CB_ADDSTRING,0,(LPARAM)value.c_str());}
    Phone selected()const{auto i=index(M_DEVICE);return i>0&&(size_t)i<=rows.size()?rows[i-1]:Phone{};}
    void status(const wstring& msg){last=msg;text(M_STATUS,msg);}
    DWORD displayedMirror=0;
    void syncMirror(){
        try{
            MirrorLock lock(0);if(!lock.owned)return;
            MirrorTable table;table.load();
            auto row=table.find(selected());
            displayedMirror=row.pid;
            enable(M_RECHECK,row.pid&&!row.recording());
            auto caption=row.pid?L"Stop mirror":L"Start mirror";
            if(field(M_START)!=caption)text(M_START,caption);
        }catch(...){enable(M_RECHECK,false);text(M_START,L"Start mirror");}
    }
    void refresh(){
        int mode=index(M_MODE);
        bool custom=!checked(M_FULL)&&!checked(M_FIT);
        for(int id=M_MODE;id<=M_KEYS;id++)enable(id,!busy);
        enable(M_START,!busy);enable(M_GO,!busy);enable(M_LOG,!busy);enable(M_PAIR,!busy);
        if(busy){enable(M_BRIDGE,false);return;}
        Phone p=selected();
        enable(M_DROP,p.wireless&&validAddress(p.serial));
        enable(M_TCP,!p.wireless&&!p.id.empty());
        enable(M_USB,p.wireless&&p.serial.size()>5&&p.serial.substr(p.serial.size()-5)==L":5555");
        enable(M_PROFILE,mode==0||mode==3);
        enable(M_BRIDGE,mode==0||mode==3);
        enable(M_ADDRESS,mode!=1&&p.id.empty());
        enable(M_WIDTH,custom);enable(M_HEIGHT,custom);
        enable(M_FIT,!checked(M_FULL));
        enable(M_BORDER,custom);
        enable(M_TOP,!checked(M_CROP));enable(M_BOTTOM,!checked(M_CROP));
        syncMirror();
    }
    int number(int id){
        auto value=field(id);if(value.empty())return 0;
        require(value.size()<=5&&value.find_first_not_of(L"0123456789")==wstring::npos&&_wtoi(value.c_str())<=16384,L"Use a value from 0 through 16384 or leave the field empty.");
        return _wtoi(value.c_str());
    }
    void remember(){
        for(auto id:{M_AUDIO,M_VIEW,M_DARK,M_FIT,M_CROP,M_FULL,M_BORDER,M_PRIVACY,M_BRIDGE})
            write(to_wstring(id),checked(id)?L"1":L"0");
        for(int id=M_MAX;id<=M_BOTTOM;++id)write(to_wstring(id),field(id));
        write(L"Mode",to_wstring(index(M_MODE)));write(L"Rotation",to_wstring(index(M_ANGLE)));
        if(index(M_PROFILE)>=0){
            write(L"WiFi",index(M_PROFILE)>0?field(M_PROFILE):L"");
            write(L"Profile selected",index(M_PROFILE)>0?L"yes":L"none");
        }
    }
    void init(){
        for(auto m:{L"Auto",L"USB",L"Wireless",L"Hotspot"})add(M_MODE,m);
        for(auto angle:{L"0°",L"90°",L"180°",L"270°"})add(M_ANGLE,angle);
        pick(M_MODE,std::clamp(_wtoi(read(L"Mode").c_str()),0,3));
        pick(M_ANGLE,std::clamp(_wtoi(read(L"Rotation").c_str()),0,3));
        for(int i=M_MAX;i<=M_BOTTOM;++i){SendDlgItemMessage(h,i,EM_SETLIMITTEXT,5,0);text(i,read(to_wstring(i)));}
        for(auto id:{M_AUDIO,M_VIEW,M_DARK,M_FIT,M_CROP,M_FULL,M_BORDER,M_PRIVACY,M_BRIDGE}){
            auto option=read(to_wstring(id));
            flag(id,option.empty()?id==M_PRIVACY:option==L"1");
        }
        flag(M_PRIVACY,true);
        SendDlgItemMessage(h,M_TITLE,WM_SETFONT,(WPARAM)heading,0);
        BOOL value=dark;DwmSetWindowAttribute(h,20,&value,sizeof value);
        SendDlgItemMessage(h,M_ADDRESS,CB_LIMITTEXT,100,0);
        SendDlgItemMessage(h,M_RECORD,EM_SETLIMITTEXT,2047,0);
        begin(M_SCAN);
    }
    void begin(int action){
        if(busy)return;
        Settings s;s.mode=index(M_MODE);s.phone=selected();
        if(action==M_STOP||action==M_RECHECK)s.expectedMirror=displayedMirror;
        if(action==M_GO){
            s.profile=index(M_PROFILE)>0?field(M_PROFILE):L"";
            if(s.phone.id.empty()&&s.mode!=1)s.endpoint=field(M_ADDRESS);
            require(s.endpoint.empty()||validAddress(s.endpoint),L"Enter an IP address and port or clear the address for automatic selection.");
            s.request=checked(M_BRIDGE);
            remember();
        }
        if(action==M_START){
            if(s.phone.id.empty()&&s.mode!=1)s.endpoint=field(M_ADDRESS);
            s.angle=90*index(M_ANGLE);s.audio=checked(M_AUDIO);s.view=checked(M_VIEW);s.darkScreen=checked(M_DARK);
            s.trim=checked(M_CROP);s.full=checked(M_FULL);s.fit=checked(M_FIT)&&!s.full;s.borderless=checked(M_BORDER)&&!s.full;
            s.limit=number(M_MAX);s.fps=number(M_FPS);s.record=field(M_RECORD);
            if(!s.fit&&!s.full){s.width=number(M_WIDTH);s.height=number(M_HEIGHT);}
            if(!s.trim){s.top=number(M_TOP);s.bottom=number(M_BOTTOM);}
            require(!s.view||!s.darkScreen,L"Screen off requires control. Clear View only or Phone screen off.");
            remember();
        }
        if(action==M_DROP||action==M_USB||action==M_TCP){
            require(!s.phone.id.empty(),L"Choose a device first.");
            wstring question=action==M_DROP?L"Disconnect this PC from this wireless ADB session? Debugging stays enabled. ADB may rediscover paired devices.":
                action==M_USB?L"Stop the port 5555 listener and switch to USB? You may need the cable to reconnect. This does not disable Android Wireless debugging.":
                L"Enable legacy ADB on port 5555 through the authorized USB connection? Only use this on a trusted private network. Use Stop port 5555 when finished.";
            question+=L"\n\n"+s.phone.label;
            if(MessageBoxW(h,question.c_str(),L"Confirm ADB change",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
        }
        task=action;started=GetTickCount64();busy=true;cancel=false;refresh();
        status(action==M_START?L"Starting scrcpy on an existing ADB connection…":action==M_STOP?L"Closing the mirror…":action==M_SCAN?L"Reading ADB devices, addresses and saved Wi-Fi profiles…":action==M_RECHECK?L"Checking video borders without reconnecting ADB…":L"Working… Check the phone if Android requests authorization.");
        job=std::async(std::launch::async,[this,s,action]{return Operation{s,cancel,{}, {}}.run(action);});
    }
    void saveFile(bool log){
        wchar_t path[2048]{};
        OPENFILENAMEW of{};of.lStructSize=sizeof of;of.hwndOwner=h;of.lpstrFile=path;of.nMaxFile=2048;
        of.lpstrFilter=log?L"Diagnostic log (*.log)\0*.log\0":L"MP4 video\0*.mp4\0Matroska video\0*.mkv\0";
        of.lpstrDefExt=log?L"log":L"mp4";of.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
        if(!GetSaveFileNameW(&of))return;
        if(!log){text(M_RECORD,path);return;}
        wstring content=L"Hacksoft Android Bridge - native ADB session\r\n";
        for(auto& event:notices)content+=event+L"\r\n";
        if(!checked(M_PRIVACY)){
            content+=L"Status: "+last+L"\r\nWi-Fi profile: "+field(M_PROFILE)+L"\r\n";
            for(auto& row:rows)content+=row.label+L"\r\n";
        }
        Handle logFile;
        logFile.h=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        DWORD written=0;
        content.insert(0,1,0xfeff);
        require(logFile.h!=INVALID_HANDLE_VALUE&&WriteFile(logFile.h,content.data(),(DWORD)content.size()*2,&written,nullptr)&&written==content.size()*2,L"Choose an unused filename in a writable folder.");
        status(L"Saved the diagnostic log.");
    }
    void done(){
        if(!busy){
            syncMirror();
            if(closing){EndDialog(h,0);return;}
            return;
        }
        if(job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        auto r=job.get();busy=false;
        if(closing){EndDialog(h,0);return;}
        if(r.scanned){
            auto previous=(task==M_GO&&r.success)?r.target:selected();auto address=field(M_ADDRESS);
            auto saved=index(M_PROFILE)>=0?(index(M_PROFILE)>0?field(M_PROFILE):L""):read(L"WiFi");
            for(int id:{M_DEVICE,M_ADDRESS,M_PROFILE})SendDlgItemMessage(h,id,CB_RESETCONTENT,0,0);
            add(M_DEVICE,L"Automatic selection");
            rows=std::move(r.rows);int choice=0;
            for(size_t i=0;i<rows.size();++i){
                add(M_DEVICE,rows[i].label);
                if(rows[i].id==previous.id)choice=(int)i+1;
            }
            pick(M_DEVICE,choice);
            auto prior=read(L"Last address");
            if(!prior.empty()&&std::find(r.addresses.begin(),r.addresses.end(),prior)==r.addresses.end())r.addresses.push_back(prior);
            for(auto& addr:r.addresses)add(M_ADDRESS,addr);
            text(M_ADDRESS,address);
            if(saved.empty()&&!profileInitialized&&read(L"Profile selected")!=L"none")saved=r.detectedProfile;
            profileInitialized=true;
            add(M_PROFILE,L"No saved profile selected");
            int profile=0;
            for(auto& name:r.profiles){
                auto idx=(int)SendDlgItemMessage(h,M_PROFILE,CB_ADDSTRING,0,(LPARAM)name.c_str());
                if(name==saved)profile=idx;
            }
            pick(M_PROFILE,profile);
        }
        const wchar_t* actionName=task==M_START?L"Start mirror":task==M_STOP?L"Stop mirror":task==M_GO?L"Connect":task==M_RECHECK?L"Recheck crop":
            task==M_SCAN?L"Refresh":task==M_DROP?L"Disconnect":task==M_USB?L"Stop port 5555":
            task==M_TCP?L"Enable port 5555":L"Shortcuts";
        notices.push_back(wstring(actionName)+L" / "+field(M_MODE)+L" / "+
            to_wstring(GetTickCount64()-started)+L" ms / "+to_wstring(rows.size())+L" devices / "+(r.success?L"OK":L"failed"));
        status(r.status);refresh();
        if(!r.help.empty()){
            auto& help=r.help;
            if(help.find(L"\r\n")==wstring::npos)for(size_t i=0;(i=help.find(L'\n',i))!=wstring::npos;i+=2)help.insert(i,L"\r");
            androidTools::Review{L"Keyboard and mouse controls from the installed scrcpy version",help,true,L"scrcpy shortcuts"}.show(h);
        }
    }
    ULONGLONG started=0;
    int task=0;
    void action(int id){
        if(id==IDCANCEL){
            if(busy){closing=true;cancel=true;status(L"Canceling…");}
            else {remember();EndDialog(h,0);}
            return;
        }
        if(busy)return;
        switch(id){
        case M_START:begin(field(M_START)==L"Stop mirror"?M_STOP:M_START);break;
        case M_SCAN:case M_GO:case M_KEYS:case M_RECHECK:case M_DROP:case M_USB:case M_TCP:
            begin(id);break;
        case M_LOG:case M_BROWSE:saveFile(id==M_LOG);break;
        case M_DARK:if(checked(id))flag(M_VIEW,false);break;
        case M_VIEW:if(checked(id))flag(M_DARK,false);break;
        case M_MODE:pick(M_DEVICE,0);break;
        case M_PAIR:
            if(pairing::open(h)){
                pick(M_DEVICE,0);pick(M_MODE,2);text(M_ADDRESS,L"");begin(M_SCAN);
            }
            break;
        }
        if(!busy)refresh();
    }
    ~Panel(){cancel=true;if(job.valid())job.wait();}
};
INT_PTR CALLBACK mirrorDialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto panel=(Panel*)GetWindowLongPtr(h,DWLP_USER);
    try{
        if(msg==WM_INITDIALOG){
            panel=(Panel*)l;SetWindowLongPtr(h,DWLP_USER,l);panel->h=h;
            SetTimer(h,1,130,nullptr);panel->init();desktop::attach(h);return TRUE;
        }
        if(!panel)return FALSE;
        if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
        if(msg==WM_CTLCOLORSTATIC){
            auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,dark?RGB(234,243,251):RGB(17,45,63));return (INT_PTR)background;
        }
        if(msg==WM_TIMER){panel->done();return TRUE;}
        if(msg==WM_CLOSE){panel->action(IDCANCEL);return TRUE;}
        if(msg==WM_COMMAND&&(HIWORD(w)==BN_CLICKED||HIWORD(w)==CBN_SELCHANGE)){
            panel->action(LOWORD(w));return TRUE;
        }
    }catch(const Stop& error){if(panel)panel->status(error.why);}
    return FALSE;
}
void open(HWND owner){
    Panel panel;
    DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_MIRROR),owner,mirrorDialog,(LPARAM)&panel);
}
} // namespace mirror
