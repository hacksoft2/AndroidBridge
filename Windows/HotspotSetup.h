#pragma once
// Included by Bridge.cpp. Setup uses the installed Android SDK only while
// this dialog is open. Bluetooth pairing and hotspot requests stay independent.
#include <objbase.h>
#include <xmllite.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <sstream>
#include <functional>
#include <chrono>
#pragma comment(lib,"xmllite")
#pragma comment(lib,"shlwapi")
namespace setup {
using std::string;
using Microsoft::WRL::ComPtr;
constexpr wchar_t packageName[]=L"com.samsung.android.app.routines";
struct Rule {
    const wchar_t* name;
    const wchar_t* phrase;
    bool stop;
};
constexpr Rule startRule{L"Hacksoft Bridge Hotspot",L"Hotspot request approved",false};
constexpr Rule stopRule{L"Hacksoft Stop Sharing",L"Stop sharing approved",true};
struct Stop {wstring why;};
void require(bool condition,const wstring& reason){if(!condition)throw Stop{reason};}
wstring tidy(wstring s){
    auto a=s.find_first_not_of(L" \r\n\t"),z=s.find_last_not_of(L" \r\n\t");
    return a==wstring::npos?L"":s.substr(a,z-a+1);
}
wstring normalized(wstring s){
    wstring out;
    for(auto c:s){
        if(iswspace(c)||c==0xa0||c==0x200b||c==0x201c||c==0x201d||c=='"')continue;
        out+=static_cast<wchar_t>(towlower(c));
    }
    return out;
}
bool same(const wstring& a,const wstring& b){return normalized(a)==normalized(b);}
struct Device {wstring transport,label;};
vector<Device> parseDevices(const wstring& output){
    std::wistringstream lines(output);
    vector<Device> result;
    wstring line;
    while(std::getline(lines,line)){
        std::wistringstream words(line);
        wstring serial,status,model,token,id;
        words>>serial>>status;
        if(status!=L"device")continue;
        while(words>>token){
            if(token.find(L"model:")==0)model=token.substr(6);
            if(token.find(L"transport_id:")==0)id=token.substr(13);
        }
        if(id.empty()||id.size()>15||id.find_first_not_of(L"0123456789")!=wstring::npos)continue;
        std::replace(model.begin(),model.end(),L'_',L' ');
        if(model.empty())model=L"Android";
        result.push_back({id,model+L"  ·  "+serial});
    }
    return result;
}
wstring sdkAdb(){
    for(auto variable:{L"LOCALAPPDATA",L"ANDROID_SDK_ROOT",L"ANDROID_HOME"}){
        wchar_t buf[32768]{};
        DWORD n=GetEnvironmentVariableW(variable,buf,32768);
        if(!n||n>=32768||PathIsRelativeW(buf)||wcschr(buf,L'"')||PathIsUNCW(buf))continue;
        auto dir=wstring(buf)+(wcscmp(variable,L"LOCALAPPDATA")==0?L"\\Android\\Sdk":L"");
        auto file=dir+L"\\platform-tools\\adb.exe";
        if(GetFileAttributesW(file.c_str())!=INVALID_FILE_ATTRIBUTES)return file;
    }
    // Only search absolute local PATH entries. Do not search the working folder.
    wchar_t paths[32768]{};
    DWORD n=GetEnvironmentVariableW(L"PATH",paths,32768);
    if(n&&n<32768){
        std::wistringstream entries(paths);wstring dir;
        while(std::getline(entries,dir,L';')){
            if(dir.size()>1&&dir.front()=='"'&&dir.back()=='"')dir=dir.substr(1,dir.size()-2);
            if(dir.empty()||PathIsRelativeW(dir.c_str())||PathIsUNCW(dir.c_str())||dir.find(L'"')!=wstring::npos)continue;
            auto file=dir+L"\\adb.exe";
            auto attrib=GetFileAttributesW(file.c_str());
            if(attrib!=INVALID_FILE_ATTRIBUTES&&!(attrib&FILE_ATTRIBUTE_DIRECTORY))return file;
        }
    }
    return {};
}
wstring managedRoot(){
    wchar_t dir[2048]{};
    auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",dir,2048);
    require(n>0&&n<2048,L"Windows could not find the local app data folder.");
    return wstring(dir)+L"\\Hacksoft\\Bridge\\Tools";
}
wstring managedAdb(){
    auto id=preferences::read(L"ToolsVersion");
    GUID guid{};if(id.size()!=38||FAILED(CLSIDFromString(id.c_str(),&guid)))return {};
    auto path=managedRoot()+L"\\"+id+L"\\platform-tools\\adb.exe";
    return GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES?L"":path;
}
wstring adbPath(){
    auto path=managedAdb();
    if(path.empty())path=sdkAdb();
    require(!path.empty(),L"Run Install-ADBPlatformTools in PowerShell or use ADB setup, then refresh devices.");
    return path;
}
struct Handle {
    HANDLE h=nullptr;
    Handle()=default;
    Handle(const Handle&)=delete;
    void close(){if(h && h!=INVALID_HANDLE_VALUE)CloseHandle(h);h=nullptr;}
    ~Handle(){close();}
};
// Serialize creation of inheritable pipe handles across concurrent ADB tools.
inline std::mutex spawnLock;
// Drain both streams even for large UI trees. Never invoke a Windows shell.
// Only a numeric ADB transport ID and application constants go into commands.
string runAdb(const wstring& path,const wstring& args,const std::atomic<bool>& cancel,DWORD limit=18000,bool collectFailure=false,const string& input={}){
    require(!cancel,L"Setup canceled.");
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    std::unique_lock<std::mutex> guard(spawnLock);
    Handle in,out,devnull,process,thread;
    const wchar_t* failure=L"Could not run Android SDK Platform-Tools. Check the ADB connection and try again.";
    require(CreatePipe(&in.h,&out.h,&sa,65536)&&SetHandleInformation(in.h,HANDLE_FLAG_INHERIT,0),failure);
    if(input.empty())devnull.h=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
    else{
        Handle writer;DWORD written=0;
        require(input.size()<256&&CreatePipe(&devnull.h,&writer.h,&sa,4096)&&
            WriteFile(writer.h,input.data(),(DWORD)input.size(),&written,nullptr)&&written==input.size(),failure);
    }
    require(devnull.h!=INVALID_HANDLE_VALUE,failure);
    STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=devnull.h;si.hStdOutput=si.hStdError=out.h;
    PROCESS_INFORMATION pi{};
    auto cmd=L"\""+path+L"\" "+args;
    require(CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,
        path.substr(0,path.find_last_of(L'\\')).c_str(),&si,&pi)!=FALSE,failure);
    process.h=pi.hProcess;thread.h=pi.hThread;out.close();devnull.close();
    guard.unlock();
    auto deadline=GetTickCount64()+limit;
    string data;
    for(;;){
        if(cancel || GetTickCount64()>deadline || data.size()>32*1024*1024){
            TerminateProcess(process.h,1);
            throw Stop{cancel?L"Setup canceled.":L"ADB did not finish in time. Check the phone and try again."};
        }
        DWORD n=0;
        if(PeekNamedPipe(in.h,nullptr,0,nullptr,&n,nullptr)&&n){
            char chunk[32768];DWORD got=0;
            if(ReadFile(in.h,chunk,std::min<DWORD>(n,sizeof chunk),&got,nullptr)&&got)
                data.append(chunk,got);
        }else if(WaitForSingleObject(process.h,2)==WAIT_OBJECT_0){
            if(!PeekNamedPipe(in.h,nullptr,0,nullptr,&n,nullptr)||!n)break;
        }
    }
    DWORD code=0;
    require(GetExitCodeProcess(process.h,&code)&&(code==0||collectFailure),L"ADB could not finish. Check the selected device, authorization and connection, then refresh.");
    return data;
}
wstring wide(const string& s){
    if(s.empty())return {};
    int len=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);
    wstring w(len,0);
    MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),len);
    return w;
}
struct Node {
    wstring id,text,description;
    int x=-1,y=-1;
    bool enabled=false,automatic=false;
};
struct Screen {
    vector<Node> nodes;
    bool has(const wstring& what) const {
        for(auto& n:nodes)if(n.id==what||n.text==what||n.description==what)return true;
        return false;
    }
    bool field(const wstring& id,const wstring& value)const{
        for(auto& n:nodes)if(n.id==id&&n.text==value)return true;
        return false;
    }
    Node unique(const wstring& what) const {
        Node found;
        int matches=0;
        for(auto& n:nodes){
            if(n.id==what||n.text==what||n.description==what){found=n;++matches;}
        }
        require(matches==1&&found.x>=0&&found.y>=0&&found.enabled,
            L"Samsung did not show one available control for “"+what+L"”. Keep the phone unlocked in portrait orientation with English menus. Check the screen before retrying.");
        return found;
    }
    bool named(const Rule& rule=startRule)const{
        for(auto& n:nodes)if((n.id==L"routine_main_item_title"||n.id==L"routine_main_item_card_view"||n.id==L"routine_detail_name")&&
            (same(n.text,rule.name)||same(n.description,rule.name)))return true;
        return false;
    }
    bool correctRule(const Rule& rule=startRule)const{
        auto filter=wstring(L"\nNotifications: “")+rule.phrase+L"”";
        bool filters=false;
        for(auto& n:nodes)
            if(same(n.text,L"Apps: Hacksoft Android Bridge"+filter)||
               same(n.text,L"Apps: Hacksoft Bridge"+filter))filters=true;
        return filters&&has(L"Notification received")&&has(L"Mobile Hotspot")&&
            has(rule.stop?L"Off":L"On")&&!has(rule.stop?L"On":L"Off");
    }
};
wstring attr(IXmlReader* r,const wchar_t* name){
    const wchar_t* s=nullptr;
    if(r->MoveToAttributeByName(name,nullptr)!=S_OK)return {};
    if(FAILED(r->GetValue(&s,nullptr)))s=nullptr;
    wstring value=s?s:L"";r->MoveToElement();return value;
}
Screen parseScreen(const string& xml){
    Screen screen;
    auto a=xml.find("<hierarchy"),z=xml.rfind("</hierarchy>");
    if(a==string::npos||z==string::npos||a>=z)return {};
    ComPtr<IStream> stream;stream.Attach(SHCreateMemStream((const BYTE*)xml.data()+a,(UINT)(z+12-a)));
    ComPtr<IXmlReader> r;
    if(!stream||FAILED(CreateXmlReader(__uuidof(IXmlReader),(void**)r.GetAddressOf(),nullptr)))return {};
    r->SetProperty(XmlReaderProperty_DtdProcessing,DtdProcessing_Prohibit);
    if(FAILED(r->SetInput(stream.Get())))return {};
    XmlNodeType type;
    HRESULT hr;
    UINT autoDepth=0;
    while((hr=r->Read(&type))==S_OK){
        if(type!=XmlNodeType_Element)continue;
        UINT depth=0;r->GetDepth(&depth);
        if(depth<=autoDepth)autoDepth=0;
        if(attr(r.Get(),L"package")!=packageName)continue;
        Node node;
        node.id=attr(r.Get(),L"resource-id");
        auto slash=node.id.rfind(L'/');if(slash!=wstring::npos)node.id.erase(0,slash+1);
        if(node.id==L"auto_recycler_view")autoDepth=depth;
        node.automatic=autoDepth!=0;
        node.text=attr(r.Get(),L"text");node.description=attr(r.Get(),L"content-desc");
        node.enabled=attr(r.Get(),L"enabled")==L"true";
        int x,y,w,h;
        if(swscanf_s(attr(r.Get(),L"bounds").c_str(),L"[%d,%d][%d,%d]",&x,&y,&w,&h)==4&&
           x>=0&&y>=0&&w>x&&h>y&&w<32768&&h<32768){
            node.x=(x+w)/2;node.y=(y+h)/2;
        }
        screen.nodes.push_back(std::move(node));
    }
    return hr==S_FALSE?screen:Screen{};
}

