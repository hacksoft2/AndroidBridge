// Android setup and package checks. All device interactions here are simulated.
#pragma once
#include <initializer_list>
namespace testTools {
inline void expect(bool result,int line){
    if(!result){fprintf(stderr,"Setup assertion failed at line %d\n",line);throw std::runtime_error("Assertion");}
}
#define check(condition) expect((condition),__LINE__)
using namespace setup;
using namespace androidTools;
string xml(std::initializer_list<std::pair<string,string>> entries){
    string result="<hierarchy>";
    for(const auto& [id,text]:entries)
        result+="<node package=\"com.samsung.android.app.routines\" resource-id=\"com.samsung.android.app.routines:id/"+id+
            "\" text=\""+text+"\" enabled=\"true\" bounds=\"[10,20][110,220]\"/>";
    return result+"</hierarchy>";
}
void setupWizardTests(){
    // Simulate a USB phone next to wireless, emulated and unauthorized transports.
    wstring listing=L"usb-test device model:Demo_USB transport_id:7\n"
        L"192.0.2.2:5555 device model:Wireless transport_id:8\n"
        L"adb-wireless._adb-tls-connect._tcp device transport_id:10\n"
        L"emulator-5554 device transport_id:3\npending unauthorized transport_id:5\n";
    wstring platform=L"36",abi=L"armeabi-v7a,arm64-v8a",user=L"0",serial=L"usb-test",answer=L"Success";
    int installs=0,launches=0;
    auto query=[&](const wstring& arg)->wstring{
        if(arg==L"devices -l")return listing;
        if(arg==L"-d get-serialno")return serial;
        if(arg==L"-t 7 get-devpath")return L"unknown";
        if(arg==L"-t 7 get-state")return L"device";
        if(arg==L"-t 7 shell am get-current-user")return user;
        if(arg==L"-t 7 shell getprop ro.build.version.sdk")return platform;
        if(arg==L"-t 7 shell getprop ro.product.cpu.abilist")return abi;
        if(arg==L"-t 7 install -r --user 0 \"demo.apk\""){++installs;return answer;}
        if(arg==L"-t 7 shell am start --user 0 -n ca.hacksoft.bridge/.MainActivity"){++launches;return L"Starting: Intent";}
        throw std::runtime_error("unexpected setup command");
    };
    auto usb=onboarding::usbDevices(listing,query);
    check(usb.size()==1&&usb[0].id==L"7"&&usb[0].serial==serial);
    auto reject=[&](const onboarding::UsbDevice& chosen){
        bool refused=false;
        try{onboarding::install(chosen,L"demo.apk",query);}catch(const Stop&){refused=true;}
        check(refused);
    };
    auto changed=usb[0];changed.id=L"8";reject(changed);
    serial=L"other";reject(usb[0]);serial=L"usb-test";
    platform=L"35";reject(usb[0]);platform=L"36";
    abi=L"x86_64";reject(usb[0]);abi=L"arm64-v8a";
    user=L"10";reject(usb[0]);user=L"0";
    check(installs==0&&launches==0);
    answer=L"Failure [INSTALL_FAILED_UPDATE_INCOMPATIBLE]";reject(usb[0]);
    answer=L"Failure [INSTALL_FAILED_VERSION_DOWNGRADE]";reject(usb[0]);
    check(installs==2&&launches==0);
    answer=L"Performing Streamed Install\nSuccess";
    auto done=onboarding::install(usb[0],L"demo.apk",query);
    check(installs==3&&launches==1&&done.find(L"Installed.")==0);
    auto testKey=L"Software\\Hacksoft\\Test-"+toolsUi::guid();
    auto path=L"C:\\Test Folder\\HacksoftBridge.exe";
    try{
        startup::configure(true,path,testKey.c_str());
        check(startup::registered(testKey.c_str())==L"\"C:\\Test Folder\\HacksoftBridge.exe\" --tray");
        using startup::Restore;
        check(startup::preference(startup::registered(testKey.c_str()))==Restore::None);
        for(auto action:{Restore::Wifi,Restore::Adb}){
            startup::configure(true,path,testKey.c_str(),action);
            auto entry=startup::registered(testKey.c_str());
            check(entry==startup::command(path,action)&&startup::preference(entry)==action);
        }
        check(startup::parse(L"--tray --adb")==Restore::None);
        check(startup::parse(L"--setup")==Restore::None);
        startup::SignIn once{Restore::Adb,120000};
        check(once.take(3000,true)==Restore::Adb&&once.take(4000,true)==Restore::None);
        once={Restore::Wifi,120000};
        check(once.take(120001,true)==Restore::None);
        once={Restore::Adb,120000};
        check(once.take(100,false)==Restore::None&&once.take(200,true)==Restore::None);
        startup::configure(false,path,testKey.c_str());
        check(startup::registered(testKey.c_str()).empty());
    }catch(...){RegDeleteKeyW(HKEY_CURRENT_USER,testKey.c_str());throw;}
    RegDeleteKeyW(HKEY_CURRENT_USER,testKey.c_str());
}
void connectionTests(){
    {
        recovery::Watch track;
        check(!track.trusted());
        check(!track.observe(true,true,1).join); // current network is the baseline
        check(!track.observe(true,false,1000).pause);
        check(!track.observe(true,false,11000).pause);
        check(track.observe(true,false,14000).pause); // external disconnect, Wi-Fi still up
        check(!track.observe(true,false,18000).join);
        track.observe(true,true,20000);
        track.observe(true,false,22000);
        track.observe(false,false,24000);
        track.lost();track.lost();
        check(track.trusted()); // Wi-Fi may drop before Bluetooth
        auto first=track.observe(true,false,60000);
        check(first.join&&!first.pause);
        check(!track.observe(true,false,65000).join);
        track.lost();check(track.trusted());
        track.lost();check(!track.trusted()); // no further requests without a new hotspot session
        check((recovery::Options{true,true,true}.request()=='T'));
        check((recovery::Options{true,true,false}.request()=='R'));
        check((recovery::Options{false,false,true}.request()=='R'));
    }
    check(connectivityIndex(false,false)==0&&connectivityIndex(true,false)==1);
    check(connectivityIndex(false,true)==2&&connectivityIndex(true,true)==3);
    check(connectivity::gatewayEndpoint(L"192.0.2.1",{L"192.0.2.11:32123",L"192.0.2.1:34567"})==L"192.0.2.1:34567");
    check(connectivity::gatewayEndpoint(L"192.0.2.1",{L"192.0.2.1:0",L"192.0.2.2:32123"})==L"192.0.2.1:5555");
    check(connectivity::adbModels("one\tdevice\n")==L"Android");
    check(connectivity::adbModels("one\tunauthorized\ntwo\toffline\nemulator-5554\tdevice\n").empty());
    check(connectivity::adbModels("one device model:S23_Ultra transport_id:1\ntwo device model:TCL transport_id:2\n")==L"S23 Ultra, TCL");
    auto routes=mirror::phones(L"usb device model:A transport_id:1\n192.0.2.1:5555 device model:A transport_id:2\n192.0.2.9:36001 device model:A transport_id:3\n");
    auto all=[](const auto&){return true;};
    check(connectivity::transportFlags(routes,L"192.0.2.1",all)==7);
    check(connectivity::transportFlags(routes,L"",all)==3);
    check(connectivity::transportFlags(routes,L"192.0.2.1",[](const auto& p){return p.id==L"2";})==4);
    check(connectivity::transportFlags(routes,L"",[](const auto&){return false;})==16);
    check(connectivity::transportFlags({},L"",all)==0);
    auto speed=speedText({0,1201000,600000});
    check(speed==L"↓ 1.2 Gbps   ↑ 600 Mbps"&&speedText({}).empty());
    check(trayText(Online,L"Phone",true,true,L"Hotspot",L"Model",false,speed).find(speed)!=wstring::npos);
    check(trayText(Online,L"Phone",false,false,L"",L"",false,speed).find(L"Mbps")==wstring::npos);
    check(trayText(Online,wstring(200,L'X'),true,true,wstring(200,L'Y'),wstring(200,L'Z'),true,speed).size()<128);
    StatusChannel channel;
    check(channel.read("one")=='C');
    channel.publish("one",0x8c);
    check(channel.read("one")==0x8c&&channel.read("two")=='C');
    channel.publish("one",0x8c);
    check(channel.read("two")=='C');
    auto tip=trayText(Online,L"S23 Ultra",true,true,L"Hotspot",L"SM S918W",false);
    check(tip==L"Hacksoft Android Bridge\nBluetooth: Connected · S23 Ultra\nHotspot: Connected · Hotspot\nADB: Connected · SM S918W");
    check(trayText(Off,L"stale",false,false,L"stale",L"",false).find(L"stale")==wstring::npos);
    for(auto bt:{Off,Waiting,Pairing,Online})for(bool log:{false,true}){
        tip=trayText(bt,wstring(180,L'X'),true,false,wstring(32,L'Y'),L"Phone\n"+wstring(200,L'Z'),log);
        check(tip.size()<128&&std::count(tip.begin(),tip.end(),L'\n')==3&&tip.find(L"ADB: Connected")!=wstring::npos);
    }
    check(connectivity::validName(L"Phone Wi-Fi"));
    check(!connectivity::validName(L"A\nB")&&!connectivity::validName(wstring(33,L'Z')));
    connectivity::Names prior{{L"Old",L"Saved"}},now{{L"New",L""},{L"Old",L"Saved"}};
    auto names=connectivity::candidates(prior,now);
    check(names.size()==1&&names[0]==L"New");
    now[L"More"]=L"";
    check(connectivity::candidates(prior,now).size()==2);
    check(connectivity::joinOnResponse(true,false,'O'));
    check(!connectivity::joinOnResponse(true,false,'R'));
    check(!connectivity::joinOnResponse(false,false,'O'));
    check(!connectivity::joinOnResponse(true,true,'O'));
    // No adapter changes. Simulate unavailable Wi-Fi, a retry, and delayed DHCP.
    std::atomic<bool> cancel{false};int tick=0,requests=0;
    auto gateway=[&]()->wstring{return tick>=34?L"192.0.2.1":L"";};
    auto result=mirror::awaitNetwork(false,cancel,[&]{return tick>=18;},gateway,[&]{++requests;},[&]{++tick;});
    check(result==L"192.0.2.1"&&requests==2&&tick==34);
    result=mirror::awaitNetwork(false,cancel,[]{return true;},gateway,[&]{++requests;},[&]{++tick;});
    check(requests==2&&tick==34);
    tick=0;requests=0;
    result=mirror::awaitNetwork(false,cancel,[]{return false;},gateway,[&]{++requests;},[&]{cancel=true;});
    check(result.empty()&&requests==1);
}
void usbTetherTests(){
    using namespace usbTether;
    const wstring wifi=L"192.0.2.1:5555 device model:Galaxy transport_id:1\nB unauthorized transport_id:3\n";
    const wstring wire=L"A device model:Galaxy transport_id:4\n";
    auto found=candidates(wifi+wire);
    check(found.size()==1&&found.front().serial==L"A"&&candidates(wifi).empty());
    check(networking(L"rndis,adb")&&networking(L"ncm")&&!networking(L"mtp"));
    check(phoneAddress(L"1: wlan0 inet 192.0.2.1/24\n2: rndis0 inet 192.0.2.2/24")==L"192.0.2.2");
    check(phoneAddress(L"1: wlan0 inet 192.0.2.1/24").empty());
    auto reject=[](auto task){try{task();}catch(const setup::Stop&){return;}check(false);};
    reject([&]{selectTarget(candidates(wifi),L"");});
    reject([&]{selectTarget(found,L"B");});
    reject([&]{selectTarget(candidates(wire+L"B device model:Galaxy transport_id:2\n"),L"");});
    auto menu=trayMenu(false,found);
    int hits=0;
    for(int i=0;i<GetMenuItemCount(menu);i++)if(auto sub=GetSubMenu(menu,i)){
        check(GetMenuItemID(sub,0)==usbFirst&&GetMenuItemID(sub,1)==usbFirst+1);++hits;
    }
    check(hits==1);DestroyMenu(menu);
    for(bool on:{true,false}){
        int writes=0;
        auto mock=[&](const wstring& args)->wstring{
            if(args==L"devices -l")return wifi+(writes?L"A device model:Galaxy transport_id:7\n":wire);
            if(args==L"-t 4 get-devpath")return L"usb:1";
            if(args==L"-t 4 shell svc usb getFunctions")return on?L"mtp":L"rndis";
            if(args==(on?L"-t 4 shell svc usb setFunctions rndis":L"-t 4 shell svc usb setFunctions")){
                ++writes;return L"transport closed";
            }
            if(args==L"-t 7 shell ip -o -4 addr show")return L"2: usb0 inet 192.0.2.2/24";
            if(args==L"-t 7 shell getprop sys.usb.state")return L"adb";
            check(false);return {};
        };
        auto gateway=[](const wstring& address){return address==L"192.0.2.2";};
        auto result=change(found.front(),on,mock,gateway,[]{});
        check(result.target.id==L"7"&&result.gateway.empty()!=on&&writes==1);
        reject([&]{change(found.front(),on,mock,gateway,[]{});}); // stale tray selection
        check(writes==1);
        if(on){
            writes=0;
            reject([&]{change(found.front(),on,mock,[](const wstring&){return false;},[]{});});
            check(writes==1);
        }
    }
}
void trayAndThemeTests(){
    usbTetherTests();
    auto luminance=[](COLORREF color){
        auto linear=[](int value){
            double x=value/255.0;
            return x<=0.04045?x/12.92:std::pow((x+0.055)/1.055,2.4);
        };
        return 0.2126*linear(GetRValue(color))+0.7152*linear(GetGValue(color))+0.0722*linear(GetBValue(color));
    };
    for(bool night:{true,false}){
        auto bg=luminance(night?RGB(18,32,45):RGB(243,248,252));
        for(bool enabled:{true,false}){
            auto fg=luminance(desktop::checkText(night,enabled));
            check((std::max(fg,bg)+0.05)/(std::min(fg,bg)+0.05)>=4.5);
        }
    }
    array<BYTE,34> report{};
    memcpy(report.data()+1,"HBS2RATEAUTO",12);
    check(reportedSharing(report)==Sharing::Unknown);
    memcpy(report.data()+13,"OFF0",4);
    check(reportedSharing(report)==Sharing::Disabled);
    report[16]='1';check(reportedSharing(report)==Sharing::Enabled);
    for(auto sharing:{Sharing::Enabled,Sharing::Disabled,Sharing::Unknown})for(bool blocked:{false,true}){
        phoneSharing=sharing;
        bool stop=sharing==Sharing::Enabled;
        UINT action=stop?TRAY_STOP_HOTSPOT:TRAY_START_HOTSPOT;
        auto m=trayMenu(blocked);
        int i=0;
        while(i<GetMenuItemCount(m)&&GetMenuItemID(m,i)!=action)++i;
        check(GetMenuItemID(m,i+1)==TRAY_ADB);
        wchar_t item[64]{};
        GetMenuStringW(m,action,item,_countof(item),MF_BYCOMMAND);
        check(wstring(item)==(stop?L"Turn off mobile hotspot":L"Turn on mobile hotspot"));
        check(GetMenuState(m,stop?TRAY_START_HOTSPOT:TRAY_STOP_HOTSPOT,MF_BYCOMMAND)==UINT(-1));
        GetMenuStringW(m,TRAY_ADB,item,_countof(item),MF_BYCOMMAND);
        check(wstring(item)==L"Connect ADB");
        check(((GetMenuState(m,TRAY_ADB,MF_BYCOMMAND)&MF_GRAYED)!=0)==blocked);
        DestroyMenu(m);
    }
    joiningHotspot=true;check(!connectivity::canConnectAdb());joiningHotspot=false;
}
void automationTests(){
    check(useDark(0,0)&&!useDark(0,1)&&useDark(1,1)&&!useDark(2,0));
    check(incoming::safe(L"File 1.pdf")&&incoming::safe(L"Photo.jpg"));
    for(auto bad:{L"../test",L"\\host",L"CON.txt",L"file.txt:ads",L"file.",L"nul",L"AUX.zip",L"C:\\file",L"bad\u202efile"})
        check(!incoming::safe(bad));
    {
        auto path=std::filesystem::temp_directory_path()/toolsUi::guid();
        check(std::filesystem::create_directory(path));
        {incoming::Partial first(path);first.commit(L"demo.txt");}
        {incoming::Partial second(path);second.commit(L"demo.txt");}
        {incoming::Partial canceled(path);}
        check(std::filesystem::remove(path/L"demo.txt")&&std::filesystem::remove(path/L"demo (1).txt"));
        check(std::filesystem::remove(path));
    }
    // Work on a private, disposable key. A second run must preserve current values.
    auto registry=L"Software\\Hacksoft\\MigrationTest-"+toolsUi::guid();
    try{
        check(preferences::put(registry+L"\\Bridge\\ADB",L"test",L"old"));
        check(preferences::moveRoot(registry.c_str()));
        wstring moved;
        check(preferences::query(registry+L"\\Android Bridge\\ADB",L"test",moved)==ERROR_SUCCESS&&moved==L"old");
        check(preferences::query(registry+L"\\Bridge\\ADB",L"test",moved)==ERROR_FILE_NOT_FOUND);
        check(preferences::put(registry+L"\\Bridge\\ADB",L"test",L"conflict"));
        check(preferences::moveRoot(registry.c_str()));
        check(preferences::query(registry+L"\\Android Bridge\\ADB",L"test",moved)==ERROR_SUCCESS&&moved==L"old");
        for(auto& item:preferences::entries)
            check(preferences::put(preferences::source(registry,item),item.legacy,item.name));
        auto old=registry+L"\\Mirror";
        check(preferences::put(old,L"Unknown option",L"keep"));
        check(preferences::put(registry+L"\\WiFi",L"Profile",L"newer"));
        preferences::migrate(registry);
        preferences::migrate(registry);
        wstring value;
        for(auto& item:preferences::entries){
            bool conflict=wstring(item.legacy)==L"WiFi";
            check(preferences::query(preferences::path(registry,item),item.name,value)==ERROR_SUCCESS);
            check(value==(conflict?L"newer":item.name));
            check(preferences::query(preferences::source(registry,item),item.legacy,value)==(conflict?ERROR_SUCCESS:ERROR_FILE_NOT_FOUND));
        }
        check(preferences::query(old,L"Unknown option",value)==ERROR_SUCCESS&&value==L"keep");
    }catch(...){RegDeleteTreeW(HKEY_CURRENT_USER,registry.c_str());throw;}
    RegDeleteTreeW(HKEY_CURRENT_USER,registry.c_str());
    auto guide=manual::load();
    check(guide.size()>25);
    for(auto title:{L"Android · Use more than one PC",L"PowerShell · HacksoftAndroidBridge for PowerShell",L"Troubleshooting"})
        check(std::any_of(guide.begin(),guide.end(),[&](const auto& t){return t.title==title&&!t.body.empty();}));
    notices::Changes events;
    notices::Links adb;
    connectivity::adbModels("abc device model:Demo transport_id:1\nxyz unauthorized transport_id:2\n",&adb);
    check(adb.size()==1);
    events.observe(notices::Bluetooth,{{L"bt",L"Phone"}},100);
    events.observe(notices::Hotspot,{{L"network",L"Hotspot"}},180);
    events.observe(notices::Adb,adb,300);
    events.observe(notices::Mirror,{{L"567",L"Phone"}},340);
    check(events.take(400).empty());
    auto notice=events.take(910);
    for(auto phrase:{L"Bluetooth connected",L"Hotspot connected",L"ADB connected",L"scrcpy started"})
        check(notice.find(phrase)!=wstring::npos);
    check(notice.find(L"abc")==wstring::npos&&notice.find(L"xyz")==wstring::npos);
    events.observe(notices::Adb,adb,1100);
    events.observe(notices::Mirror,{{L"567",L"New title"}},1100);
    check(events.take(3000).empty());
    events.observe(notices::Hotspot,{},3100);
    events.observe(notices::Hotspot,{{L"network",L"Hotspot"}},4000);
    check(events.take(4800)==L"Hotspot connected · Hotspot");
    events.observe(notices::Mirror,{{L"568",L"Phone"}},5000);
    events.observe(notices::Mirror,{},5100);
    check(events.take(6000).empty());
    // A status repaint previously erased the bottom of Settings on startup.
    HWND header=CreateDialogParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(IDD_MAIN),nullptr,nullptr,0);
    check(header!=nullptr);
    desktop::attach(header);
    for(int label:{HEAD,STATE})for(int buttonId:{MANUAL_OPEN,SETTINGS_TOOLS,HIDEAPP,QUITAPP}){
        RECT a{},b{},overlap{};
        check(GetWindowRect(GetDlgItem(header,label),&a)&&GetWindowRect(GetDlgItem(header,buttonId),&b));
        check(!IntersectRect(&overlap,&a,&b)&&a.right<b.left);
    }
    RECT wifiRow{},speedBox{},last{},description{};
    check(GetWindowRect(GetDlgItem(header,ROW_WIFI),&wifiRow)&&GetWindowRect(GetDlgItem(header,WIFI_RATE),&speedBox));
    check(wifiRow.top==speedBox.top&&wifiRow.right<speedBox.left);
    check(GetWindowRect(GetDlgItem(header,ROW_MIRROR),&last)&&GetWindowRect(GetDlgItem(header,DETAILS),&description));
    check(last.bottom<description.top);
    RECT first{},previous{},row{};
    check(GetWindowRect(GetDlgItem(header,ROW_BT),&first));
    for(int id:{DEV,RESCAN,PAIR,FORGETPC,POWER,TRUST,CODE}){
        check(GetWindowRect(GetDlgItem(header,id),&row)&&row.bottom<first.top);
    }
    for(int n=0;n<4;n++){
        RECT indicator{};
        check(GetWindowRect(GetDlgItem(header,LED_BT+n),&indicator)&&GetWindowRect(GetDlgItem(header,ROW_BT+n),&row));
        check(indicator.top==row.top&&indicator.bottom==row.bottom);
    }
    previous=first;
    for(int id:{ROW_WIFI,ROW_ADB,ROW_MIRROR}){
        check(GetWindowRect(GetDlgItem(header,id),&row)&&abs(row.top-previous.bottom)<=1);
        previous=row;
    }
    DestroyWindow(header);
    trayAndThemeTests();
    connectionTests();
    setupWizardTests();
    for(auto dpi:{96,120,144,192,240,288})for(auto screen:{SIZE{800,600},SIZE{1280,720},SIZE{1920,1080},SIZE{1080,1920},SIZE{3840,2160}}){
        auto frame=desktop::fit(1216,735,screen.cx-50,screen.cy-105,120,dpi);
        check(frame.ratio>=0.85*dpi/120-0.0001);
        check(frame.ratio<=(double)dpi/120);
        if(frame.width>screen.cx-50||frame.height>screen.cy-105)check(frame.ratio<=0.85*dpi/120+0.0001);
    }
    logcat::Lines buffer;
    check(buffer.take("a\xc3",2).empty());
    check(logcat::formatLines(buffer.take("\xa9\nb\r\n",5))==L"a\u00e9\r\nb\r\n");
    check(logcat::filterLines(L"Info\r\nError\r\n",L"ERR")==L"Error\r\n");
    wstring many(logcat::viewLimit+500,L'Z');
    logcat::trimView(many);check(many.size()<=logcat::viewLimit);
    auto report=crashes::parse(L"FATAL EXCEPTION: main\nProcess: demo.app, PID: 1\nold\nFATAL EXCEPTION: main\nProcess: demo.app, PID: 33\nrecent\n");
    check(report.size()==1&&report[L"demo.app"].find(L"recent")!=wstring::npos&&report[L"demo.app"].find(L"old")==wstring::npos);
    check(fileTools::quote(L"John's Pictures")==L"'John'\\''s Pictures'");
    check(!fileTools::validName(L"../phone")&&!fileTools::validName(L"bad\nname"));
    const wchar_t rows[]=L"Fphoto 1.jpg\0DMy Folder\0F../no\0";
    auto files=fileTools::parseList(wstring(rows,std::size(rows)-1));
    check(files.size()==2&&files[0].folder&&files[1].name==L"photo 1.jpg");
    auto summary=fileTools::overview(L"Demo phone\n16\n36\n/data 2097152 1048576 1048576 50%\n  level: 92\n");
    check(summary.find(L"92%")!=wstring::npos&&summary.find(L"1 GiB")!=wstring::npos);
    auto candidates=mirror::phones(L"one device model:Fold_Test transport_id:1\ntwo device model:Fold_Test transport_id:2\nthree device model:Phone transport_id:3\n");
    check(native::selectPhone(candidates,L"",L"phone").serial==L"three");
    check(native::selectPhone(candidates,L"two",L"").model()==L"Fold Test");
    for(auto model:{L"Fold Test",L"Missing"}){
        bool refused=false;
        try{native::selectPhone(candidates,L"",model);}catch(const Stop&){refused=true;}
        check(refused);
    }
    {
        mirror::MirrorTable sessions;
        mirror::MirrorRecord one{};one.pid=101;one.flags=128;
        wcscpy_s(one.serial,L"usb1");wcscpy_s(one.hardware,L"phone1");wcscpy_s(one.model,L"Same model");
        auto two=one;two.pid=102;wcscpy_s(two.serial,L"usb2");wcscpy_s(two.hardware,L"phone2");
        sessions.rows={one,two};
        mirror::Phone wireless{};wireless.serial=L"192.0.2.1:5555";wireless.hardware=L"phone1";
        check(sessions.find(wireless).pid==101&&sessions.find(wireless).recording());
        wireless.hardware=L"phone3";check(!sessions.find(wireless).pid);
        bool ambiguous=false;
        try{sessions.find({},L"Same model");}catch(const setup::Stop&){ambiguous=true;}
        check(ambiguous);
        check(!one.checkProcess(GetCurrentProcess()));
    }
    auto env=mirror::childEnvironment(L"C:\\Test Folder\\adb.exe");
    int paths=0;
    for(auto ptr=env.data();*ptr;ptr+=wcslen(ptr)+1)
        if(!_wcsnicmp(ptr,L"ADB=",4)){++paths;check(wstring(ptr)==L"ADB=C:\\Test Folder\\adb.exe");}
    check(paths==1&&env.back()==0);
    vector<BYTE> invalid(installer::sizeWanted);
    check(!installer::verified(invalid));
    // Opt-in integration test. Never switch the active ADB or start its server.
    wchar_t network[8]{};
    invalid.resize(installer::screenSize);
    check(!installer::verifiedScreen(invalid)&&!mirror::validScrcpy(L"scrcpy.exe")&&!mirror::validScrcpy(L"C:\\Windows\\notepad.exe"));
    if(GetEnvironmentVariableW(L"HB_TEST_SCRCPY_DOWNLOAD",network,8)==1&&network[0]==L'1'){
        std::atomic<bool> stop{false};std::atomic<DWORD> received{0};
        auto folder=std::filesystem::temp_directory_path()/toolsUi::guid();
        check(std::filesystem::create_directory(folder));
        try{
            auto exe=installer::installScreen(folder,stop,received);
            check(mirror::validScrcpy(exe)&&received==installer::screenSize);
            received=0;check(installer::installScreen(folder,stop,received)==exe&&!received);
        }catch(...){std::filesystem::remove_all(folder);throw;}
        std::filesystem::remove_all(folder);
    }
    if(GetEnvironmentVariableW(L"HB_TEST_TOOLS_DOWNLOAD",network,8)==1&&network[0]==L'1'){
        std::atomic<bool> stop{false};std::atomic<DWORD> received{0};
        auto archive=installer::download(stop,received);
        auto folder=std::filesystem::temp_directory_path()/toolsUi::guid();
        check(std::filesystem::create_directory(folder));
        try{
            installer::extract(folder,archive,stop);
            check(std::filesystem::exists(folder/L"platform-tools"/L"fastboot.exe"));
        }catch(...){std::filesystem::remove_all(folder);throw;}
        std::filesystem::remove_all(folder);
    }
    auto temp=std::filesystem::temp_directory_path()/(toolsUi::guid()+L".log");
    {
        logcat::Stream stream;auto file=std::make_shared<logcat::Sink>(temp.wstring());
        stream.output(file);stream.publish("first\n");check(file->bytes==6&&std::filesystem::file_size(temp)==6);
        stream.publish("next\n");check(file->bytes==11&&stream.lines==2);
        stream.output(nullptr);stream.publish("not saved\n");check(file->bytes==11);
        bool refused=false;
        try{logcat::Sink overwrite(temp.wstring());}catch(const setup::Stop&){refused=true;}
        check(refused);
    }
    std::filesystem::remove(temp);
    // Test the pixel sampler and natural-orientation crop with known black bands.
    auto bars=[](int w,int h,int x,int y){
        vector<BYTE> pixels(w*h*4);
        for(int row=y;row<h-y;++row)for(int col=x;col<w-x;++col)
            pixels[4*(row*w+col)+1]=180;
        return mirror::measurePixels(pixels,w,h);
    };
    auto portrait=bars(360,772,0,75);
    auto rotated=bars(772,360,75,0);
    auto black=bars(360,772,0,386);
    auto plain=bars(360,772,0,0);
    auto picture=mirror::crop(portrait,portrait,360,772);
    check(picture.crop==L"360:622:0:75");
    check(mirror::crop(rotated,rotated,360,772).crop==picture.crop);
    check(mirror::crop(portrait,rotated,360,772).crop.empty());
    check(mirror::crop(portrait,plain,360,772).crop.empty());
    check(mirror::crop(black,black,360,772).crop.empty());
    check(mirror::crop(plain,plain,360,772).crop.empty());
    mirror::Phone one{L"9",L"one",L"Demo",false},two{L"10",L"two",L"Other",false};
    check(mirror::existing({one},{},L"").id==one.id);
    check(mirror::existing({one,two},two,L"").id==two.id);
    for(int scenario=0;scenario<4;scenario++){
        bool rejected=false;
        try{
            if(scenario==0)mirror::existing({},{},L"");
            if(scenario==1)mirror::existing({one,two},{},L"");
            if(scenario==2)mirror::existing({one},two,L"");
            if(scenario==3)mirror::existing({one},{},L"192.0.2.1:5555");
        }catch(const setup::Stop&){rejected=true;}
        check(rejected);
    }
    mirror::Settings opts;
    check(mirror::argsFor(opts,{})==L" --no-audio");
    opts.audio=true;opts.view=true;opts.limit=1080;opts.fps=30;
    for(auto angle:{0,90,180,270}){
        opts.angle=angle;
        auto flags=mirror::argsFor(opts,picture);
        check(flags.find(L"--crop=360:622:0:75")!=wstring::npos);
        check(flags.find(L"--no-audio")==wstring::npos);
        check(flags.find(L"--no-control")!=wstring::npos);
        check(flags.find(L"--max-size=1080 --max-fps=30")!=wstring::npos);
        if(angle)check(flags.find(L"--display-orientation="+std::to_wstring(angle))!=wstring::npos);
    }
    check(mirror::validAddress(L"192.168.1.2:5555"));
    check(!mirror::validAddress(L"192.168.1.2:65536"));
    Packages known{{L"org.demo",false}};
    auto appLabels=readLabels(L"HB_LABEL\torg.demo\tExample App\nHB_LABEL\tfake\tSpam",known);
    check(appLabels.size()==1&&appLabels.at(L"org.demo")==L"Example App");
    auto targets=parseDevices(L"A device model:Alpha transport_id:4\nB unauthorized transport_id:8\nC device model:Beta transport_id:9\nX device transport_id:1;bad\n");
    check(targets.size()==2&&targets[0].transport==L"4"&&targets[1].transport==L"9");
    check(parseScreen("<hierarchy><node").nodes.empty());
    auto home=xml({{"menu_search","Search"},{"menu_add_routine","Create routine"},{"","Modes and Routines"}});
    auto blank=xml({{"search_src_text","Search"}});
    auto absent=[](const string& q){return xml({{"search_src_text",q},{"no_result","No results found"},{"","Navigate up"}});};
    auto detail=xml({{"","Notification received"},{"bubble_text","Apps: Hacksoft Android Bridge&#10;Notifications: “Hotspot request approved”"},
                     {"","Mobile Hotspot"},{"","On"},{"save_button","Save"},{"routine_detail_name","Hacksoft Bridge Hotspot"},{"","Navigate up"}});
    auto listed=xml({{"routine_main_item_title","Hacksoft Bridge Hotspot"}});
    vector<string> pages;
    int saves=0,actions=0;
    bool unsupported=false;
    auto fake=[&](const wstring& command)->string{
        if(command==L"exec-out uiautomator dump /dev/stdout"){
            check(!pages.empty());auto page=pages.front();pages.erase(pages.begin());return page;
        }
        if(command.find(L"mCurrentFocus")!=wstring::npos)return "com.samsung.android.app.routines/.Activity";
        if(command.find(L"ro.product.manufacturer")!=wstring::npos)return unsupported?"TCL":"samsung";
        if(command.find(L"ro.build.version.sdk")!=wstring::npos)return "36";
        if(command.find(L"abilist")!=wstring::npos)return "arm64-v8a";
        if(command.find(L"input ")!=wstring::npos){
            ++actions;
            if(command==L"shell input text Hacksoft%sBridge%sHotspot"&&!pages.empty()&&pages.front().find("edit_routine_name")!=string::npos)++saves;
        }
        return {};
    };
    Routine routine{fake,[](const wstring&){},[](unsigned){},{}};
    auto reject=[](auto fn){bool stopped=false;try{fn();}catch(const Stop&){stopped=true;}check(stopped);};
    unsupported=true;reject([&]{routine.prepare();});unsupported=false;check(actions==0);
    routine.page=parseScreen(listed);
    routine.page.nodes.front().automatic=true;
    pages={detail,home};
    check(routine.inspect()==Outcome::Already&&pages.empty());
    routine.page=parseScreen(listed);
    check(routine.inspect()==Outcome::Possible);
    routine.page=parseScreen(home);
    pages={blank,absent("Hacksoft Bridge Hotspot"),home,blank,
        xml({{"search_src_text","Hotspot request approved"},{"routine_main_item_title","Another title"}})};
    check(routine.inspect()==Outcome::Possible&&pages.empty()&&saves==0);
    routine.page=parseScreen(home);
    pages={blank,xml({{"search_src_text","Hacksoft Bridge Hotspot"},{"","Loading…"}})};
    reject([&]{routine.inspect();});
    check(saves==0);
    routine.page=parseScreen(home);
    pages={blank,absent("Hacksoft Bridge Hotspot"),home,blank,absent("Hotspot request approved"),home};
    check(routine.inspect()==Outcome::Created&&pages.empty());
    auto search=xml({{"action_search","Search"}});
    auto app=xml({{"app_selected_text","Hacksoft Android Bridge"},{"specific_keywords",""},{"done_button","Done"},{"name","Hotspot request approved"}});
    auto step=xml({{"keyword_edit_text","Hotspot request approved"},{"add_delete_keyword_icon","Add"},{"done_button","Done"}});
    auto on=xml({{"","Mobile Hotspot"},{"toggle_on","On"},{"toggle_off","Off"},{"button1","Done"}});
    auto name=xml({{"edit_routine_name","Hacksoft Bridge Hotspot"},{"done_button","Done"}});
    pages={xml({{"","Create routine"},{"","Add what will trigger this routine"}}),search,blank,
        xml({{"search_src_text","Notification"},{"","Notification received"}}),
        xml({{"app_selector","Apps"},{"specific_keywords",""}}),xml({{"menu_search","Search"}}),blank,
        xml({{"search_src_text","Hacksoft"},{"","Hacksoft Android Bridge"}}),
        xml({{"selected_view_title","Selected apps"},{"toolbar_custom_count_text","1"},{"","Hacksoft Android Bridge"},{"done_button","Done"}}),
        app,step,step,step,app,xml({{"","Add what this routine will do"}}),search,blank,
        xml({{"search_src_text","Hotspot"},{"","Mobile Hotspot"}}),on,on,detail,name,name,
        xml({{"menu_add_routine","Create routine"},{"routine_main_item_title","Hacksoft Bridge Hotspot"}})};
    auto good=pages;
    pages[20]=xml({{"save_button","Save"},{"","Off"}});
    reject([&]{routine.create();});check(saves==0);
    routine.page=parseScreen(home);
    pages=good;routine.create();
    check(pages.empty()&&saves==1);
    check(routine.inspect()==Outcome::Possible&&saves==1);
    routine.rule=stopRule;
    check(!parseScreen(detail).correctRule(stopRule));
    auto off=xml({{"","Notification received"},{"bubble_text","Apps: Hacksoft Android Bridge&#10;Notifications: “Stop sharing approved”"},
        {"","Mobile Hotspot"},{"","Off"},{"save_button","Save"},{"routine_detail_name","Hacksoft Stop Sharing"},{"","Navigate up"}});
    check(!parseScreen(off).correctRule(startRule));
    routine.page=parseScreen(xml({{"routine_main_item_title","Hacksoft Stop Sharing"}}));
    routine.page.nodes.front().automatic=true;
    pages={off,home};
    check(routine.inspect()==Outcome::Already&&pages.empty()&&saves==1);

