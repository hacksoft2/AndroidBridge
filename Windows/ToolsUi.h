#pragma once
#include <filesystem>
#include <winhttp.h>
#include <shlobj.h>
#pragma comment(lib,"winhttp")
#pragma comment(lib,"uuid")
namespace toolsUi {
using namespace setup;
using std::to_wstring;
struct Panel {
    HWND h{};
    std::atomic<bool> cancel{false};
    std::future<void> job;
    bool closing=false;
    void text(int id,const wstring& s){SetDlgItemTextW(h,id,s.c_str());}
    void enable(int id,bool on){EnableWindow(GetDlgItem(h,id),on);}
    int index(int id){return (int)SendDlgItemMessage(h,id,CB_GETCURSEL,0,0);}
    void add(int id,const wstring& s){SendDlgItemMessage(h,id,CB_ADDSTRING,0,(LPARAM)s.c_str());}
    void pick(int id,int i){SendDlgItemMessage(h,id,CB_SETCURSEL,i,0);}
    void begin(std::function<void()> task){
        job=std::async(std::launch::async,std::move(task));
    }
    virtual void init()=0;
    virtual void command(int id,int event)=0;
    virtual void finish(const wstring& error)=0;
    virtual void progress(){}
    virtual void poll(){}
    virtual void close(){
        if(!job.valid())EndDialog(h,0);
        else{closing=true;cancel=true;}
    }
    void tick(){
        if(!job.valid()){poll();return;}
        if(job.wait_for(std::chrono::seconds(0))!=std::future_status::ready){progress();return;}
        wstring error;
        try{job.get();}
        catch(const Stop& e){error=e.why;}
        catch(...){error=L"Unable to complete this action. Check the device and file path.";}
        if(closing)EndDialog(h,0);else finish(error);
    }
    static INT_PTR CALLBACK proc(HWND wnd,UINT msg,WPARAM w,LPARAM l){
        auto p=(Panel*)GetWindowLongPtr(wnd,DWLP_USER);
        try{
            if(msg==WM_INITDIALOG){
                p=(Panel*)l;p->h=wnd;SetWindowLongPtr(wnd,DWLP_USER,l);
                BOOL on=dark;DwmSetWindowAttribute(wnd,20,&on,sizeof on);
                SetTimer(wnd,1,120,nullptr);p->init();desktop::attach(wnd);return TRUE;
            }
            if(!p)return FALSE;
            if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
            if(msg==WM_CTLCOLORSTATIC){
                auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);
                SetTextColor(dc,dark?RGB(234,243,251):RGB(17,45,63));return (INT_PTR)background;
            }
            if(msg==WM_TIMER){p->tick();return TRUE;}
            if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)){p->close();return TRUE;}
            if(msg==WM_COMMAND&&!p->job.valid()){p->command(LOWORD(w),HIWORD(w));return TRUE;}
        }catch(const Stop& e){if(p)p->finish(e.why);}
        catch(...){if(p)p->finish(L"Could not complete the action.");}
        return FALSE;
    }
    void show(HWND owner,int id){
        DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(id),owner,proc,(LPARAM)this);
        if(job.valid()){cancel=true;job.wait();}
    }
    virtual ~Panel()=default;
};
wstring guid(){
    GUID id{};wchar_t buf[40]{};
    require(SUCCEEDED(CoCreateGuid(&id))&&StringFromGUID2(id,buf,40),L"Cannot make a unique filename.");
    return buf;
}
}
namespace pairing {
using namespace toolsUi;
struct Pair:Panel {
    bool paired=false;
    void init()override{
        SendDlgItemMessage(h,PC_CODE,EM_SETLIMITTEXT,6,0);
        SendDlgItemMessage(h,PC_ADDRESS,EM_SETLIMITTEXT,100,0);
    }
    void command(int id,int event)override{
        if(id!=PC_GO||event!=BN_CLICKED||paired)return;
        wchar_t address[110]{},digits[8]{};
        GetDlgItemTextW(h,PC_ADDRESS,address,110);GetDlgItemTextW(h,PC_CODE,digits,8);
        auto host=tidy(address);
        require(mirror::validAddress(host),L"Enter the pairing IP and port shown beside the code.");
        require(wcslen(digits)==6&&wcsspn(digits,L"0123456789")==6,L"Enter all six digits.");
        string secret;for(int i=0;i<6;++i)secret+=(char)digits[i];
        secret+='\n';SecureZeroMemory(digits,sizeof digits);text(PC_CODE,L"");
        enable(PC_GO,false);enable(PC_ADDRESS,false);enable(PC_CODE,false);
        text(PC_STATUS,L"Pairing with Android…");
        begin([this,host,secret]() mutable {
            auto response=runAdb(adbPath(),L"pair "+host,cancel,30000,true,secret);
            SecureZeroMemory(secret.data(),secret.size());
            require(response.find("Successfully paired")!=string::npos,L"Pairing failed. Check the temporary port and get a fresh code from the phone.");
        });
        SecureZeroMemory(secret.data(),secret.size());
    }
    void finish(const wstring& error)override{
        paired=error.empty();
        text(PC_STATUS,paired?L"Paired. Close this window to refresh Wireless. Use the connection port from Wireless debugging if needed.":error);
        for(int id:{PC_ADDRESS,PC_CODE,PC_GO})enable(id,!paired);
    }
};
bool open(HWND parent){Pair p;p.show(parent,IDD_PAIRCODE);return p.paired;}
}
namespace crashes {
using namespace toolsUi;
using Reports=std::map<wstring,wstring>;
Reports parse(const wstring& text){
    Reports reports;
    std::wistringstream lines(text);
    wstring app,block,line;
    auto save=[&]{if(!app.empty()&&!block.empty())reports[app]=block;app.clear();block.clear();};
    while(std::getline(lines,line)){
        if(line.find(L"FATAL EXCEPTION:")!=wstring::npos||line.find(L"*** *** ***")!=wstring::npos)save();
        for(auto tag:{L"Process: ",L"Cmdline: "}){
            auto pos=line.find(tag);
            if(pos==wstring::npos)continue;
            auto name=tidy(line.substr(pos+wcslen(tag)));name=name.substr(0,name.find_first_of(L", \t"));
            if(name.empty()||name.size()>200)continue;
            if(!app.empty()&&app!=name)save();
            app=name;
        }
        block+=tidy(line)+L"\r\n";
    }
    save();return reports;
}
struct Crash:Panel {
    Device target;
    wstring raw;
    Reports reports;
    void init()override{
        begin([this]{raw=wide(runAdb(adbPath(),L"-t "+target.transport+L" logcat -b crash -d -t 1500 -v threadtime",cancel));});
    }
    void display(){
        int idx=index(CR_APP);
        auto item=reports.begin();
        if(idx>0)std::advance(item,idx-1);
        text(CR_VIEW,idx>0?item->second:raw);
    }
    void command(int id,int event)override{if(id==CR_APP&&event==CBN_SELCHANGE)display();}
    void finish(const wstring& error)override{
        if(!error.empty()){text(CR_INFO,error);return;}
        reports=parse(raw);add(CR_APP,L"All recent crash messages");
        for(auto& entry:reports)add(CR_APP,entry.first);
        pick(CR_APP,0);display();
        text(CR_INFO,raw.empty()?L"No crash messages available.":L"Select a process for its latest recognized crash. The full view includes up to 1,500 recent entries.");
    }
};
void open(HWND parent,const Device& target){Crash c;c.target=target;c.show(parent,IDD_CRASH);}
}

