#pragma once
// Stable Windows x64 C ABI. All text is UTF-16. Output pointers are borrowed
// for the duration of one synchronous callback. No CRT objects cross the ABI.
namespace native {
using namespace mirror;
using Emit=void (WINAPI*)(const wchar_t*,const wchar_t*,const wchar_t*,const wchar_t*);
enum class Action { Devices, Profiles, Hotspot, Connect, Start, Stop, Recheck, Disconnect, Shortcuts, Tools, InstallAdb, InstallScrcpy, Mirrors, Phones, PairCode, RegisterPhone, Recovery, SetRecovery, UsbOn, UsbOff };
struct Options {
    int mode,flags,angle,limit,fps,width,height,top,bottom;
    const wchar_t *serial,*model,*endpoint,*profile,*record;
};
Phone selectPhone(const vector<Phone>& rows,const wstring& serial,const wstring& model){
    require(serial.empty()||model.empty(),L"Specify either DeviceSerial or DeviceModel.");
    if(serial.empty()&&model.empty())return {};
    Phone selected;
    for(auto& row:rows){
        if(!serial.empty()?serial!=row.serial:_wcsicmp(model.c_str(),row.model().c_str())!=0)continue;
        require(selected.id.empty(),L"Multiple connections match that model. Select a DeviceSerial.");
        selected=row;
    }
    require(!selected.id.empty(),L"The selected phone is unavailable. Check ADB and approve debugging on that phone.");
    return selected;
}
void emitPhone(Emit emit,const Phone& p,const wstring& status){
    emit(p.serial.c_str(),p.model().c_str(),p.wireless?L"Wireless":L"USB",status.c_str());
}
void run(Action action,const Options& o,Emit emit){
    std::atomic<bool> cancel{false};
    if(action==Action::Recovery||action==Action::SetRecovery){
        auto settings=recovery::Options::load();
        if(action==Action::SetRecovery){
            if(o.flags&8)settings.wifi=(o.flags&1)!=0;
            if(o.flags&16)settings.adb=(o.flags&2)!=0;
            if(o.flags&32)settings.away=(o.flags&4)!=0;
            require(!(o.flags&32)||!settings.away||settings.wifi,L"Enable RestoreHotspot before enabling RestartIfAway.");
            require(!connectivity::manualOnly()||(!settings.wifi&&!settings.adb),L"Select a saved hotspot or Automatic in Wi-Fi settings first.");
            settings.save();
            settings=recovery::Options::load();
        }
        emit(settings.wifi?L"1":L"0",settings.adb?L"1":L"0",settings.away?L"1":L"0",recovery::paused()?L"1":L"0");
        return;
    }
    if(action==Action::UsbOn||action==Action::UsbOff){
        auto result=usbTether::run({L"",o.serial,L""},action==Action::UsbOn,cancel);
        emit(result.target.serial.c_str(),result.target.model.c_str(),result.gateway.c_str(),result.message.c_str());
        return;
    }
    if(action==Action::Profiles){
        Wifi wifi;std::set<wstring> names;
        for(auto& p:wifi.profiles)if(names.insert(p.second).second)emit(p.second.c_str(),L"",L"",L"");
        return;
    }
    if(action==Action::Mirrors){
        MirrorLock lock;MirrorTable table;table.load();
        for(auto& row:table.rows)emit(row.serial,row.model,std::to_wstring(row.pid).c_str(),row.recording()?L"Recording":L"Mirroring");
        return;
    }
    if(action==Action::Tools||action==Action::InstallAdb||action==Action::InstallScrcpy){
        std::atomic<DWORD> received{0};
        if(action==Action::InstallAdb)installer::installPlatformTools(cancel,received);
        if(action==Action::InstallScrcpy){
            auto file=installer::installScreen(managedRoot(),cancel,received);
            require(write(scrcpyKey,file),L"Cannot select the installed scrcpy executable.");
        }
        if(action!=Action::InstallScrcpy){
            auto path=managedAdb();if(path.empty())path=sdkAdb();
            emit(L"adb",path.c_str(),L"Install-ADBPlatformTools",path.empty()?L"Missing":L"Ready");
        }
        if(action!=Action::InstallAdb){
            auto path=read(scrcpyKey);if(path.empty())path=automaticScrcpy();
            emit(L"scrcpy",path.c_str(),L"Install-Scrcpy",validScrcpy(path)?L"Ready":L"Missing");
        }
        return;
    }
    if(action==Action::Phones){
        for(auto& p:paired())emit(p.szName,standalone::address(p.Address.ullLong).c_str(),L"Bluetooth",
            standalone::saved()==p.Address.ullLong?L"Registered":L"Paired");
        return;
    }
    if(action==Action::PairCode||action==Action::RegisterPhone){
        auto p=standalone::device(o.serial);
        require(!bridgeWindow(),L"Exit the running desktop app before changing its phone pairing.");
        if(action==Action::PairCode){
            Key key;key.Open(true);
            emit(key.Code().c_str(),L"",L"",L"");
        }else{
            standalone::connect(p.Address.ullLong,true);
            emit(p.szName,o.serial,L"Bluetooth",L"Registered");
        }
        return;
    }
    Settings s;
    if(!*o.profile&&(action==Action::Hotspot||(action==Action::Connect&&(o.mode==0||o.mode==3))))
        s=connectivity::quickSettings(true,false);
    if(*o.profile)s.profile=o.profile;
    if(action==Action::Hotspot){
        require(!s.profile.empty(),L"Choose a saved Wi-Fi profile with -HotspotProfile or in Bridge Settings.");
        Wifi wifi;
        auto address=wifi.join(s.profile,!(o.flags&256),cancel);
        connectivity::rememberJoined(s.profile);
        emit(s.profile.c_str(),address.c_str(),L"Wi-Fi",L"Connected");
        return;
    }
    if(action==Action::Devices){
        auto list=wide(runAdb(adbPath(),L"devices -l",cancel));
        for(auto& p:phones(list))emitPhone(emit,p,L"Authorized");
        if(list.find(L"unauthorized")!=wstring::npos)emit(L"",L"",L"",L"Unlock the phone and approve ADB debugging.");
        return;
    }
    require(o.mode>=0&&o.mode<=3,L"Invalid connection mode.");
    s.mode=o.mode;s.endpoint=o.endpoint;
    require(s.endpoint.empty()||(!*o.model&&!*o.serial&&s.mode!=1&&validAddress(s.endpoint)),
        L"Use a numeric IP address and port without a device selector or USB mode.");
    if(o.flags&256)s.request=false;
    else if(s.mode==3||(o.flags&128)||(*o.profile&&read(std::to_wstring(M_BRIDGE))==L"1"))s.request=true;
    if(action==Action::Stop||action==Action::Recheck){
        require(!*o.model||!*o.serial,L"Select a serial or a model.");
        s.phone.serial=o.serial;s.mirrorModel=o.model;
    }else if(*o.model||*o.serial){
        auto list=wide(runAdb(adbPath(),L"devices -l",cancel));
        s.phone=selectPhone(phones(list),o.serial,o.model);
    }
    s.audio=o.flags&1;s.view=(o.flags&2)!=0;s.darkScreen=(o.flags&4)!=0;
    s.fit=(o.flags&8)!=0;s.trim=(o.flags&16)!=0;s.full=(o.flags&32)!=0;s.borderless=(o.flags&64)!=0;
    s.angle=o.angle;s.limit=o.limit;s.fps=o.fps;s.width=o.width;s.height=o.height;
    s.top=o.top;s.bottom=o.bottom;s.record=o.record;
    require(!(s.view&&s.darkScreen)&&!(s.trim&&(s.top||s.bottom))&&!(s.fit&&s.full),
        L"Use ViewOnly or ScreenOff, automatic or manual trim, and FitHeight or Fullscreen.");
    require((s.angle==0||s.angle==90||s.angle==180||s.angle==270)&&s.top>=0&&s.bottom>=0&&s.top<=32767&&s.bottom<=32767,
        L"Invalid rotation or crop.");
    if(action==Action::Disconnect)require(!s.phone.id.empty(),L"Select a wireless ADB device.");
    int task=action==Action::Connect?M_GO:action==Action::Start?M_START:action==Action::Stop?M_STOP:
        action==Action::Recheck?M_RECHECK:action==Action::Disconnect?M_DROP:action==Action::Shortcuts?M_KEYS:0;
    require(task!=0,L"Unknown Bridge action.");
    auto result=Operation{s,cancel,{},{}}.run(task);
    require(result.success,result.status);
    if(task==M_KEYS)emit(result.help.c_str(),L"",L"",L"");
    else if(!result.target.id.empty())emitPhone(emit,result.target,result.status);
    else emit(L"",L"",L"",result.status.c_str());
}
} // namespace native

extern "C" __declspec(dllexport) int WINAPI HB_InvokeV1(native::Action action,const native::Options* options,native::Emit emit) noexcept{
    if(!options||!emit||!options->serial||!options->model||!options->profile||!options->endpoint||!options->record)return 2;
    try{
        static std::mutex gate;
        std::lock_guard<std::mutex> guard(gate);
        WSADATA data{};
        setup::require(!WSAStartup(MAKEWORD(2,2),&data),L"Windows networking is unavailable.");
        struct Cleanup{~Cleanup(){WSACleanup();}} cleanup;
        setup::require(preferences::initialize(),L"Could not move settings. Check access to HKCU\\Software\\Hacksoft.");
        native::run(action,*options,emit);return 0;
    }catch(const setup::Stop& e){emit(L"",L"",L"",e.why.c_str());}
    catch(...){emit(L"",L"",L"",L"The native Bridge operation failed.");}
    return 1;
}