enum class Outcome {Already,Created,Possible,Conflict};
struct Routine {
    std::function<string(const wstring&)> adb;
    std::function<void(const wstring&)> progress;
    std::function<void(unsigned)> pause;
    Screen page;
    Rule rule=startRule;
    wstring shell(const wstring& s){return tidy(wide(adb(L"shell "+s)));}
    void focused(){
        auto focus=shell(L"dumpsys window | grep mCurrentFocus");
        require(focus.find(L"com.samsung.android.app.routines/")!=wstring::npos,
                L"Samsung Modes and Routines lost focus. Unlock the phone and leave the app visible. Retry when ready.");
    }
    void input(const wstring& action){
        focused();
        shell(L"input "+action);
        pause(370);
    }
    // All taps follow an observed UI element. No stored pixel coordinates.
    void tap(const Node& n){input(L"tap "+std::to_wstring(n.x)+L" "+std::to_wstring(n.y));}
    void press(const wstring& selector){tap(page.unique(selector));}
    void see(const wstring& expected=L""){
        for(int i=0;i<3;++i){
            page=parseScreen(adb(L"exec-out uiautomator dump /dev/stdout"));
            if(!page.nodes.empty()&&(expected.empty()||page.has(expected)))return;
            pause(380);
        }
        throw Stop{L"Could not verify the Samsung screen. Check for a prompt or a locked screen. Use portrait orientation and English menus, then try again."};
    }
    void choose(const wstring& selector,const wstring& expected=L""){
        press(selector);see(expected);
    }
    bool permission(){
        auto allowed=shell(L"settings --user 0 get secure enabled_notification_listeners | grep -o com.samsung.android.app.routines/ || true");
        return allowed.find(L"com.samsung.android.app.routines/")!=wstring::npos;
    }
    void home(){
        shell(L"am start --user 0 -W -a com.samsung.android.app.routines.action.SETTINGS -p com.samsung.android.app.routines");
        pause(450);see();
        if(page.has(L"routine_detail_name"))choose(L"Navigate up");
        if(!page.has(L"menu_add_routine")&&page.has(L"Discover")&&page.has(L"Modes")){
            for(auto& n:page.nodes)if(n.description==L"Routines"&&n.enabled&&n.x>=0){
                tap(n);see(L"menu_add_routine");break;
            }
        }
        require(page.has(L"menu_add_routine")&&page.has(L"menu_search")&&page.has(L"Modes and Routines"),
            L"Open the Routines tab in Samsung Modes and Routines, finish any welcome screens and retry. Setup will not discard an open editor.");
    }
    void prepare(){
        auto brand=shell(L"getprop ro.product.manufacturer");
        auto model=shell(L"getprop ro.product.model");
        auto api=shell(L"getprop ro.build.version.sdk");
        require(!api.empty()&&api.size()<=3&&api.find_first_not_of(L"0123456789")==wstring::npos,
            L"Could not identify this phone’s Android version.");
        auto label=brand+L" "+model+L" · Android API "+api+L"\n";
        require(_wtoi(api.c_str())>=36,label+L"The current Android app requires Android 16 (API 36) or later. Nothing was changed.");
        auto arch=shell(L"getprop ro.product.cpu.abilist");
        require(arch.find(L"arm64-v8a")!=wstring::npos,label+L"The current APK requires ARM64. Nothing was changed.");
        require(same(brand,L"samsung"),label+L"This phone does not use Samsung Modes and Routines. Automatic setup is not available for this brand. Nothing was changed.");
        require(shell(L"am get-current-user")==L"0",L"Switch to the primary Android user before setup.");
        require(shell(L"pm path --user 0 ca.hacksoft.bridge").find(L"package:")==0,L"Install Hacksoft Android Bridge on the selected phone first.");
        auto route=shell(L"cmd package resolve-activity --brief --user 0 -a com.samsung.android.app.routines.action.SETTINGS -p com.samsung.android.app.routines");
        require(route.find(L"com.samsung.android.app.routines/")!=wstring::npos,label+L"Samsung Modes and Routines is unavailable. Nothing was changed.");
        auto unlocked=[this](){
            auto policy=shell(L"dumpsys window policy | grep 'showing=' || true");
            return policy.find(L"showing=false")!=wstring::npos && policy.find(L"showing=true")==wstring::npos;
        };
        if(!unlocked()){
            progress(label+L"Unlock this phone and keep it in portrait orientation. Setup will continue automatically.");
            for(int i=0;i<75;++i){pause(1200);if(unlocked())return;}
            throw Stop{L"The phone is still locked. Unlock it and try again."};
        }
    }
    void access(){
        if(!permission()){
            progress(L"On your phone, review Notification access for Samsung Modes and Routines. It can read other apps’ notifications too. If you agree, enable it and confirm. Setup waits for your choice.");
            shell(L"am start --user 0 -W -a android.settings.ACTION_NOTIFICATION_LISTENER_SETTINGS");
            for(int i=0;i<80&&!permission();++i)pause(1400);
            require(permission(),L"Samsung needs notification access to run this rule. Setup stopped without granting access.");
            pause(650);
        }
        auto grants=shell(L"dumpsys package ca.hacksoft.bridge | grep 'android.permission.POST_NOTIFICATIONS: granted=true' || true");
        if(grants.empty()){
            progress(L"Allow notifications for Hacksoft Android Bridge on your phone. Setup will continue after you approve.");
            shell(L"am start --user 0 -W -a android.settings.APP_NOTIFICATION_SETTINGS --es android.provider.extra.APP_PACKAGE ca.hacksoft.bridge");
            for(int i=0;i<65&&grants.empty();++i){
                pause(1300);
                grants=shell(L"dumpsys package ca.hacksoft.bridge | grep 'android.permission.POST_NOTIFICATIONS: granted=true' || true");
            }
            require(!grants.empty(),L"Hacksoft Android Bridge needs notifications for the routine. Setup stopped.");
        }
    }
    void searchText(const wstring& phrase){
        // Only hard-coded English labels are used as input, never phone data.
        wstring encoded;
        for(auto c:phrase)encoded+=(c==' '?wstring(L"%s"):wstring(1,c));
        input(L"text "+encoded);
        see(L"search_src_text");
        require(page.field(L"search_src_text",phrase),L"Samsung search did not accept the full text. No routine was saved.");
    }
    // Search checks off-screen entries too. Never create on ambiguous results.
    bool searchRoutines(const wstring& phrase){
        press(L"menu_search");
        see(L"search_src_text");
        searchText(phrase);
        if(page.has(L"routine_main_item_title")||page.has(L"routine_main_item_card_view"))return true;
        require(page.has(L"no_result")&&page.has(L"No results found"),
                L"Could not rule out an existing routine. No new routine was created.");
        for(int i=0;i<3&&page.has(L"search_src_text");++i)choose(L"Navigate up");
        require(page.has(L"menu_add_routine")&&page.has(L"menu_search"),L"Could not return to the routine list. No new routine was created.");
        return false;
    }
    Outcome inspect(){
        // Only open a known automatic rule. A manual routine could run on tap.
        for(const auto& item:page.nodes){
            if(item.id==L"routine_main_item_title"&&same(item.text,rule.name)&&item.automatic&&item.enabled&&item.x>=0){
                tap(item);see(L"routine_detail_name");
                bool ok=page.correctRule(rule)&&page.named(rule);
                choose(L"Navigate up",L"menu_add_routine");
                return ok?Outcome::Already:Outcome::Conflict;
            }
        }
        if(page.named(rule))return Outcome::Possible;
        if(searchRoutines(rule.name)||searchRoutines(rule.phrase))return Outcome::Possible;
        require(!page.named(rule),L"A matching routine appeared. Setup stopped to avoid a duplicate.");
        return Outcome::Created; // both searches confirmed absence, ready to create
    }
    void editorSearch(const wstring& query,const wstring& item){
        press(L"action_search");
        see(L"search_src_text");
        searchText(query);
        choose(item);
    }
    void create(){
        progress(L"Adding the notification condition. Leave Samsung Modes and Routines open. Do not touch the phone during setup.");
        choose(L"menu_add_routine",L"Create routine");
        choose(L"Add what will trigger this routine",L"action_search");
        editorSearch(L"Notification",L"Notification received");
        require(page.has(L"app_selector")&&page.has(L"specific_keywords"),L"Samsung did not show the app and keyword filters. Nothing was saved.");
        choose(L"app_selector",L"menu_search");
        press(L"menu_search");see(L"search_src_text");
        searchText(L"Hacksoft");
        const wchar_t* appName=page.has(L"Hacksoft Android Bridge")?L"Hacksoft Android Bridge":L"Hacksoft Bridge";
        choose(appName,L"selected_view_title");
        require(page.field(L"toolbar_custom_count_text",L"1")&&page.has(appName),L"Could not select only Hacksoft Android Bridge. Nothing was saved.");
        choose(L"done_button",L"specific_keywords");
        require(page.field(L"app_selected_text",appName),L"App filter did not match. Nothing was saved.");
        progress(L"Restricting the trigger to signed hotspot requests from Hacksoft Android Bridge.");
        choose(L"specific_keywords",L"keyword_edit_text");
        input(rule.stop?L"text Stop%ssharing%sapproved":L"text Hotspot%srequest%sapproved");see(L"keyword_edit_text");
        require(page.field(L"keyword_edit_text",rule.phrase),L"Keyword entry failed. Nothing was saved.");
        choose(L"add_delete_keyword_icon",L"done_button");
        choose(L"done_button",L"app_selected_text");
        require(page.field(L"app_selected_text",appName)&&page.field(L"name",rule.phrase),L"Could not confirm both notification filters. Nothing was saved.");
        choose(L"done_button",L"Add what this routine will do");
        progress(rule.stop?L"Setting Mobile Hotspot to Off. Checking the filters and action.":L"Setting Mobile Hotspot to On. Setup will check both filters and the action before saving.");
        choose(L"Add what this routine will do",L"action_search");
        editorSearch(L"Hotspot",L"Mobile Hotspot");
        require(page.has(L"Mobile Hotspot")&&page.has(L"toggle_off")&&page.has(L"toggle_on"),L"The mobile hotspot action is unavailable. Nothing was saved.");
        choose(rule.stop?L"toggle_off":L"toggle_on",L"button1");
        choose(L"button1",L"save_button");
        require(page.correctRule(rule),L"The app, keyword or Mobile Hotspot action did not match. Nothing was saved.");
        choose(L"save_button",L"edit_routine_name");
        press(L"edit_routine_name");input(L"keycombination 113 29");
        input(rule.stop?L"text Hacksoft%sStop%sSharing":L"text Hacksoft%sBridge%sHotspot");see(L"edit_routine_name");
        require(page.field(L"edit_routine_name",rule.name),L"Could not verify the routine name. Check the phone before retrying.");
        progress(L"Saving the routine once and checking the result.");
        press(L"Done");
        see(L"menu_add_routine");
        if(!page.named(rule)){
            require(searchRoutines(rule.name)&&page.named(rule),L"Samsung did not confirm the saved name. Check Routines before retrying.");
        }
    }
    wstring run(){
        prepare();
        bool ready=permission();
        access();
        if(!ready)pause(650);
        wstring result;
        for(auto action:{startRule,stopRule}){
            rule=action;
            progress(wstring(L"Checking Samsung routine: ")+rule.name);
            home();
            auto match=inspect();
            if(match==Outcome::Conflict||match==Outcome::Possible)
                return result+L"Review the existing match for "+rule.name+L" on the phone. No duplicate was created.";
            if(match==Outcome::Created)create();
            result+=wstring(rule.name)+(match==Outcome::Created?L" created. ":L" verified. ");
        }
        return result+L"Keep the bridge tile and notifications enabled.";
    }
};