namespace installer {
using namespace toolsUi;
namespace fs=std::filesystem;
struct Internet {
    HINTERNET value;
    ~Internet(){if(value)WinHttpCloseHandle(value);}
};
constexpr DWORD sizeWanted=8188601;
bool verified(vector<BYTE>& data){
    if(data.size()!=sizeWanted)return false;
    constexpr array<BYTE,32> digest={0x89,0xd1,0x08,0x36,0x0a,0x3b,0xf2,0x92,0x4d,0x3b,0xea,0x83,0x72,0x39,0xed,0xac,
        0xcc,0x22,0xfd,0x6f,0xf5,0xbe,0xfd,0x37,0x87,0xc4,0x34,0x8a,0x9f,0xe4,0xf0,0x9d};
    return sha(data.data(),(ULONG)data.size())==digest;
}
vector<BYTE> fetch(const std::atomic<bool>& cancel,std::atomic<DWORD>& received,
        const wchar_t* host,const wchar_t* path,DWORD expected,const wchar_t* failure){
    Internet session{WinHttpOpen(L"HacksoftBridge/1",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
    require(session.value&&WinHttpSetTimeouts(session.value,8000,8000,12000,12000),failure);
    Internet connection{WinHttpConnect(session.value,host,INTERNET_DEFAULT_HTTPS_PORT,0)};
    require(connection.value!=nullptr,failure);
    Internet request{WinHttpOpenRequest(connection.value,L"GET",path,nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE)};
    DWORD status=0,len=sizeof status;
    require(request.value&&WinHttpSendRequest(request.value,nullptr,0,nullptr,0,0,0)&&
        WinHttpReceiveResponse(request.value,nullptr)&&WinHttpQueryHeaders(request.value,
        WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&len,nullptr)&&status==200,failure);
    vector<BYTE> data(expected+1);
    DWORD total=0;
    while(total<data.size()){
        DWORD got=0;
        require(!cancel&&WinHttpReadData(request.value,data.data()+total,std::min<DWORD>(65536,(DWORD)data.size()-total),&got),failure);
        if(!got)break;
        total+=got;received=total;
    }
    data.resize(total);
    return data;
}
vector<BYTE> download(const std::atomic<bool>& cancel,std::atomic<DWORD>& received){
    auto data=fetch(cancel,received,L"dl.google.com",L"/android/repository/platform-tools_r37.0.3-win.zip",sizeWanted,
        L"Could not download Platform-Tools from Google. Check your Internet connection and try again.");
    require(verified(data),L"Google archive verification failed. The active tools are unchanged.");
    return data;
}
void unpack(const fs::path& dir,const vector<BYTE>& data,const std::atomic<bool>& cancel){
    auto file=dir/L"tools.zip";
    Handle dest;
    dest.h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    DWORD written=0;
    require(dest.h!=INVALID_HANDLE_VALUE&&WriteFile(dest.h,data.data(),(DWORD)data.size(),&written,nullptr)&&
        written==data.size(),L"Cannot save the download. Check available disk space.");
    dest.close();
    wchar_t sys[MAX_PATH]{};GetSystemDirectoryW(sys,MAX_PATH);
    runAdb(wstring(sys)+L"\\tar.exe",L"-xf \""+file.wstring()+L"\" -C \""+dir.wstring()+L"\"",cancel,45000);
    fs::remove(file);
}
void extract(const fs::path& dir,const vector<BYTE>& data,const std::atomic<bool>& cancel){
    unpack(dir,data,cancel);
    for(auto name:{L"adb.exe",L"fastboot.exe",L"AdbWinApi.dll",L"AdbWinUsbApi.dll",L"NOTICE.txt"})
        require(fs::is_regular_file(dir/L"platform-tools"/name),L"Platform-Tools extraction failed.");
    auto info=runAdb((dir/L"platform-tools"/L"adb.exe").wstring(),L"version",cancel);
    require(info.find("37.0.3")!=string::npos,L"ADB did not report the expected version.");
}
constexpr DWORD screenSize=11573683;
bool verifiedScreen(vector<BYTE>& data){
    constexpr array<BYTE,32> digest={0xf5,0xf7,0x0e,0xd1,0xf7,0xfa,0x09,0x57,0x7f,0x1b,0x6d,0x79,0x74,0x36,0x23,0xbf,0xd5,0x2f,0x32,0x5c,0x5e,0x4d,0x3c,0x37,0xee,0xc6,0x77,0x1d,0x82,0x34,0xe0,0xfa};
    return data.size()==screenSize&&sha(data.data(),screenSize)==digest;
}
wstring installScreen(const fs::path& root,const std::atomic<bool>& cancel,std::atomic<DWORD>& received){
    auto dest=root/mirror::scrcpyFolder;
    auto exe=(dest/L"scrcpy.exe").wstring();
    if(mirror::validScrcpy(exe))return exe;
    require(!fs::exists(dest),L"The scrcpy folder is incomplete. Rename it or browse to another copy.");
    auto data=fetch(cancel,received,L"github.com",L"/Genymobile/scrcpy/releases/download/v5.2/scrcpy-win64-v5.2.zip",
        screenSize,L"Could not download scrcpy from GitHub. Check your Internet connection and try again.");
    require(verifiedScreen(data),L"The scrcpy download failed verification. Your selection is unchanged.");
    auto stage=root/guid();
    require(!cancel&&fs::create_directories(stage),L"Cannot create the scrcpy folder.");
    std::error_code ec;
    try{
        unpack(stage,data,cancel);
        auto dir=stage/mirror::scrcpyFolder;
        for(auto name:{L"scrcpy.exe",L"scrcpy-server",L"SDL3.dll"})
            require(fs::is_regular_file(dir/name),L"Could not extract the scrcpy files.");
        auto version=runAdb((dir/L"scrcpy.exe").wstring(),L"--version",cancel);
        require(!cancel&&version.find("scrcpy 5.2")!=string::npos,L"Cannot confirm the scrcpy version.");
        fs::rename(dir,dest);
    }catch(...){fs::remove_all(stage,ec);throw;}
    fs::remove(stage,ec);
    return exe;
}
struct ScreenInstall:Panel {
    std::atomic<DWORD> received{0};
    wstring installed;
    void init()override{begin([this]{installed=installScreen(managedRoot(),cancel,received);});}
    void command(int,int)override{}
    void progress()override{
        auto n=received.load();
        text(SC_PROGRESS,closing?L"Canceling…":n>=screenSize?L"Checking and extracting scrcpy…":
            L"Downloading scrcpy from Genymobile on GitHub…  "+to_wstring(n*100/screenSize)+L"%");
    }
    void finish(const wstring& error)override{
        if(error.empty())EndDialog(h,IDOK);
        else{text(SC_PROGRESS,error);text(IDCANCEL,L"Close");}
    }
};
struct ScreenChoice {
    wstring selected;
    void refresh(HWND h){
        auto path=selected.empty()?mirror::automaticScrcpy():selected;
        SetDlgItemTextW(h,SC_CAPTION,!path.empty()&&!mirror::validScrcpy(path)?L"scrcpy · File unavailable":
            selected.empty()?L"Screen mirroring · scrcpy (automatic)":L"Screen mirroring · scrcpy (selected)");
        SetDlgItemTextW(h,SC_PATH,path.empty()?L"No scrcpy.exe found. Browse or install scrcpy.":path.c_str());
        SetDlgItemTextW(h,SC_INSTALL,mirror::validScrcpy(mirror::managedScrcpy())?L"Use installed 5.2":L"Install scrcpy 5.2");
        EnableWindow(GetDlgItem(h,SC_AUTO),!selected.empty());
    }
    void load(HWND h){selected=mirror::read(mirror::scrcpyKey);refresh(h);}
    void save(){
        if(selected==mirror::read(mirror::scrcpyKey))return;
        require(selected.empty()||mirror::validScrcpy(selected),L"Select an available local scrcpy.exe.");
        require(mirror::write(mirror::scrcpyKey,selected),L"Could not save the scrcpy path.");
    }
    bool handle(HWND h,int id,int event){
        if(event!=BN_CLICKED)return false;
        if(id==SC_AUTO)selected.clear();
        else if(id==SC_PICK){
            wchar_t file[1024]{};
            OPENFILENAMEW pick{sizeof pick};pick.hwndOwner=h;pick.lpstrFile=file;pick.nMaxFile=1024;
            pick.lpstrFilter=L"scrcpy.exe\0scrcpy.exe\0\0";pick.lpstrTitle=L"Choose scrcpy.exe";
            pick.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
            if(!GetOpenFileNameW(&pick))return true;
            require(mirror::validScrcpy(file),L"Select a local file named scrcpy.exe.");
            selected=file;
        }else if(id==SC_INSTALL){
            ScreenInstall page;page.show(h,IDD_GETSCRCPY);
            if(!page.closing&&!page.installed.empty())selected=page.installed;
        }else return false;
        refresh(h);return true;
    }
};
void installPlatformTools(const std::atomic<bool>& cancel,std::atomic<DWORD>& received){
    auto data=download(cancel,received);
    auto id=guid();auto dir=fs::path(managedRoot())/id;
    require(fs::create_directories(dir),L"Cannot create a private Platform-Tools directory.");
    try{
        extract(dir,data,cancel);
        require(!cancel&&preferences::write(L"ToolsVersion",id),L"Could not activate Platform-Tools.");
    }catch(...){
        std::error_code ec;fs::remove_all(dir,ec);throw;
    }
}
struct Install:Panel {
    std::atomic<DWORD> received{0};
    void refresh(){
        auto copy=managedAdb(),sdk=sdkAdb();
        text(IN_INFO,!copy.empty()?copy:!sdk.empty()?sdk:L"No SDK Platform-Tools detected.");
        enable(IN_RESET,!sdk.empty()&&!copy.empty());
        text(IN_GO,copy.empty()?L"Install Platform-Tools":L"Reinstall Platform-Tools");
        enable(IN_GO,IsDlgButtonChecked(h,IN_ACCEPT)==BST_CHECKED);
    }
    void init()override{
        refresh();
        text(IN_STATE,L"Use your current SDK or install a private copy. You can skip setup to use Bluetooth only.");
    }
    void command(int id,int event)override{
        if(event!=BN_CLICKED)return;
        if(id==IN_ACCEPT)refresh();
        if(id==IN_TERMS)ShellExecuteW(h,L"open",L"https://developer.android.com/studio/terms",nullptr,nullptr,SW_SHOWNORMAL);
        if(id==IN_RESET){
            require(!sdkAdb().empty()&&preferences::clearTools(),L"Could not select the existing SDK.");
            refresh();text(IN_STATE,L"New ADB commands will use the existing SDK.");
        }
        if(id!=IN_GO||IsDlgButtonChecked(h,IN_ACCEPT)!=BST_CHECKED)return;
        for(int control:{IN_GO,IN_RESET,IN_ACCEPT})enable(control,false);
        received=0;
        begin([this]{
            installPlatformTools(cancel,received);
        });
    }
    void progress()override{
        auto n=received.load();
        text(IN_STATE,closing?L"Canceling…":n>=sizeWanted?L"Checking and extracting Platform-Tools…":
             L"Downloading from Google…  "+to_wstring(n*100/sizeWanted)+L"%");
    }
    void finish(const wstring& error)override{
        enable(IN_ACCEPT,true);CheckDlgButton(h,IN_ACCEPT,BST_UNCHECKED);
        refresh();text(IN_STATE,error.empty()?L"Installed. New ADB commands will use the verified copy. Connect a phone and approve debugging.":error);
    }
};
void open(HWND parent){Install i;i.show(parent,IDD_INSTALL);}
}

namespace folders {
using namespace toolsUi;
namespace fs=std::filesystem;
wstring defaultDir(bool image){
    PWSTR raw=nullptr;
    require(SUCCEEDED(SHGetKnownFolderPath(image?FOLDERID_Pictures:FOLDERID_Downloads,0,nullptr,&raw)),
        L"Cannot find the Windows folder. Select a local folder in Settings.");
    fs::path path(raw);CoTaskMemFree(raw);
    if(image)path/=L"ADB Screenshots";
    return path.wstring();
}
wstring key(bool image){return image?L"ScreenshotFolder":L"LogFolder";}
wstring dir(bool image){
    auto path=preferences::read(key(image));
    if(!path.empty())return path;
    return defaultDir(image);
}
void ensure(const wstring& path){
    require(!path.empty()&&!PathIsRelativeW(path.c_str())&&!PathIsUNCW(path.c_str())&&path.size()<1900,
        L"Select a local folder for this Windows account.");
    std::error_code ec;
    fs::create_directories(path,ec);
    require(!ec&&fs::is_directory(path,ec),L"Cannot open the selected folder. Check Settings.");
}
wstring newFile(bool image,bool kernel=false){
    SYSTEMTIME t{};GetLocalTime(&t);
    wchar_t name[110]{};
    swprintf_s(name,L"%s-%04u%02u%02u-%02u%02u%02u-%03u.%s",
        image?L"ADB-Screenshot":kernel?L"Dmesg":L"Android",t.wYear,t.wMonth,t.wDay,
        t.wHour,t.wMinute,t.wSecond,t.wMilliseconds,image?L"png":L"log");
    return (fs::path(dir(image))/name).wstring();
}
wstring inbox(){
    auto value=preferences::read(L"ReceiveFolder");
    return value.empty()?defaultDir(false):value;
}
bool pickFolder(HWND h,wstring& path,const wchar_t* title=nullptr){
        struct Apartment{
            HRESULT result=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
            ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
        } apartment;
        ComPtr<IFileOpenDialog> picker;
        const auto error=L"Cannot open the Windows folder picker.";
        require(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&picker))),error);
        FILEOPENDIALOGOPTIONS flags{};
        require(SUCCEEDED(picker->GetOptions(&flags))&&SUCCEEDED(picker->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR)),error);
        ComPtr<IShellItem> item;
        if(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item))))picker->SetFolder(item.Get());
        item.Reset();
        if(title){picker->SetTitle(title);picker->SetOkButtonLabel(L"Receive here");}
        if(picker->Show(h)!=S_OK)return false;
        PWSTR raw=nullptr;
        require(SUCCEEDED(picker->GetResult(&item))&&SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&raw)),error);
        wstring next(raw);CoTaskMemFree(raw);ensure(next);path=next;return true;
    }

