// Included in namespace mirror. One table per user and interactive Windows
// session. Only accept a live scrcpy process with the original creation time.
struct MirrorLock {
    Handle mutex;
    bool owned=false;
    explicit MirrorLock(DWORD timeout=30000){
        mutex.h=CreateMutexW(nullptr,FALSE,L"Local\\Hacksoft.AndroidBridge.Mirror.v1");
        DWORD r=mutex.h?WaitForSingleObject(mutex.h,timeout):WAIT_FAILED;
        owned=r==WAIT_OBJECT_0||r==WAIT_ABANDONED;
        if(timeout)require(owned,L"Mirror control is busy. Try again.");
    }
    ~MirrorLock(){if(owned)ReleaseMutex(mutex.h);}
};
struct MirrorRecord {
    DWORD pid; FILETIME created;
    wchar_t serial[256],model[256],hardware[256];
    int angle,limit,fps,width,height,flags;
    bool recording()const{return (flags&128)!=0;}
    bool matches(const Phone& p)const{
        if(!p.hardware.empty()&&*hardware)return p.hardware==hardware;
        return p.serial==serial;
    }
    Settings settings()const{
        Settings s;s.angle=angle;s.limit=limit;s.fps=fps;s.width=width;s.height=height;
        s.audio=flags&1;s.view=flags&2;s.darkScreen=flags&4;s.fit=flags&8;s.trim=true;
        s.full=flags&32;s.borderless=flags&64;
        return s;
    }
    bool checkProcess(HANDLE h)const{
        FILETIME birth,exit,kernel,user;
        wchar_t path[32768];DWORD n=32768,here=0,there=0;
        return h&&GetProcessTimes(h,&birth,&exit,&kernel,&user)&&!CompareFileTime(&birth,&created)
            &&ProcessIdToSessionId(GetCurrentProcessId(),&here)&&ProcessIdToSessionId(pid,&there)&&here==there
            &&QueryFullProcessImageNameW(h,0,path,&n)&&same(PathFindFileNameW(path),L"scrcpy.exe")
            &&WaitForSingleObject(h,0)==WAIT_TIMEOUT;
    }
    void close()const{
        Handle proc;proc.h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
        require(checkProcess(proc.h),L"The mirror has already closed.");
        // scrcpy can still be waiting for the first video frame. Send one
        // close request as soon as the SDL window exists, then allow a flush.
        for(int i=0;i<100;++i){
            if(WaitForSingleObject(proc.h,0)==WAIT_OBJECT_0)return;
            if(!EnumWindows([](HWND h,LPARAM id)->BOOL{
                DWORD p=0;GetWindowThreadProcessId(h,&p);
                if(p==(DWORD)id&&IsWindowVisible(h)&&PostMessageW(h,WM_CLOSE,0,0))return FALSE;
                return TRUE;
            },pid))break;
            if(WaitForSingleObject(proc.h,100)==WAIT_OBJECT_0)return;
        }
        require(WaitForSingleObject(proc.h,5000)==WAIT_OBJECT_0,L"Close the scrcpy window or run Bridge and PowerShell at the same privilege level.");
    }
};
struct MirrorTable {
    HKEY key=nullptr;
    vector<MirrorRecord> rows;
    ~MirrorTable(){if(key)RegCloseKey(key);}
    void load(){
        DWORD session=0;
        require(ProcessIdToSessionId(GetCurrentProcessId(),&session)!=0,L"Cannot identify the desktop session.");
        auto path=wstring(store)+L"\\Scrcpy\\SessionsV1-"+to_wstring(session);
        require(RegCreateKeyExW(HKEY_CURRENT_USER,path.c_str(),0,nullptr,REG_OPTION_VOLATILE,KEY_QUERY_VALUE|KEY_SET_VALUE,nullptr,&key,nullptr)==ERROR_SUCCESS,
            L"Cannot open the shared mirror list.");
        for(DWORD i=0;;){
            wchar_t name[32];DWORD len=32,type=0,n=sizeof(MirrorRecord);MirrorRecord row{};
            auto rc=RegEnumValueW(key,i,name,&len,nullptr,&type,(BYTE*)&row,&n);
            if(rc==ERROR_NO_MORE_ITEMS)break;
            require(rc==ERROR_SUCCESS,L"Cannot read the shared mirror list.");
            if(type==REG_BINARY&&n==sizeof(row)&&to_wstring(row.pid)==name&&!row.serial[255]&&!row.model[255]&&!row.hardware[255]){
                Handle proc;proc.h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,row.pid);
                require(proc.h||GetLastError()!=ERROR_ACCESS_DENIED,L"Cannot verify a mirror. Use the same privilege level.");
                if(row.checkProcess(proc.h)){rows.push_back(row);++i;continue;}
            }
            if(RegDeleteValueW(key,name)!=ERROR_SUCCESS)++i;
        }
    }
    MirrorRecord find(const Phone& p,const wstring& model=L"")const{
        MirrorRecord match{};
        for(auto& row:rows){
            if(!p.serial.empty()&&!row.matches(p))continue;
            if(!model.empty()&&!same(row.model,model))continue;
            require(!match.pid,L"Several mirrors match. Select one by device serial.");
            match=row;
        }
        return match;
    }
    void add(HANDLE process,const Phone& p,const Settings& s){
        FILETIME exit,kernel,user;
        MirrorRecord r{};r.pid=GetProcessId(process);
        require(GetProcessTimes(process,&r.created,&exit,&kernel,&user)!=0,L"Cannot identify the new mirror.");
        wcscpy_s(r.serial,p.serial.c_str());wcsncpy_s(r.model,p.model().c_str(),_TRUNCATE);
        wcscpy_s(r.hardware,p.hardware.c_str());
        r.angle=s.angle;r.limit=s.limit;r.fps=s.fps;r.width=s.width;r.height=s.height;
        r.flags=int(s.audio)|s.view<<1|s.darkScreen<<2|s.fit<<3|s.full<<5|s.borderless<<6|(!s.record.empty())<<7;
        if(RegSetValueExW(key,to_wstring(r.pid).c_str(),0,REG_BINARY,(BYTE*)&r,sizeof r)!=ERROR_SUCCESS){
            r.close();throw Stop{L"Cannot register the new mirror."};
        }
    }
};