struct Dialog {
    std::thread job;
    std::atomic<bool> cancel{false},finished{false};
    std::mutex mutex;
    wstring message,shown;
    vector<Device> devices;
    wstring path;
    bool picking=false;
    bool completed=false;
    void say(const wstring& s){std::lock_guard<std::mutex> lock(mutex);message=s;}
    void delay(unsigned ms){
        for(unsigned i=0;i<ms;i+=50){
            if(cancel)throw Stop{L"Canceled"};
            Sleep(50);
        }
    }
    void configure(Device d){
        say(L"Checking Android and the installed apps on "+d.label+L"…");
        Routine task{
            [&](const wstring& command){return runAdb(path,L"-t "+d.transport+L" "+command,cancel);},
            [&](const wstring& s){say(s);},
            [&](unsigned ms){delay(ms);},{}
        };
        say(task.run());
    }
    void start(HWND h,int selected=-1){
        completed=false;cancel=false;finished=false;picking=false;
        EnableWindow(GetDlgItem(h,SETUP_NEXT),FALSE);
        EnableWindow(GetDlgItem(h,SETUP_PHONE),FALSE);
        SetDlgItemText(h,IDCANCEL,L"Cancel");
        SetDlgItemText(h,SETUP_NEXT,L"Working…");
        if(selected<0){
            devices.clear();
            SendDlgItemMessage(h,SETUP_PHONE,CB_RESETCONTENT,0,0);
        }
        say(L"Checking authorized ADB connections…");
        job=std::thread([this,selected]{
            try{
                if(selected>=0)configure(devices.at(selected));
                else {
                    path=adbPath();
                    auto text=wide(runAdb(path,L"devices -l",cancel));
                    devices=parseDevices(text);
                    require(!devices.empty(),text.find(L"unauthorized")!=wstring::npos?
                        L"Unlock the phone and approve USB debugging for this PC if you trust it. Then click Check again.":
                        L"No authorized phone found. Connect the phone by USB with USB debugging on, or connect wireless ADB. Then click Check again.");
                    if(devices.size()==1&&text.find(L"unauthorized")==wstring::npos&&text.find(L"offline")==wstring::npos)configure(devices.front());
                    else {picking=true;say(L"Choose the phone to configure. Only authorized devices appear here. The Bluetooth pairing will stay unchanged.");}
                }
            }catch(const Stop& stop){say(stop.why);}
            catch(...){say(L"Setup could not finish. Check your connection and the Samsung routine list before retrying.");}
            finished=true;
        });
    }
    void tick(HWND h){
        if(completed)return;
        wstring status;
        bool done=finished.load();
        {std::lock_guard<std::mutex> lock(mutex);status=message;}
        if(!cancel&&shown!=status){SetDlgItemText(h,SETUP_INFO,status.c_str());shown=status;}
        if(!done)return;
        job.join();completed=true;
        if(cancel){EndDialog(h,0);return;}
        SendDlgItemMessage(h,SETUP_PHONE,CB_RESETCONTENT,0,0);
        for(auto& d:devices)SendDlgItemMessage(h,SETUP_PHONE,CB_ADDSTRING,0,(LPARAM)d.label.c_str());
        if(!devices.empty())SendDlgItemMessage(h,SETUP_PHONE,CB_SETCURSEL,0,0);
        EnableWindow(GetDlgItem(h,SETUP_PHONE),picking);
        EnableWindow(GetDlgItem(h,SETUP_NEXT),TRUE);
        SetDlgItemText(h,SETUP_NEXT,picking?L"Continue":L"Check again");
        SetDlgItemText(h,IDCANCEL,L"Close");
    }
    ~Dialog(){cancel=true;if(job.joinable())job.join();}
};
INT_PTR CALLBACK procedure(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto d=reinterpret_cast<Dialog*>(GetWindowLongPtr(h,DWLP_USER));
    if(msg==WM_INITDIALOG){
        d=reinterpret_cast<Dialog*>(l);SetWindowLongPtr(h,DWLP_USER,l);
        SendDlgItemMessage(h,SETUP_TITLE,WM_SETFONT,(WPARAM)heading,0);
        BOOL enabled=dark;DwmSetWindowAttribute(h,20,&enabled,sizeof enabled);
        desktop::attach(h);        SetTimer(h,1,100,nullptr);d->start(h);return TRUE;
    }
    if(!d)return FALSE;
    if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
    if(msg==WM_CTLCOLORSTATIC){
        auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,dark?RGB(234,243,251):RGB(17,45,63));return (INT_PTR)background;
    }
    if(msg==WM_TIMER){d->tick(h);return TRUE;}
    if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)){
        if(d->completed)EndDialog(h,0);
        else{d->cancel=true;SetDlgItemText(h,SETUP_INFO,L"Stopping setup…");}
        return TRUE;
    }
    if(msg==WM_COMMAND&&LOWORD(w)==SETUP_NEXT&&d->completed){
        int choice=d->picking?(int)SendDlgItemMessage(h,SETUP_PHONE,CB_GETCURSEL,0,0):-1;
        if(d->picking&&choice<0)return TRUE;
        d->start(h,choice);return TRUE;
    }
    return FALSE;
}
void open(HWND parent){
    static bool openNow=false;
    if(openNow)return;
    openNow=true;
    Dialog dialog;
    DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_SETUP),parent,procedure,(LPARAM)&dialog);
    openNow=false;
}
} // namespace setup