    check(matchesGroup(false,0)&&!matchesGroup(true,0)&&matchesGroup(true,1)&&!matchesGroup(false,1));
    check(matchesGroup(true,2)&&matchesGroup(false,2)&&matchesFilter(L"org.example.app",L"EXAMPLE"));
    check(!matchesFilter(L"org.example.app",L"another"));
    check(!packageNameOK(L"-unknown")&&!packageNameOK(L"app;extra"));
    vector<wstring> calls;
    Command commands=[&](const wstring& command,bool change)->wstring{
        if(command==L"shell am get-current-user")return L"0";
        if(command.find(L"packages -3")!=wstring::npos)return L"package:one.app\npackage:two.app\npackage:ca.hacksoft.bridge\n";
        if(command.find(L"packages -s")!=wstring::npos)return L"package:android\npackage:system.example\n";
        check(change);calls.push_back(command);
        return calls.size()==1?L"Success":L"Failure [USER_RESTRICTED]";
    };
    Response reply;
    for(const auto& protectedName:{L"ca.hacksoft.bridge",L"system.example",L"missing"}){
        reject([&]{removeApps(commands,{L"one.app",protectedName},reply);});
    }
    check(calls.empty());
    removeApps(commands,{L"one.app",L"two.app"},reply);
    check(calls.size()==2&&calls[0]==L"shell pm uninstall --user 0 one.app"&&calls[1]==L"shell pm uninstall --user 0 two.app");
    check(reply.report.find(L"Failed    two.app")!=wstring::npos&&reply.result.find(L"1 of 2")!=wstring::npos);

}
}
#undef check
