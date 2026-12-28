#pragma once
#include <shlobj.h>
#include <memory>

// Modeless, so the ADB and package dialogs can run alongside this viewer.
namespace logcat {
using namespace setup;
using std::to_wstring;
constexpr size_t viewLimit=180000;
constexpr size_t queueLimit=1024*1024;
struct Lines {
    string tail;
    // Preserve UTF-8 characters and line endings split across pipe reads.
    string take(const char* data,size_t size,bool final=false){
        tail.append(data,size);
        size_t n=final?tail.size():tail.rfind('\n')+1;
        if(!n&&tail.size()>65536)n=tail.size();
        string result=tail.substr(0,n);
        tail.erase(0,n);
        return result;
    }
};
wstring formatLines(const string& data){
    auto w=wide(data);
    wstring out;
    out.reserve(w.size());
    for(auto c:w){
        if(c==L'\r')continue;
        if(c==L'\n')out+=L'\r';
        out+=c?c:L' ';
    }
    return out;
}
void trimView(wstring& text){
    if(text.size()<=viewLimit)return;
    auto first=text.find(L'\n',text.size()-viewLimit*3/4);
    text.erase(0,first==wstring::npos?text.size()-viewLimit*3/4:first+1);
}
wstring filterLines(const wstring& text,const wstring& match){
    if(match.empty())return text;
    wstring result;
    for(size_t pos=0;pos<text.size();){
        auto end=text.find(L'\n',pos);
        auto line=text.substr(pos,end==wstring::npos?wstring::npos:end+1-pos);
        if(StrStrIW(line.c_str(),match.c_str()))result+=line;
        pos+=line.size();
    }
    return result;
}
struct Sink {
    Handle file;
    std::atomic<ULONGLONG> bytes{0};
    std::atomic<bool> failed{false};
    explicit Sink(const wstring& path){
        require(path.size()>4&&!PathIsRelativeW(path.c_str())&&!PathIsUNCW(path.c_str())&&
            (same(path.substr(path.size()-4),L".log")||same(path.substr(path.size()-4),L".txt")),
            L"Choose a full local path ending in .log or .txt.");
        file.h=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        require(file.h!=INVALID_HANDLE_VALUE,L"Choose an unused filename in a writable local folder. Existing files are never overwritten.");
    }
    void append(const string& chunk){
        if(failed)return;
        DWORD n=0;
        if(!WriteFile(file.h,chunk.data(),(DWORD)chunk.size(),&n,nullptr)||n!=chunk.size())failed=true;
        bytes+=n;
    }
};
struct Stream {
    std::mutex lock;
    std::shared_ptr<Sink> sink;
    string queued;
    bool skipped=false;
    std::atomic<bool> cancel{false};
    std::atomic<ULONGLONG> lines{0};
    void publish(const string& chunk){
        if(chunk.empty())return;
        std::shared_ptr<Sink> dest;
        {
            std::lock_guard<std::mutex> guard(lock);
            dest=sink;
            queued+=chunk;
            if(queued.size()>queueLimit){
                auto p=queued.find('\n',queued.size()-queueLimit/2);
                queued.erase(0,p==string::npos?queued.size():p+1);
                skipped=true;
            }
        }
        if(dest)dest->append(chunk);
        lines+=std::count(chunk.begin(),chunk.end(),'\n');
    }
    void output(std::shared_ptr<Sink> dest){
        std::lock_guard<std::mutex> guard(lock);
        sink=std::move(dest);
    }
    string drain(){
        std::lock_guard<std::mutex> guard(lock);
        string data;data.swap(queued);
        if(skipped){data.insert(0,"[Older messages omitted from view]\n");skipped=false;}
        return data;
    }
    wstring run(const wstring& transport,bool kernel){
        Handle process;
        try{
            auto path=adbPath();
            require(!transport.empty()&&transport.find_first_not_of(L"0123456789")==wstring::npos,L"Choose an authorized device.");
            std::unique_lock<std::mutex> guard(spawnLock);
            SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
            Handle in,out,devnull,thread;
            const wchar_t* error=L"Could not start Android logcat. Refresh the device list.";
            require(CreatePipe(&in.h,&out.h,&sa,65536)&&SetHandleInformation(in.h,HANDLE_FLAG_INHERIT,0),error);
            devnull.h=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
            require(devnull.h!=INVALID_HANDLE_VALUE,error);
            STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
            si.hStdInput=si.hStdError=devnull.h;si.hStdOutput=out.h;
            PROCESS_INFORMATION pi{};
            auto cmd=L"\""+path+L"\" -t "+transport+(kernel?L" shell dmesg -W":L" logcat -v threadtime -T 1");
            require(CreateProcessW(path.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,
                path.substr(0,path.find_last_of(L'\\')).c_str(),&si,&pi)!=FALSE,error);
            process.h=pi.hProcess;thread.h=pi.hThread;out.close();devnull.close();
            guard.unlock();
            Lines pending;
            bool stopped=false;
            for(;;){
                if(cancel&&!stopped){
                    stopped=true;
                    TerminateProcess(process.h,0);
                    WaitForSingleObject(process.h,1500);
                }
                DWORD available=0,got=0;
                if(!PeekNamedPipe(in.h,nullptr,0,nullptr,&available,nullptr))break;
                if(!available){
                    if(stopped||WaitForSingleObject(process.h,20)==WAIT_OBJECT_0){
                        if(!PeekNamedPipe(in.h,nullptr,0,nullptr,&available,nullptr)||!available)break;
                    }else continue;
                }
                char buf[32768];
                if(!ReadFile(in.h,buf,std::min<DWORD>(available,sizeof buf),&got,nullptr)||!got)break;
                publish(pending.take(buf,got));
            }
            publish(pending.take("",0,true));
            if(WaitForSingleObject(process.h,250)==WAIT_TIMEOUT)TerminateProcess(process.h,1);
            return cancel?L"Stopped.":kernel?L"Kernel stream ended. Check dmesg access and support for -W.":L"Log stream ended. Check ADB and refresh devices.";
        }catch(const Stop& e){return e.why;}
        catch(...){
            if(process.h)TerminateProcess(process.h,1);
            return L"The Android log stream failed.";
        }
    }
};

struct Viewer {
    HWND h{};
    HFONT mono{};
    vector<Device> devicesList;
    std::future<string> discovery;
    std::future<bool> probe;
    wstring automatic;
    bool kernel(){return SendDlgItemMessage(h,LC_SOURCE,CB_GETCURSEL,0,0)==1;}
    void newPath(){
        automatic=folders::newFile(false,kernel());
        text(LC_PATH,automatic);
    }
    std::future<wstring> job;
    Stream stream;
    std::shared_ptr<Sink> writer;
    wstring history,notice,lastSaved;
    bool dirty=false,trayStart=false;
    void showViewer(){ShowWindow(h,SW_RESTORE);SetForegroundWindow(h);}
    bool checked(int id){return IsDlgButtonChecked(h,id)==BST_CHECKED;}
    void enable(int id,bool ok){EnableWindow(GetDlgItem(h,id),ok);}
    void text(int id,const wstring& s){SetDlgItemTextW(h,id,s.c_str());}
    wstring field(int id){wchar_t buf[2048]{};GetDlgItemTextW(h,id,buf,2048);return tidy(buf);}
    int index(){return (int)SendDlgItemMessage(h,LC_DEVICE,CB_GETCURSEL,0,0);}
    void init(){
        SendDlgItemMessage(h,LC_TITLE,WM_SETFONT,(WPARAM)heading,0);
        mono=CreateFontW(-MulDiv(9,GetDpiForWindow(h),72),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,FIXED_PITCH,L"Consolas");
        SendDlgItemMessage(h,LC_VIEW,WM_SETFONT,(WPARAM)mono,0);
        SendDlgItemMessage(h,LC_VIEW,EM_SETLIMITTEXT,viewLimit*2,0);
        SendDlgItemMessage(h,LC_FILTER,EM_SETLIMITTEXT,180,0);
        SendDlgItemMessage(h,LC_PATH,EM_SETLIMITTEXT,2047,0);
        for(auto label:{L"Android messages (logcat)",L"Kernel (dmesg)"})
            SendDlgItemMessage(h,LC_SOURCE,CB_ADDSTRING,0,(LPARAM)label);
        SendDlgItemMessage(h,LC_SOURCE,CB_SETCURSEL,0,0);
        newPath();
        SetTimer(h,1,180,nullptr);
        scan();
    }
    void buttons(){
        bool busy=discovery.valid()||job.valid()||probe.valid();
        enable(LC_SOURCE,!busy);enable(LC_SAVE,!probe.valid());
        enable(LC_DEVICE,!busy);enable(LC_REFRESH,!busy);
        enable(LC_STREAM,!probe.valid()&&!discovery.valid()&&index()>=0&&(!job.valid()||!stream.cancel));
        enable(LC_CRASH,index()>=0&&!discovery.valid());
        enable(LC_PATH,!writer&&!probe.valid());enable(LC_BROWSE,!writer&&!probe.valid());
        text(LC_STREAM,job.valid()?L"Stop live log":L"Start live log");
    }
    void scan(){
        if(discovery.valid()||job.valid())return;
        stream.cancel=false;
        discovery=std::async(std::launch::async,[this]{return runAdb(adbPath(),L"devices -l",stream.cancel);});
        text(LC_STATUS,L"Finding authorized devices…");buttons();
    }
    void startFile(){
        auto name=field(LC_PATH);
        if(name==automatic||(!name.empty()&&name==lastSaved)){
            folders::ensure(folders::dir(false));newPath();name=automatic;
        }
        writer=std::make_shared<Sink>(name);lastSaved=name;
        stream.output(writer);savingLog=true;iconUpdate();
    }
    void finishFile(){
        stream.output(nullptr);writer.reset();CheckDlgButton(h,LC_SAVE,BST_UNCHECKED);
        if(savingLog){savingLog=false;iconUpdate();}
    }
    void start(bool permitted=false){
        if(job.valid()){stream.cancel=true;buttons();return;}
        auto i=index();
        if(i<0||discovery.valid())return;
        if(kernel()&&!permitted){
            if(probe.valid())return;
            stream.cancel=false;
            text(LC_STATUS,L"Checking permission to read kernel messages…");
            probe=std::async(std::launch::async,[this,id=devicesList.at(i).transport]{
                return runAdb(adbPath(),L"-t "+id+L" shell dmesg > /dev/null 2>&1 && echo HB_ALLOWED",
                    stream.cancel,7000,true).find("HB_ALLOWED")!=string::npos;
            });
            buttons();return;
        }
        if(checked(LC_SAVE))startFile();
        stream.cancel=false;stream.lines=0;stream.drain();history.clear();text(LC_VIEW,L"");
        notice.clear();CheckDlgButton(h,LC_PAUSE,BST_UNCHECKED);
        job=std::async(std::launch::async,[this,id=devicesList.at(i).transport,k=kernel()]{return stream.run(id,k);});
        buttons();text(LC_STATUS,L"Starting logcat…");
    }
    void trayToggle(){
        if(writer){
            finishFile();notice=L" File closed.";
            if(!IsWindowVisible(h))stream.cancel=true;
            buttons();return;
        }
        if(probe.valid()||(job.valid()&&stream.cancel))return;
        if(discovery.valid()){trayStart=!trayStart;return;}
        CheckDlgButton(h,LC_SAVE,BST_CHECKED);
        if(index()<0){showViewer();text(LC_STATUS,L"Select an authorized phone and start the live log to save a file.");return;}
        if(job.valid()){startFile();notice.clear();buttons();}
        else start();
    }
    void browse(){
        wchar_t path[2048]{};wcscpy_s(path,field(LC_PATH).c_str());
        OPENFILENAMEW f{};f.lStructSize=sizeof f;f.hwndOwner=h;f.lpstrFile=path;f.nMaxFile=2048;
        f.lpstrFilter=L"Android log\0*.log\0Text\0*.txt\0";f.lpstrDefExt=L"log";
        f.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
        if(GetSaveFileNameW(&f)){
            text(LC_PATH,path);CheckDlgButton(h,LC_SAVE,BST_CHECKED);
            if(job.valid())startFile();
            buttons();
        }
    }
    void paint(){
        if(!dirty||checked(LC_PAUSE)||!IsWindowVisible(h)||IsIconic(h))return;
        dirty=false;
        auto shown=filterLines(history,field(LC_FILTER));
        HWND view=GetDlgItem(h,LC_VIEW);
        SendMessage(view,WM_SETREDRAW,FALSE,0);
        SetWindowTextW(view,shown.c_str());
        SendMessage(view,EM_SETSEL,(WPARAM)shown.size(),(LPARAM)shown.size());
        SendMessage(view,EM_SCROLLCARET,0,0);
        SendMessage(view,WM_SETREDRAW,TRUE,0);InvalidateRect(view,nullptr,FALSE);
    }
    void tick(){
        using namespace std::chrono;
        if(probe.valid()&&probe.wait_for(milliseconds(0))==std::future_status::ready){
            require(probe.get(),L"Kernel messages unavailable. This phone restricts dmesg or does not support it. Select Android messages (logcat).");
            start(true);
        }
        if(discovery.valid()&&discovery.wait_for(milliseconds(0))==std::future_status::ready){
            wstring previous=index()<0?L"":devicesList.at(index()).transport;
            SendDlgItemMessage(h,LC_DEVICE,CB_RESETCONTENT,0,0);
            devicesList.clear();
            auto listing=wide(discovery.get());devicesList=parseDevices(listing);int choice=-1;
            for(size_t i=0;i<devicesList.size();++i){
                auto& d=devicesList[i];
                SendDlgItemMessage(h,LC_DEVICE,CB_ADDSTRING,0,(LPARAM)d.label.c_str());
                if(d.transport==previous||(previous.empty()&&devicesList.size()==1))choice=(int)i;
            }
            SendDlgItemMessage(h,LC_DEVICE,CB_SETCURSEL,choice,0);
            text(LC_STATUS,listing.find(L"unauthorized")!=wstring::npos?L"Unlock the phone and approve debugging.":
                devicesList.empty()?L"No authorized phone. Connect with ADB and refresh.":
                choice<0?L"Select the phone to inspect.":L"Ready. Select Start live log to follow Android messages.");
            buttons();
            if(trayStart){trayStart=false;trayToggle();}
        }
        bool done=job.valid()&&job.wait_for(milliseconds(0))==std::future_status::ready;
        auto chunk=stream.drain();
        if(!chunk.empty()){history+=formatLines(chunk);trimView(history);dirty=true;}
        if(done)CheckDlgButton(h,LC_PAUSE,BST_UNCHECKED);
        paint();
        if(!job.valid())return;
        if(writer&&writer->failed){
            finishFile();notice=L" File write failed. Check disk space.";buttons();showViewer();
        }
        wstring status=done?job.get():checked(LC_PAUSE)?L"View paused. Still receiving.":L"Live";
        status+=L"   ·   "+to_wstring(stream.lines.load())+L" lines";
        if(writer)status+=(done?L"   ·   Saved ":L"   ·   Writing ")+to_wstring(writer->bytes.load())+L" bytes";
        if(done){
            if(writer&&!stream.cancel&&!IsWindowVisible(h))showViewer();
            finishFile();buttons();
        }
        text(LC_STATUS,status+notice);
    }
    ~Viewer(){
        stream.cancel=true;
        if(job.valid())job.wait();
        if(discovery.valid())discovery.wait();
        if(probe.valid())probe.wait();
        finishFile();
        if(mono)DeleteObject(mono);
    }
};
inline Viewer* current=nullptr;
void shutdown(){
    if(current)DestroyWindow(current->h);
}
INT_PTR CALLBACK procedure(HWND h,UINT msg,WPARAM w,LPARAM){
    auto v=reinterpret_cast<Viewer*>(GetWindowLongPtr(h,DWLP_USER));
    try{
        if(msg==WM_INITDIALOG){
            v=new Viewer;v->h=h;current=v;SetWindowLongPtr(h,DWLP_USER,(LONG_PTR)v);
            BOOL value=dark;DwmSetWindowAttribute(h,20,&value,sizeof value);
            v->init();desktop::attach(h);return TRUE;
        }
        if(!v)return FALSE;
        switch(msg){
        case WM_CTLCOLORDLG:return (INT_PTR)background;
        case WM_CTLCOLORSTATIC:{
            auto dc=(HDC)w;SetBkMode(dc,OPAQUE);
            SetBkColor(dc,dark?RGB(18,32,45):RGB(243,248,252));
            SetTextColor(dc,dark?RGB(234,243,251):RGB(17,45,63));return (INT_PTR)background;
        }
        case WM_TIMER:v->tick();return TRUE;
        case WM_APP+73:v->trayToggle();return TRUE;
        case WM_CLOSE:
            if(v->job.valid())ShowWindow(h,SW_HIDE);
            else DestroyWindow(h);
            return TRUE;
        case WM_DESTROY:
            KillTimer(h,1);current=nullptr;SetWindowLongPtr(h,DWLP_USER,0);delete v;return TRUE;
        case WM_COMMAND:
            if(LOWORD(w)==LC_FILTER&&HIWORD(w)==EN_CHANGE){v->dirty=true;return TRUE;}
            if(LOWORD(w)==LC_SOURCE&&HIWORD(w)==CBN_SELCHANGE){v->newPath();v->text(LC_STATUS,L"Ready. Start the selected source.");return TRUE;}
            if(LOWORD(w)==LC_DEVICE&&HIWORD(w)==CBN_SELCHANGE){v->buttons();return TRUE;}
            if(HIWORD(w)!=BN_CLICKED)return FALSE;
            switch(LOWORD(w)){
            case LC_STREAM:v->start();break;
            case LC_REFRESH:v->scan();break;
            case LC_CLEAR:v->history.clear();v->text(LC_VIEW,L"");break;
            case LC_BROWSE:v->browse();break;
            case LC_CRASH:
                if(v->index()>=0)crashes::open(h,v->devicesList.at(v->index()));break;
            case LC_SAVE:
                if(v->job.valid()){
                    if(v->checked(LC_SAVE)){v->startFile();v->notice.clear();}
                    else{v->finishFile();v->notice=L" File closed.";}
                }
                v->buttons();break;
            case IDCANCEL:DestroyWindow(h);break;
            }
            return TRUE;
        }
    }catch(const Stop& e){
        if(v){
            if(!v->writer)CheckDlgButton(h,LC_SAVE,BST_UNCHECKED);
            v->trayStart=false;v->showViewer();
            v->notice=L" "+e.why;v->text(LC_STATUS,e.why);v->buttons();
        }
    }catch(...){if(v)v->text(LC_STATUS,L"Cannot complete this action. Check the phone and file path.");}
    return FALSE;
}
void open(){
    if(current){ShowWindow(current->h,SW_RESTORE);SetForegroundWindow(current->h);return;}
    auto h=CreateDialogW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_LOGCAT),nullptr,procedure);
    if(h)ShowWindow(h,SW_SHOW);
}
void toggle(){
    if(!current)CreateDialogW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_LOGCAT),nullptr,procedure);
    if(current)SendMessage(current->h,WM_APP+73,0,0);
}
} // namespace logcat
