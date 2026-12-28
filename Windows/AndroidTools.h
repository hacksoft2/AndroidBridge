#pragma once
#include <commdlg.h>
#include <shlobj.h>
#include <map>
#include <future>
#pragma comment(lib,"comdlg32")
#pragma comment(lib,"ole32")

namespace androidTools {
using namespace setup;
// Package inventory and changes are pinned to an authorized ADB transport.
bool packageNameOK(const wstring& s){
    if(s.empty()||s.size()>255||s.front()=='.'||s.back()=='.'||s.find(L"..")!=wstring::npos)return false;
    for(auto c:s)if(!((c>=L'A'&&c<=L'Z')||(c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9')||c==L'_'||c==L'.'))return false;
    return true;
}
using Packages=std::map<wstring,bool>;
void parsePackages(Packages& list,const wstring& output,bool system){
    std::wistringstream stream(output);wstring line;
    while(std::getline(stream,line)){
        line=tidy(line);
        if(line.find(L"package:")!=0)continue;
        auto name=line.substr(8);
        if(packageNameOK(name))list[name]=system||list[name];
    }
}
bool removable(const Packages& list,const wstring& name){
    auto it=list.find(name);
    return packageNameOK(name)&&it!=list.end()&&!it->second&&name!=L"ca.hacksoft.bridge";
}
enum class Action{Scan,Read,Install,Remove};

bool matchesGroup(bool system,int group){
    return group==2||(group==1&&system)||(group==0&&!system);
}
bool matchesFilter(const wstring& name,const wstring& term){
    return term.empty()||normalized(name).find(normalized(term))!=wstring::npos;
}
struct Review{
    wstring prompt,items;
    bool results=false;
    wstring caption=L"Uninstall results";
    static INT_PTR CALLBACK procedure(HWND h,UINT msg,WPARAM w,LPARAM l){
        if(msg==WM_INITDIALOG){
            auto& data=*reinterpret_cast<Review*>(l);
            SetDlgItemTextW(h,REVIEW_TEXT,data.prompt.c_str());
            SetDlgItemTextW(h,REVIEW_DETAILS,data.items.c_str());
            if(data.results){
                SetWindowTextW(h,data.caption.c_str());
                ShowWindow(GetDlgItem(h,REVIEW_APPLY),SW_HIDE);
                SetDlgItemTextW(h,IDCANCEL,L"Close");
            }
            desktop::attach(h);            SetFocus(GetDlgItem(h,IDCANCEL));
            return FALSE;
        }
        if(msg==WM_CLOSE||(msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)){
            EndDialog(h,IDCANCEL);return TRUE;
        }
        if(msg==WM_COMMAND&&LOWORD(w)==REVIEW_APPLY&&HIWORD(w)==BN_CLICKED){
            EndDialog(h,REVIEW_APPLY);return TRUE;
        }
        return FALSE;
    }
    bool show(HWND parent){
        return DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_REVIEW),parent,procedure,(LPARAM)this)==REVIEW_APPLY;
    }
};
using Labels=std::map<wstring,wstring>;
Labels readLabels(const wstring& output,const Packages& apps){
    Labels labels;
    std::wistringstream lines(output);
    wstring line;
    while(std::getline(lines,line)){
        if(line.find(L"HB_LABEL\t")!=0)continue;
        auto end=line.find(L'\t',9);
        if(end==wstring::npos)continue;
        auto name=line.substr(9,end-9),title=tidy(line.substr(end+1));
        if(!apps.count(name)||title.empty()||title.size()>200||title.find_first_of(L"\r\n\t")!=wstring::npos)continue;
        labels[name]=title;
    }
    return labels;
}
wstring labelOf(const Labels& labels,const wstring& package){
    auto it=labels.find(package);
    return it!=labels.end()?it->second+L"    ·    "+package:package;
}
// The helper runs as the authorized ADB shell, exits immediately and is
// removed. Only labels of packages already returned by pm are accepted.
Labels fetchLabels(const wstring& adb,const Device& device,const Packages& apps,const std::atomic<bool>& cancel){
    wchar_t base[MAX_PATH]{},id[42]{};GUID guid{};
    if(!GetTempPathW(MAX_PATH,base)||FAILED(CoCreateGuid(&guid))||!StringFromGUID2(guid,id,42))return {};
    auto leaf=L"hb-labels-"+wstring(id).substr(1,36)+L".jar";
    auto local=wstring(base)+leaf,remote=L"/data/local/tmp/"+leaf;
    auto args=L"-t "+device.transport+L" ";
    auto module=GetModuleHandle(nullptr);
    auto file=FindResourceW(module,MAKEINTRESOURCEW(PK_LABELS),RT_RCDATA);
    if(!file)return {};
    auto data=LockResource(LoadResource(module,file));auto size=SizeofResource(module,file);
    if(!data||!size)return {};
    Handle writer;
    writer.h=CreateFileW(local.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
    if(writer.h==INVALID_HANDLE_VALUE)return {};
    DWORD written=0;
    bool ok=WriteFile(writer.h,data,size,&written,nullptr)&&written==size;
    writer.close();
    Labels result;
    if(ok){
        try{
            runAdb(adb,args+L"push \""+local+L"\" "+remote,cancel);
            auto lines=runAdb(adb,args+L"exec-out \"chmod 400 "+remote+
                L" && CLASSPATH="+remote+L" app_process /system/bin PackageLabels\"",cancel,35000);
            result=readLabels(wide(lines),apps);
        }catch(...){/* Older devices can still display package IDs. */}
        std::atomic<bool> cleaning{false};
        try{runAdb(adb,args+L"shell rm -f "+remote,cleaning,4000);}catch(...){}
    }
    DeleteFileW(local.c_str());
    return result;
}
struct Response {
    Labels labels;
    vector<Device> devices;
    Packages packages;
    wstring result,report;
    bool failed=false;
};
using Command=std::function<wstring(const wstring&,bool)>;
Packages inventory(const Command& call){
    Packages entries;
    parsePackages(entries,call(L"shell pm list packages -3 --user 0",false),false);
    auto system=call(L"shell pm list packages -s --user 0",false);
    require(system.find(L"package:android")!=wstring::npos,L"Cannot verify system apps. Check the connection and refresh.");
    parsePackages(entries,system,true);
    return entries;
}
wstring lastLine(const wstring& reply){
    auto trimmed=tidy(reply);
    auto end=trimmed.find_last_of(L"\r\n");
    return tidy(trimmed.substr(end==wstring::npos?0:end+1));
}
void removeApps(const Command& call,const vector<wstring>& apps,Response& out){
    require(!apps.empty(),L"Select at least one user app.");
    auto snapshot=inventory(call);
    for(auto& item:apps)require(removable(snapshot,item),L"A package is protected or missing. Refresh the list. No uninstall was started.");
    size_t removed=0;
    for(auto& item:apps){
        try{
            require(call(L"shell am get-current-user",false)==L"0",L"Android user changed.");
            auto answer=lastLine(call(L"shell pm uninstall --user 0 "+item,true));
            if(answer==L"Success"){
                ++removed;
                out.report+=L"Removed    "+item+L"\r\n";
            }else{
                out.report+=L"Failed    "+item+L"    "+answer.substr(0,160)+L"\r\n";
            }
        }catch(...){
            out.report+=L"Unconfirmed    "+item+L"\r\nStopped before any further removals.";
            throw;
        }
    }
    out.result=L"Android confirmed "+std::to_wstring(removed)+L" of "+std::to_wstring(apps.size())+L" uninstall requests.";
}
struct Manager{
    HWND h{};
    std::future<Response> job;
    std::atomic<bool> cancel{false};
    bool busy=false,closing=false;
    Action operation=Action::Scan;
    vector<Device> devices;
    Packages apps;
    Labels labels;
    vector<wstring> shown;
    wstring notice,term;
    int selected=-1,group=0;
    void enable(int id,bool value){EnableWindow(GetDlgItem(h,id),value);}
    void info(const wstring& value){SetDlgItemText(h,PK_INFO,value.c_str());}
    vector<wstring> selection() const {
        auto list=GetDlgItem(h,PK_APPS);
        auto n=SendMessageW(list,LB_GETSELCOUNT,0,0);
        if(n<=0||(size_t)n>shown.size())return {};
        vector<int> indices((size_t)n);
        if(SendMessageW(list,LB_GETSELITEMS,n,(LPARAM)indices.data())!=n)return {};
        vector<wstring> names;
        for(int i:indices){if((size_t)i>=shown.size())return {};names.push_back(shown[(size_t)i]);}
        return names;
    }
    void buttons(){
        enable(PK_DEVICES,!busy);
        enable(PK_DEVICE,!busy&&!devices.empty());
        enable(PK_LOAD,!busy&&selected>=0);
        enable(PK_INSTALL,!busy&&selected>=0);
        auto chosen=selection();
        bool safe=!chosen.empty()&&std::all_of(chosen.begin(),chosen.end(),[this](const wstring& item){return removable(apps,item);});
        enable(PK_REMOVE,!busy&&selected>=0&&safe);
        auto caption=chosen.empty()?wstring(L"Uninstall…"):L"Uninstall ("+std::to_wstring(chosen.size())+L")…";
        SetDlgItemTextW(h,PK_REMOVE,caption.c_str());
        if(!busy){
            if(!chosen.empty()&&!safe)info(L"The selection includes a protected app. Deselect it before uninstalling.");
            else if(!notice.empty()&&chosen.empty())info(notice);
            else info(std::to_wstring(shown.size())+L" shown   ·   "+std::to_wstring(chosen.size())+L" selected     |     Ctrl-click for several apps or Shift-click for a range.");
        }
        enable(PK_FILTER,!busy);enable(PK_SYSTEM,!busy);enable(PK_APPS,!busy);
        enable(IDCANCEL,!busy||(operation!=Action::Install&&operation!=Action::Remove));
    }
    wstring query()const{
        wchar_t buffer[256]{};
        GetWindowTextW(GetDlgItem(h,PK_FILTER),buffer,256);
        return tidy(buffer);
    }
    void filter(){
        term=query();
        group=(int)SendDlgItemMessage(h,PK_SYSTEM,CB_GETCURSEL,0,0);
        auto box=GetDlgItem(h,PK_APPS);
        SendMessage(box,WM_SETREDRAW,FALSE,0);SendMessage(box,LB_RESETCONTENT,0,0);
        shown.clear();int maxWidth=0;
        auto dc=GetDC(box);auto old=SelectObject(dc,(HFONT)SendMessage(box,WM_GETFONT,0,0));
        vector<std::pair<wstring,wstring>> visible;
        for(auto& [name,system]:apps){
            if(!matchesGroup(system,group))continue;
            auto label=labelOf(labels,name);
            if(!matchesFilter(label,term))continue;
            label+=(system?L"    [system]":name==L"ca.hacksoft.bridge"?L"    [protected]":L"");
            visible.emplace_back(label,name);
        }
        std::sort(visible.begin(),visible.end(),[](auto& a,auto& b){
            return CompareStringOrdinal(a.first.c_str(),-1,b.first.c_str(),-1,TRUE)==CSTR_LESS_THAN;
        });
        for(const auto& [label,name]:visible){
            if(SendMessage(box,LB_ADDSTRING,0,(LPARAM)label.c_str())<0)break;
            shown.push_back(name);
            SIZE size{};GetTextExtentPoint32W(dc,label.c_str(),(int)label.size(),&size);
            maxWidth=std::max(maxWidth,(int)size.cx+16);
        }
        SelectObject(dc,old);ReleaseDC(box,dc);
        SendMessage(box,LB_SETHORIZONTALEXTENT,maxWidth,0);
        SendMessage(box,WM_SETREDRAW,TRUE,0);InvalidateRect(box,nullptr,TRUE);
        buttons();
    }
    Response perform(Action op,Device device,const vector<wstring>& values){
        Response out;
        try{
            auto adb=adbPath();
            if(op==Action::Scan){
                auto text=wide(runAdb(adb,L"devices -l",cancel));
                out.devices=parseDevices(text);
                if(out.devices.empty())out.result=text.find(L"unauthorized")!=wstring::npos?
                    L"Approve USB debugging on the phone, then click Find devices.":
                    L"No authorized device found. Connect by USB or wireless ADB, then click Find devices.";
                else if(out.devices.size()>1)out.result=L"Select the phone to manage from the list above.";
                return out;
            }
            auto call=[&](const wstring& args,bool change){
                return tidy(wide(runAdb(adb,L"-t "+device.transport+L" "+args,cancel,change?180000:30000,change)));
            };
            require(call(L"shell am get-current-user",false)==L"0",L"Package management is limited to the primary Android user. Switch to that user first.");
            if(op==Action::Install){
                auto& file=values.at(0);
                require(file.find(L'"')==wstring::npos&&file.size()>4&&same(file.substr(file.size()-4),L".apk"),L"Choose one APK file.");
                auto result=lastLine(call(L"install --user 0 -r \""+file+L"\"",true));
                out.result=result==L"Success"?L"APK installed. Package list refreshed.":L"Android did not confirm installation. "+result.substr(0,140);
            }else if(op==Action::Remove)removeApps(call,values,out);
            out.packages=inventory(call);
            out.labels=fetchLabels(adb,device,out.packages,cancel);
            if(out.labels.empty()&&out.result.empty())out.result=L"This phone returned package IDs only. Try Refresh to load app names.";
        }catch(const Stop& error){out.failed=true;out.result=error.why;}
        catch(...){out.failed=true;out.result=L"Could not verify the device. Refresh before trying again.";}
        return out;
    }
    void begin(Action op,vector<wstring> values={}){
        if(busy || (op!=Action::Scan&&(selected<0||(size_t)selected>=devices.size())))return;
        operation=op;notice.clear();busy=true;cancel=false;
        if(op==Action::Scan){
            devices.clear();selected=-1;SendDlgItemMessage(h,PK_DEVICE,CB_RESETCONTENT,0,0);
        }
        Device device=selected<0?Device{}:devices[selected];
        apps.clear();filter();
        info(op==Action::Scan?L"Finding authorized phones…":op==Action::Read?L"Reading packages…":
             op==Action::Install?L"Installing the APK. Check the phone for a confirmation prompt.":L"Uninstalling the confirmed packages. Wait for the results.");
        job=std::async(std::launch::async,[this,op,device,values]{return perform(op,device,values);});
    }
    void tick(){
        if(!busy){
            if(term!=query()){notice.clear();filter();}
            return;
        }
        if(job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
        auto response=job.get();busy=false;
        if(closing){EndDialog(h,0);return;}
        if(operation==Action::Scan){
            devices=std::move(response.devices);
            for(auto& d:devices)SendDlgItemMessage(h,PK_DEVICE,CB_ADDSTRING,0,(LPARAM)d.label.c_str());
            if(devices.size()==1){SendDlgItemMessage(h,PK_DEVICE,CB_SETCURSEL,0,0);selected=0;begin(Action::Read);return;}
        }
        if(response.failed){selected=-1;SendDlgItemMessage(h,PK_DEVICE,CB_SETCURSEL,(WPARAM)-1,0);}
        notice=response.result;apps=std::move(response.packages);labels=std::move(response.labels);filter();
        if(!response.report.empty())Review{notice,response.report,true}.show(h);
    }
    void change(bool install){
        if(busy||selected<0||(size_t)selected>=devices.size())return;
        auto& phoneLabel=devices[selected].label;
        if(install){
            wchar_t file[32768]{};
            OPENFILENAMEW dialog{};dialog.lStructSize=sizeof dialog;dialog.hwndOwner=h;
            dialog.lpstrFile=file;dialog.nMaxFile=32768;dialog.lpstrFilter=L"Android package (*.apk)\0*.apk\0";
            dialog.lpstrTitle=L"Select an APK to install";dialog.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
            if(!GetOpenFileNameW(&dialog))return;
            wstring question=L"Install this APK for the primary user? A matching app may be updated. Only install files you trust.\n\n"+phoneLabel+L"\n\n"+file;
            if(MessageBoxW(h,question.c_str(),L"Confirm APK installation",MB_YESNO|MB_DEFBUTTON2|MB_ICONWARNING)==IDYES)
                begin(Action::Install,{file});
        }else{
            if(query()!=term){filter();return;}
            auto values=selection();
            if(values.empty())return;
            Review review;
            for(auto& name:values){
                if(!removable(apps,name))return;
                review.items+=labelOf(labels,name)+L"\r\n";
            }
            review.prompt=L"Uninstall "+std::to_wstring(values.size())+L" selected app(s) for the primary user?\r\n"+phoneLabel+
                L"\r\nThis can permanently delete local app data.";
            if(review.show(h))begin(Action::Remove,values);
        }
    }
    void close(){
        if(!busy)EndDialog(h,0);
        else if(operation==Action::Read||operation==Action::Scan){closing=true;cancel=true;}
        else info(L"Wait for Android to finish the package operation before closing.");
    }
    ~Manager(){cancel=true;if(job.valid())job.wait();}
};

INT_PTR CALLBACK packageDialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto manager=reinterpret_cast<Manager*>(GetWindowLongPtr(h,DWLP_USER));
    if(msg==WM_INITDIALOG){
        manager=reinterpret_cast<Manager*>(l);manager->h=h;SetWindowLongPtr(h,DWLP_USER,l);
        BOOL enabled=dark;DwmSetWindowAttribute(h,20,&enabled,sizeof enabled);
        SendDlgItemMessage(h,PK_TITLE,WM_SETFONT,(WPARAM)heading,0);
        SendDlgItemMessage(h,PK_FILTER,EM_SETLIMITTEXT,255,0);
        for(auto label:{L"User apps",L"System apps",L"All apps"})
            SendDlgItemMessage(h,PK_SYSTEM,CB_ADDSTRING,0,(LPARAM)label);
        SendDlgItemMessage(h,PK_SYSTEM,CB_SETCURSEL,0,0);
        desktop::attach(h);        SetTimer(h,1,100,nullptr);manager->begin(Action::Scan);return TRUE;
    }
    if(!manager)return FALSE;
    if(msg==WM_CTLCOLORDLG)return (INT_PTR)background;
    if(msg==WM_CTLCOLORSTATIC){
        auto dc=(HDC)w;SetBkMode(dc,TRANSPARENT);
        SetTextColor(dc,dark?RGB(234,243,251):RGB(17,45,63));return (INT_PTR)background;
    }
    if(msg==WM_TIMER){manager->tick();return TRUE;}
    if(msg==WM_CLOSE){manager->close();return TRUE;}
    if(msg==WM_COMMAND){
        if(LOWORD(w)==IDCANCEL){manager->close();return TRUE;}
        if(manager->busy)return TRUE;
        switch(LOWORD(w)){
        case PK_DEVICE:
            if(HIWORD(w)==CBN_SELCHANGE){
                manager->selected=(int)SendDlgItemMessage(h,PK_DEVICE,CB_GETCURSEL,0,0);
                manager->begin(Action::Read);
            }break;
        case PK_DEVICES:manager->begin(Action::Scan);break;
        case PK_SYSTEM:if(HIWORD(w)==CBN_SELCHANGE){manager->notice.clear();manager->filter();}break;
        case PK_FILTER:if(HIWORD(w)==EN_CHANGE){manager->notice.clear();manager->filter();}break;
        case PK_APPS:if(HIWORD(w)==LBN_SELCHANGE)manager->buttons();break;
        case PK_LOAD:manager->begin(Action::Read);break;
        case PK_INSTALL:manager->change(true);break;
        case PK_REMOVE:manager->change(false);break;
        }
        return TRUE;
    }
    return FALSE;
}
void openManager(HWND owner){
    Manager manager;
    DialogBoxParamW(GetModuleHandle(nullptr),MAKEINTRESOURCEW(IDD_PACKAGES),owner,packageDialog,(LPARAM)&manager);
}
} // namespace androidTools