struct Settings:Panel {
    installer::ScreenChoice screen;
    wstring shot,log,receive,ssid,detected;
    vector<wstring> wifiProfiles;
    void profiles(const wstring& preference){
        SendDlgItemMessage(h,FL_WIFI,CB_RESETCONTENT,0,0);
        auto fallback=ssid.empty()?mirror::read(L"WiFi"):ssid;
        add(FL_WIFI,fallback.empty()?L"Automatic":L"Automatic  ·  "+fallback);
        add(FL_WIFI,L"Turn on phone hotspot only");
        mirror::Wifi wifi;
        wifiProfiles.clear();
        for(auto& row:wifi.profiles)
            if(std::find(wifiProfiles.begin(),wifiProfiles.end(),row.second)==wifiProfiles.end())wifiProfiles.push_back(row.second);
        if(preference.find(L"profile:")==0&&std::find(wifiProfiles.begin(),wifiProfiles.end(),preference.substr(8))==wifiProfiles.end())
            wifiProfiles.push_back(preference.substr(8));
        int choice=preference==L"off"?1:0;
        for(size_t i=0;i<wifiProfiles.size();++i){
            add(FL_WIFI,wifiProfiles[i]);
            if(preference==L"profile:"+wifiProfiles[i])choice=(int)i+2;
        }
        pick(FL_WIFI,choice);
    }
    void updateReturn(){
        bool enabled=index(FL_WIFI)!=1;
        enable(RETURN_WIFI,enabled);enable(RETURN_ADB,enabled);
        enable(RETURN_AWAY,enabled&&startup::checked(h,RETURN_WIFI));
    }
    void setReturn(recovery::Options opts){
        CheckDlgButton(h,RETURN_WIFI,opts.wifi?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(h,RETURN_ADB,opts.adb?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(h,RETURN_AWAY,opts.away?BST_CHECKED:BST_UNCHECKED);
        updateReturn();
    }
    void display(){text(FL_SHOT,shot);text(FL_LOG,log);text(FL_INBOX,receive);}
    void init()override{
        screen.load(h);shot=dir(true);log=dir(false);receive=inbox();display();
        add(FL_THEME,L"Follow system");add(FL_THEME,L"Dark");add(FL_THEME,L"Light");
        pick(FL_THEME,themePreference());
        ssid=connectivity::cachedName();profiles(connectivity::preferred());setReturn(recovery::Options::load());
        startup::load(h,FL_STARTUP,index(FL_WIFI)!=1);
    }
    void choose(wstring& path){if(pickFolder(h,path))display();}
    void command(int id,int event)override{
        if(screen.handle(h,id,event))return;
        if((id==FL_WIFI&&event==CBN_SELCHANGE)||id==FL_STARTUP||id==START_HOTSPOT||id==RETURN_WIFI){
            updateReturn();
            startup::update(h,FL_STARTUP,index(FL_WIFI)!=1);return;
        }
        if(event!=BN_CLICKED)return;
        if(id==FL_SETUP){
            onboarding::open(h);screen.load(h);
            startup::load(h,FL_STARTUP,index(FL_WIFI)!=1);
        }
        if(id==FL_DETECT){
            detected.clear();text(FL_STATUS,L"Reading only the configured Wi-Fi name from the authorized Android phone…");
            for(int ctrl:{FL_DETECT,FL_WIFI,FL_SAVE,FL_SETUP,FL_PICK_SHOT,FL_PICK_LOG,FL_PICK_INBOX,FL_THEME,SC_PICK,SC_INSTALL,SC_AUTO,FL_DEFAULT,FL_STARTUP,START_HOTSPOT,START_ADB,RETURN_WIFI,RETURN_ADB,RETURN_AWAY})enable(ctrl,false);
            begin([this]{detected=connectivity::singlePhoneName(cancel);});return;
        }
        if(id==FL_PICK_SHOT)choose(shot);
        if(id==FL_PICK_LOG)choose(log);
        if(id==FL_PICK_INBOX)choose(receive);
        if(id==FL_DEFAULT){screen.selected.clear();screen.refresh(h);shot=defaultDir(true);log=defaultDir(false);receive=defaultDir(false);pick(FL_THEME,0);display();ssid.clear();profiles(L"");
            setReturn({});CheckDlgButton(h,START_HOTSPOT,BST_UNCHECKED);startup::update(h,FL_STARTUP,true);
        }
        if(id==FL_SAVE){
            ensure(shot);ensure(log);ensure(receive);screen.save();
            auto profileIndex=index(FL_WIFI);
            if(profileIndex>=0){
                mirror::write(L"Phone SSID",ssid);
                mirror::write(L"Hotspot choice",profileIndex==0?L"":profileIndex==1?L"off":L"profile:"+wifiProfiles.at(profileIndex-2));
                connectivity::nextProbe=0;
            }
            require(preferences::write(L"ReceiveFolder",receive==defaultDir(false)?L"":receive),L"Could not save the receiving folder.");
            startup::commit(h,FL_STARTUP,profileIndex!=1);
            recovery::Options{profileIndex!=1&&startup::checked(h,RETURN_WIFI),
                profileIndex!=1&&startup::checked(h,RETURN_ADB),startup::checked(h,RETURN_AWAY)}.save();
            for(bool image:{true,false}){
                auto value=image?shot:log;
                if(value==defaultDir(image))value.clear();
                require(preferences::write(key(image),value),L"Windows could not save the folder preference.");
            }
            save(L"Theme",DWORD(index(FL_THEME)));
            EndDialog(h,1);
            theme();
        }
    }
    void finish(const wstring& error)override{
        for(int ctrl:{FL_DETECT,FL_WIFI,FL_SAVE,FL_SETUP,FL_PICK_SHOT,FL_PICK_LOG,FL_PICK_INBOX,FL_THEME,SC_PICK,SC_INSTALL,SC_AUTO,FL_DEFAULT,FL_STARTUP})enable(ctrl,true);
        screen.refresh(h);updateReturn();
        startup::update(h,FL_STARTUP,index(FL_WIFI)!=1);
        if(!error.empty()){text(FL_STATUS,error);return;}
        ssid=detected;profiles(L"");updateReturn();startup::update(h,FL_STARTUP,true);
        text(FL_STATUS,L"Phone hotspot name detected. Select Save to use it for future requests. Windows manages the password.");
    }
};
void open(HWND owner){Settings panel;panel.show(owner,IDD_FOLDERS);}
}
namespace fileTools {
using namespace toolsUi;
struct Item{wstring name;bool folder;};
bool validName(const wstring& name){
    if(name.empty()||name==L"."||name==L".."||name.size()>255||tidy(name)!=name||
       name.find_first_of(L"/\\\":*?<>|")!=wstring::npos||name.back()==L'.')return false;
    for(auto c:name)if(c<32)return false;
    return true;
}
wstring quote(const wstring& name){
    wstring out=L"'";
    for(auto c:name)if(c==L'\'')out+=L"'\\''";else out+=c;
    return out+L"'";
}
vector<Item> parseList(const wstring& data){
    vector<Item> items;
    std::wistringstream rows(data);wstring line;
    while(std::getline(rows,line,L'\0')){
        if(line.size()<2||(line[0]!=L'D'&&line[0]!=L'F'))continue;
        auto name=line.substr(1);
        if(validName(name))items.push_back({name,line[0]==L'D'});
    }
    std::stable_sort(items.begin(),items.end(),[](const Item& a,const Item& b){return a.folder>b.folder;});
    return items;
}
wstring lookup(const wstring& data,const wstring& prefix){
    std::wistringstream lines(data);wstring line;
    while(std::getline(lines,line)){
        line=tidy(line);if(line.find(prefix)==0)return tidy(line.substr(prefix.size()));
    }
    return L"?";
}
wstring overview(const wstring& data){
    std::wistringstream lines(data);wstring model,version,api,disk;
    std::getline(lines,model);std::getline(lines,version);std::getline(lines,api);std::getline(lines,disk);
    std::wistringstream parts(disk);wstring volume;ULONGLONG total=0,used=0,freeSpace=0;
    parts>>volume>>total>>used>>freeSpace;
    auto level=lookup(data,L"level:"),status=lookup(data,L"status:");
    wstring result=tidy(model)+L"    ·    Android "+tidy(version)+L" (API "+tidy(api)+L")\r\nBattery "+level+L"%";
    if(status==L"2")result+=L" (charging)";
    if(total)result+=L"    ·    Data storage "+to_wstring(freeSpace/1048576)+L" GiB free of "+to_wstring(total/1048576)+L" GiB";
    return result;
}
wstring listing(const wstring& dir){
    // NUL delimiters preserve the identity of entries with spaces or line breaks.
    return L"shell cd "+quote(dir)+LR"( && for f in .[!.]* ..?* *; do [ -L \"$f\" ] && continue; if [ -d \"$f\" ]; then printf 'D%s\000' \"$f\"; elif [ -f \"$f\" ]; then printf 'F%s\000' \"$f\"; fi; done; true)";
}
void savePng(const wstring& file,const string& data){
    require(data.size()>24&&data.compare(0,8,"\x89PNG\r\n\x1a\n")==0,L"Android did not return a PNG image.");
    Handle out;out.h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    require(out.h!=INVALID_HANDLE_VALUE,L"Choose a new file in a writable folder.");
    DWORD bytes=0;
    if(!WriteFile(out.h,data.data(),(DWORD)data.size(),&bytes,nullptr)||bytes!=data.size()){
        out.close();DeleteFileW(file.c_str());throw Stop{L"Cannot save the screenshot. Check disk space."};
    }
}
struct DevicePanel:Panel {
    vector<Device> list;
    vector<Item> items,next;
    wstring dir=L"/sdcard/",info,listingText,result;
    int action=0;
    void buttons(){
        bool idle=!job.valid();bool ready=idle&&index(DT_DEVICE)>=0;
        enable(DT_DEVICE,idle);enable(DT_SCAN,idle);
        for(int id:{DT_LIST,DT_PUSH,DT_SHOT})enable(id,ready);
        enable(DT_UP,ready&&dir!=L"/sdcard/");
        auto n=(int)SendDlgItemMessage(h,DT_LIST,LB_GETCURSEL,0,0);
        enable(DT_PULL,ready&&n>=0);
        text(DT_PULL,n>=0&&items.at(n).folder?L"Open folder":L"Copy to PC…");
    }
    void init()override{
        SendDlgItemMessage(h,DT_TITLE,WM_SETFONT,(WPARAM)heading,0);
        SendDlgItemMessage(h,DT_LIST,LB_SETHORIZONTALEXTENT,1500,0);
        scan();
    }
    void scan(){
        action=DT_SCAN;
        text(DT_STATUS,L"Finding authorized devices…");
        begin([this]{listingText=wide(runAdb(adbPath(),L"devices -l",cancel));});
        buttons();
    }
    wstring pathFor(int id,const wstring& name){
        wchar_t buf[2048]{};wcscpy_s(buf,name.c_str());
        OPENFILENAMEW f{};f.lStructSize=sizeof f;f.hwndOwner=h;f.lpstrFile=buf;f.nMaxFile=2048;
        f.Flags=OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        f.lpstrFilter=L"All files\0*.*\0";
        if(id==DT_PUSH){f.Flags|=OFN_FILEMUSTEXIST;if(!GetOpenFileNameW(&f))return {};}
        else if(!GetSaveFileNameW(&f))return {};
        require(!PathIsUNCW(buf)&&!PathIsRelativeW(buf)&&!wcschr(buf,L'"'),L"Select a local file.");
        if(id!=DT_PUSH)require(GetFileAttributesW(buf)==INVALID_FILE_ATTRIBUTES,L"Choose a new filename. Existing files are never overwritten.");
        return buf;
    }
    void run(int id,const wstring& local={},const wstring& name={}){
        auto i=index(DT_DEVICE);if(i<0)return;
        action=id;result.clear();info.clear();next.clear();
        auto prefix=L"-t "+list.at(i).transport+L" ";
        text(DT_STATUS,id==DT_DEVICE?L"Reading device…":L"Working…");
        begin([this,prefix,local,name,id]{
            auto adb=adbPath();
            auto call=[&](const wstring& args,DWORD limit=20000){return runAdb(adb,prefix+args,cancel,limit);};
            if(id==DT_SHOT){
                savePng(local,call(L"exec-out screencap -p",45000));result=L"Screenshot saved to "+local;return;
            }
            auto remote=dir+name;
            if(id==DT_PULL){
                auto temp=local+L".hb-"+guid();
                try{
                    call(L"pull \""+remote+L"\" \""+temp+L"\"",900000);
                    require(MoveFileW(temp.c_str(),local.c_str())!=FALSE,L"Cannot save the file. Check the destination.");
                }catch(...){DeleteFileW(temp.c_str());throw;}
                result=L"Copied to "+local;return;
            }
            if(id==DT_PUSH){
                auto temp=dir+L".hb-"+guid();
                auto from=quote(temp),dest=quote(remote);
                try{
                    call(L"push \""+local+L"\" \""+temp+L"\"",900000);
                    call(L"shell [ ! -e "+dest+L" ] && mv -n "+from+L" "+dest+L" && [ ! -e "+from+L" ]");
                }catch(...){
                    try{std::atomic<bool> cleanup{false};runAdb(adb,prefix+L"shell rm -f "+from,cleanup,4000);}catch(...){}
                    throw Stop{L"Copy failed. Check the connection, permissions and whether this filename already exists."};
                }
                result=L"Copied to "+remote;
            }
            if(id==DT_DEVICE)info=overview(wide(call(L"shell getprop ro.product.model; getprop ro.build.version.release; getprop ro.build.version.sdk; df -k /data | tail -1; dumpsys battery | head -40")));
            next=parseList(wide(call(listing(dir),45000)));
        });
        buttons();
    }
    void load(const wstring& folder){
        dir=folder;items.clear();SendDlgItemMessage(h,DT_LIST,LB_RESETCONTENT,0,0);
        text(DT_PATH,dir);run(DT_DEVICE);
    }
    void finish(const wstring& error)override{
        if(action==DT_SCAN){
            int old=index(DT_DEVICE);
            auto prior=old<0?L"":list.at(old).transport;
            list.clear();SendDlgItemMessage(h,DT_DEVICE,CB_RESETCONTENT,0,0);
            text(DT_INFO,L"");text(DT_PATH,L"Shared storage");items.clear();SendDlgItemMessage(h,DT_LIST,LB_RESETCONTENT,0,0);
            if(error.empty()){
                list=parseDevices(listingText);int choice=-1;
                for(size_t i=0;i<list.size();++i){
                    add(DT_DEVICE,list[i].label);
                    if(prior==list[i].transport||(prior.empty()&&list.size()==1))choice=(int)i;
                }
                pick(DT_DEVICE,choice);
                if(choice>=0){load(L"/sdcard/");return;}
                text(DT_STATUS,list.empty()?L"Connect a phone and approve debugging, then refresh.":L"Select an authorized device.");
            }
        }else{
            if(!info.empty())text(DT_INFO,info);
            if(error.empty()&&(action==DT_DEVICE||action==DT_PUSH)){
                items=std::move(next);SendDlgItemMessage(h,DT_LIST,LB_RESETCONTENT,0,0);
                for(auto& it:items){
                    auto row=it.folder?L"[Folder]   "+it.name:L"              "+it.name;
                    SendDlgItemMessage(h,DT_LIST,LB_ADDSTRING,0,(LPARAM)row.c_str());
                }
            }
            if(error.empty())text(DT_STATUS,result.empty()?L"Double-click a folder to open it. Copy one file at a time. Existing files are kept.":result);
        }
        if(!error.empty())text(DT_STATUS,error);buttons();
    }
    void command(int id,int event)override{
        if(id==DT_SCAN){scan();return;}
        if(id==DT_DEVICE&&event==CBN_SELCHANGE){text(DT_INFO,L"");load(L"/sdcard/");return;}
        if(id==DT_FOLDER){
            auto path=folders::dir(true);folders::ensure(path);
            require((INT_PTR)ShellExecuteW(h,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL)>32,L"Could not open screenshot folder.");
            return;
        }
        if(index(DT_DEVICE)<0)return;
        if(id==DT_UP&&dir!=L"/sdcard/"){load(dir.substr(0,dir.rfind(L'/',dir.size()-2)+1));return;}
        if(id==DT_LIST&&event==LBN_SELCHANGE){buttons();return;}
        if(id==DT_PULL||(id==DT_LIST&&event==LBN_DBLCLK)){
            int i=(int)SendDlgItemMessage(h,DT_LIST,LB_GETCURSEL,0,0);if(i<0)return;
            auto it=items.at(i);
            if(it.folder){load(dir+it.name+L"/");return;}
            auto path=pathFor(DT_PULL,it.name);if(!path.empty())run(DT_PULL,path,it.name);
        }
        if(id==DT_SHOT){
            folders::ensure(folders::dir(true));
            run(id,folders::newFile(true));return;
        }
        if(id==DT_PUSH){
            auto local=pathFor(id,L"");if(local.empty())return;
            auto name=wstring(PathFindFileNameW(local.c_str()));
            require(validName(name),L"Choose a simple filename.");
            {
                for(auto& it:items)require(_wcsicmp(it.name.c_str(),name.c_str())!=0,L"That filename already exists on the phone.");
                if(MessageBoxW(h,(L"Copy "+local+L" to "+dir+L" on "+list.at(index(DT_DEVICE)).label+L"?").c_str(),
                    L"Copy to phone",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION)!=IDYES)return;
            }
            run(id,local,name);
        }
    }
};
void open(HWND parent){DevicePanel d;d.show(parent,IDD_DEVTOOLS);}
}
