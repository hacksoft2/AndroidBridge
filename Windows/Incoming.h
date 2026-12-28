#pragma once
#include <memory>

namespace incoming {
using namespace setup;
namespace fs=std::filesystem;
struct Batch{
    vector<wstring> names;
    wstring folder;
    bool choosing=false,answered=false;
};
std::mutex gate;
std::shared_ptr<Batch> pending;
bool available(){
    std::lock_guard<std::mutex> guard(gate);
    return pending&&!pending->choosing&&!pending->answered;
}
bool safe(const wstring& name){
    if(!fileTools::validName(name)||name.size()>240)return false;
    for(auto c:name)if((c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))return false;
    auto base=tidy(name.substr(0,name.find(L'.')));
    return PathIsFileSpecW(name.c_str()) && !base.empty() && !PathMatchSpecW(base.c_str(),L"CON;NUL;AUX;PRN;COM?;LPT?;CONIN$;CONOUT$");
}
void notify(){
    if(available())notices::post(L"Incoming files from Android. Click to review and choose a folder.");
}
void accept(){
    std::shared_ptr<Batch> batch;
    {
        std::lock_guard<std::mutex> guard(gate);
        if(!pending||pending->choosing||pending->answered)return;
        batch=pending;batch->choosing=true;
    }
    wstring folder;
    try{
        show();
        wstring prompt=L"Receive "+std::to_wstring(batch->names.size())+L" file(s) from your connected phone?\n\n";
        for(auto& name:batch->names)prompt+=name+L"\n";
        prompt+=L"\nChoose a local folder on the next screen. Existing files will be kept.";
        if(MessageBoxW(window,prompt.c_str(),L"Incoming files",MB_OKCANCEL|MB_DEFBUTTON2|MB_ICONQUESTION)==IDOK){
            auto path=folders::inbox();
            if(folders::pickFolder(window,path,L"Receive files from Android"))folder=path;
        }
    }catch(...){MessageBoxW(window,L"Could not select a local folder.",L"Incoming files",MB_ICONERROR);}
    bool expired;
    {
        std::lock_guard<std::mutex> guard(gate);
        expired=pending!=batch;
        if(!expired){batch->folder=folder;batch->answered=true;}
    }
    if(expired)notices::post(L"The file request expired. Send it again from Android.");
}
// Publish only complete files. A same-volume rename without replacement also
// protects against a file being created after the user picked the folder.
struct Partial{
    fs::path path;
    Handle file;
    bool owned=false;
    explicit Partial(const fs::path& dir):path(dir/(L"hb-"+toolsUi::guid()+L".partial")){
        file.h=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        check(file.h!=INVALID_HANDLE_VALUE);
        owned=true;
    }
    ~Partial(){file.close();if(owned)DeleteFileW(path.c_str());}
    void commit(const wstring& name){
        check(safe(name)&&FlushFileBuffers(file.h));
        file.close();
        fs::path leaf(name);
        for(int i=0;i<1000;i++){
            auto candidate=i?leaf.stem().wstring()+L" ("+std::to_wstring(i)+L")"+leaf.extension().wstring():name;
            if(MoveFileW(path.c_str(),(path.parent_path()/candidate).c_str())){owned=false;return;}
            auto error=GetLastError();check(error==ERROR_ALREADY_EXISTS||error==ERROR_FILE_EXISTS);
        }
        check(false);
    }
};
void receive(Link& link){
    auto batch=std::make_shared<Batch>();
    try{
        BYTE count=0;link.read(&count,1);check(count>0&&count<=32);
        for(int i=0;i<count;i++){
            BYTE size=0;link.read(&size,1);check(size>0&&size<=240);
            string bytes(size,0);link.read((BYTE*)bytes.data(),size);
            check(bytes.find('\0')==string::npos);
            auto name=wide(bytes);check(safe(name));batch->names.push_back(name);
        }
        {
            std::lock_guard<std::mutex> guard(gate);
            check(!pending);pending=batch;
        }
        PostMessage(window,Offer,link.rev,0);
        auto end=GetTickCount64()+120000;
        while(link.current()&&GetTickCount64()<end){
            {std::lock_guard<std::mutex> guard(gate);if(batch->answered)break;}
            check(!link.ready(false,150));
        }
        wstring target;
        {
            std::lock_guard<std::mutex> guard(gate);
            if(pending==batch){target=batch->folder;pending.reset();}
        }
        BYTE decision=target.empty()?0:1;
        link.write(&decision,1);
        if(!decision)return;
        array<BYTE,16384> bytes{};
        for(auto& name:batch->names){
            Partial part(target);
            for(;;){
                BYTE len[2];link.read(len,2,40000);
                DWORD size=len[0]+256u*len[1];if(!size)break;
                check(size<=bytes.size());link.read(bytes.data(),(int)size,40000);
                DWORD written=0;
                check(WriteFile(part.file.h,bytes.data(),size,&written,nullptr)&&written==size);
            }
            check(link.current());part.commit(name);link.write(&decision,1);
        }
        PostMessage(window,Done,link.rev,1);
    }catch(...){
        std::lock_guard<std::mutex> guard(gate);
        if(pending==batch)pending.reset();
        PostMessage(window,Done,link.rev,0);
        throw;
    }
}
}
