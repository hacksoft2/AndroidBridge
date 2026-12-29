#pragma once
// The only phone installation path in the welcome wizard is authorized USB.
// Re-check the same serial number and transport before changing the device.
namespace onboarding {
using namespace toolsUi;
using Operation=std::function<wstring(const wstring&)>;

struct UsbDevice{wstring serial,id,label;};
vector<UsbDevice> usbDevices(const wstring& listing,const Operation& query){
    vector<UsbDevice> found;
    wstring single;
    bool checkedSingle=false;
    for(const auto& device:mirror::phones(listing)){
        if(device.wireless)continue;
        if(!checkedSingle){
            single=query(L"-d get-serialno");
            checkedSingle=true;
        }
        if(single!=device.serial&&query(L"-t "+device.id+L" get-devpath").find(L"usb:")!=0)continue;
        found.push_back({device.serial,device.id,device.label});
    }
    return found;
}
void checkTarget(const UsbDevice& chosen,const Operation& query){
    auto list=usbDevices(query(L"devices -l"),query);
    require(std::any_of(list.begin(),list.end(),[&](const auto& row){
        return chosen.id==row.id&&chosen.serial==row.serial;
    }),L"The selected USB device changed. Refresh USB and select your phone again.");
    auto prefix=L"-t "+chosen.id+L" ";
    require(query(prefix+L"get-state")==L"device",L"Approve USB debugging on the selected phone and refresh.");
    require(query(prefix+L"shell am get-current-user")==L"0",L"Switch the phone to its primary Android user and try again.");
    auto api=query(prefix+L"shell getprop ro.build.version.sdk");
    require(!api.empty()&&api.find_first_not_of(L"0123456789")==wstring::npos&&_wtoi(api.c_str())>=36,
            L"This phone needs Android 16 or later for Hacksoft Android Bridge 1.2.0. You can still use the Windows ADB tools.");
    auto abi=L","+query(prefix+L"shell getprop ro.product.cpu.abilist")+L",";
    require(abi.find(L",arm64-v8a,")!=wstring::npos,L"This Android build requires ARM64 support. You can still use the Windows ADB tools.");
}
HRSRC resource(){return FindResourceW(nullptr,MAKEINTRESOURCEW(PHONE_PACKAGE),RT_RCDATA);}
struct TemporaryApk{
    wstring path;
    Handle file;
    void create(){
        auto res=resource();
        require(res!=nullptr,L"This build has no embedded APK. Use the Windows installer that includes the Android app.");
        auto length=SizeofResource(nullptr,res);
        auto data=LockResource(LoadResource(nullptr,res));
        require(data&&length>0,L"Cannot read the bundled Android app.");
        wchar_t folder[MAX_PATH+1]{};
        auto n=GetTempPathW(MAX_PATH+1,folder);
        require(n>0&&n<MAX_PATH,L"Cannot find the temporary folder.");
        auto dest=wstring(folder)+L"HacksoftBridge-"+guid()+L".apk";
        file.h=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
        require(file.h!=INVALID_HANDLE_VALUE,L"Cannot create the temporary APK.");
        path=dest;
        DWORD count=0;
        require(WriteFile(file.h,data,length,&count,nullptr)&&count==length,L"Cannot write the temporary APK.");
        file.close();
    }
    ~TemporaryApk(){file.close();if(!path.empty())DeleteFileW(path.c_str());}
};
wstring install(const UsbDevice& target,const wstring& file,const Operation& query){
    checkTarget(target,query);
    auto prefix=L"-t "+target.id+L" ";
    auto result=query(prefix+L"install -r --user 0 \""+file+L"\"");
    if(result.find(L"INSTALL_FAILED_UPDATE_INCOMPATIBLE")!=wstring::npos)
        throw Stop{L"The installed app uses a different signature. Setup left it in place. Use an APK signed by its original publisher."};
    if(result.find(L"INSTALL_FAILED_VERSION_DOWNGRADE")!=wstring::npos)
        throw Stop{L"The phone already has a newer version. Setup left it in place."};
    require(androidTools::lastLine(result)==L"Success",
        L"Android did not confirm installation. Check the phone for an approval prompt and verify that USB installation is allowed.");
    const wstring manual=L"Installed. Open Hacksoft Android Bridge on your phone and allow Nearby devices and notifications. Then pair the PC in the app.";
    try{
        auto response=query(prefix+L"shell am start --user 0 -n ca.hacksoft.bridge/.MainActivity");
        if(response.find(L"Starting:")!=wstring::npos&&response.find(L"Error")==wstring::npos)
            return L"Installed. On your phone, allow Nearby devices and notifications. Select Pair a computer and compare the codes on both screens.";
    }catch(const Stop&){}
    return manual;
}
struct PhoneSetup:Panel{
    vector<UsbDevice> rows,incoming;
    bool installing=false,installed=false,unauthorized=false;
    ULONGLONG retry=0;
    void init()override{
        SendDlgItemMessage(h,P_TITLE,WM_SETFONT,(WPARAM)heading,0);
        scan();
    }
    void controls(){
        bool idle=!job.valid();
        enable(P_TOOLS,idle);enable(P_DEVICES,idle);enable(P_REFRESH,idle);
        enable(P_INSTALL,idle&&!installed&&index(P_DEVICES)>=0&&resource());
        enable(P_DONE,!installing);
    }
    void scan(){
        retry=0;installed=false;
        if(!resource()){text(P_STATE,L"This Windows build does not contain the Android APK. Use a bundled installer.");controls();return;}
        if(sdkAdb().empty()&&managedAdb().empty()){
            text(P_STATE,L"Select ADB setup to install Google Platform-Tools. You can also finish now and return later from Settings.");
            controls();return;
        }
        text(P_STATE,L"Looking for authorized USB phones…");
        begin([this]{
            auto adb=adbPath();
            auto listing=wide(runAdb(adb,L"devices -l",cancel,9000));
            unauthorized=listing.find(L"unauthorized")!=wstring::npos;
            incoming=usbDevices(listing,[&](const auto& args){
                return tidy(wide(runAdb(adb,args,cancel,7000,true)));
            });
        });
        controls();
    }
    void command(int id,int event)override{
        if(id==P_DONE){close();return;}
        if(id==P_DEVICES&&event==CBN_SELCHANGE){installed=false;controls();return;}
        if(id==P_TOOLS){installer::open(h);scan();return;}
        if(id==P_REFRESH){scan();return;}
        if(id!=P_INSTALL||index(P_DEVICES)<0||installed)return;
        auto target=rows.at(index(P_DEVICES));
        retry=0;installing=true;
        text(P_STATE,L"Checking compatibility and installing the signed APK. Keep the USB cable connected. Approve installation on the phone if asked.");
        begin([this,target]{
            auto adb=adbPath();
            TemporaryApk apk;apk.create();
            result=install(target,apk.path,[&](const auto& args){
                return tidy(wide(runAdb(adb,args,cancel,args.find(L" install ")!=wstring::npos?180000:12000,true)));
            });
            try{
                auto network=connectivity::phoneName(target.id,cancel);
                mirror::write(L"Phone SSID",network);
                result+=L" Saved the hotspot name for Wi-Fi.";
            }catch(const Stop&){}
        });
        controls();
    }
    wstring result;
    void finish(const wstring& error)override{
        if(installing){
            installing=false;installed=error.empty();
            text(P_STATE,installed?result:error);
        }else{
            SendDlgItemMessage(h,P_DEVICES,CB_RESETCONTENT,0,0);
            rows.clear();
            if(!error.empty())text(P_STATE,error);
            else{
                rows=std::move(incoming);
                for(const auto& row:rows)add(P_DEVICES,row.label);
                if(rows.size()==1)pick(P_DEVICES,0);
                if(rows.empty()){
                    text(P_STATE,unauthorized?L"Unlock the phone and approve USB debugging. Setup will check again automatically.":
                        L"Waiting for a USB phone. Wireless connections are excluded. You can finish now and run setup later from Settings.");
                    retry=GetTickCount64()+3500;
                }else text(P_STATE,rows.size()>1?L"Choose the USB phone that should receive the app. Disconnect other phones if yours is missing.":
                    L"Ready. Install and open will install or update the Android app for the primary phone user. No changes are made if you select Finish.");
            }
        }
        controls();
    }
    void poll()override{
        if(!job.valid()&&retry&&GetTickCount64()>=retry&&IsWindowEnabled(h))scan();
    }
    void close()override{
        if(installing){text(P_STATE,L"Wait for Android to finish the installation before closing setup.");return;}
        retry=0;Panel::close();
    }
};
struct Welcome:Panel{
    installer::ScreenChoice screen;
    bool next=false;
    void init()override{
        screen.load(h);
        SendDlgItemMessage(h,W_TITLE,WM_SETFONT,(WPARAM)heading,0);
        startup::load(h,W_STARTUP,!connectivity::manualOnly());
    }
    void command(int id,int event)override{
        if(event!=BN_CLICKED)return;
        if(screen.handle(h,id,event))return;
        if(id==W_STARTUP||id==START_HOTSPOT){startup::update(h,W_STARTUP,!connectivity::manualOnly());return;}
        if(id==W_LATER){close();return;}
        if(id!=W_NEXT&&id!=W_FINISH)return;
        screen.save();startup::commit(h,W_STARTUP,!connectivity::manualOnly());
        require(RegSetKeyValueW(HKEY_CURRENT_USER,store,L"WelcomeComplete",REG_DWORD,&completed,sizeof(completed))==ERROR_SUCCESS,
            L"Could not save setup progress for this Windows account.");
        next=id==W_NEXT;EndDialog(h,1);
    }
    DWORD completed=1;
    void finish(const wstring& error)override{
        if(!error.empty())MessageBoxW(h,error.c_str(),L"Hacksoft Android Bridge setup",MB_OK|MB_ICONWARNING);
    }
};
void open(HWND owner){
    Welcome welcome;welcome.show(owner,IDD_WELCOME);
    if(welcome.next){PhoneSetup page;page.show(owner,IDD_PHONE);}
}
} // namespace onboarding
