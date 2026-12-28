#pragma once
namespace manual {
using namespace toolsUi;
struct Topic {wstring title,body;};
wstring plain(wstring line){
    for(auto token:{wstring(L"**"),wstring(L"~~"),wstring(1,96)}){
        size_t i=0;
        while((i=line.find(token,i))!=wstring::npos)line.erase(i,token.size());
    }
    for(size_t start=0;(start=line.find(L'[',start))!=wstring::npos;){
        auto mid=line.find(L"](",start),end=mid==wstring::npos?mid:line.find(L')',mid);
        if(end==wstring::npos)break;
        line.replace(start,end-start+1,line.substr(start+1,mid-start-1));
    }
    if(line.rfind(L"* ",0)==0||line.rfind(L"- ",0)==0)line[0]=L'•';
    if(!line.empty()&&line.front()==L'|'){
        if(line.find_first_not_of(L"| -:")==wstring::npos)return {};
        if(line.back()==L'|')line.pop_back();
        line=tidy(line.substr(1));
        for(size_t i=0;(i=line.find(L'|',i))!=wstring::npos;)line[i++]=L'—';
    }
    return line;
}
void append(vector<Topic>& topics,int id,const wstring& prefix){
    auto exe=GetModuleHandleW(nullptr);
    auto res=FindResourceW(exe,MAKEINTRESOURCEW(id),RT_RCDATA);
    require(res!=nullptr,L"The manual is missing. Reinstall Hacksoft Android Bridge.");
    auto raw=static_cast<const char*>(LockResource(LoadResource(exe,res)));
    require(raw!=nullptr,L"Windows could not read the manual.");
    std::wistringstream input(wide(string(raw,SizeofResource(exe,res))));
    wstring line;bool code=false;
    auto first=topics.size();
    while(std::getline(input,line)){
        if(!line.empty()&&line.back()==L'\r')line.pop_back();
        if(line.rfind(wstring(3,96),0)==0){code=!code;continue;}
        if(!code&&line.size()>1&&line.front()==L'#'){
            auto pos=line.find_first_not_of(L"# ");
            if(pos==wstring::npos)continue;
            if(topics.size()>first&&tidy(topics.back().body).empty())topics.pop_back();
            topics.push_back({prefix+plain(line.substr(pos)),L""});
        }else if(topics.size()>first){
            if(line.rfind(L"[Install](#",0)==0)continue;
            topics.back().body+=(code?line:plain(line))+L"\r\n";
        }
    }
}
vector<Topic> load(){
    vector<Topic> all;
    append(all,MANUAL_WINDOWS,L"");
    append(all,MANUAL_ANDROID,L"Android · ");
    append(all,MANUAL_PS,L"PowerShell · ");
    return all;
}
struct Reader:Panel{
    vector<Topic> topics;
    void display(){
        auto row=SendDlgItemMessageW(h,MANUAL_LIST,LB_GETCURSEL,0,0);
        if(row==LB_ERR){text(MANUAL_TEXT,L"No matching topics. Try a shorter search.");return;}
        auto i=SendDlgItemMessageW(h,MANUAL_LIST,LB_GETITEMDATA,row,0);
        auto& topic=topics.at(i);
        text(MANUAL_TEXT,topic.title+L"\r\n\r\n"+tidy(topic.body));
        SendDlgItemMessageW(h,MANUAL_TEXT,EM_SETSEL,0,0);
        SendDlgItemMessageW(h,MANUAL_TEXT,WM_VSCROLL,SB_TOP,0);
    }
    void filter(){
        wchar_t search[150]{};GetDlgItemTextW(h,MANUAL_SEARCH,search,_countof(search));
        auto list=GetDlgItem(h,MANUAL_LIST);
        SendMessageW(list,LB_RESETCONTENT,0,0);
        int count=0;
        for(size_t i=0;i<topics.size();i++){
            auto& topic=topics[i];
            if(*search&&!StrStrIW(topic.title.c_str(),search)&&!StrStrIW(topic.body.c_str(),search))continue;
            auto row=SendMessageW(list,LB_ADDSTRING,0,(LPARAM)topic.title.c_str());
            if(row<0)continue;
            SendMessageW(list,LB_SETITEMDATA,row,i);count++;
        }
        if(count)SendMessageW(list,LB_SETCURSEL,0,0);
        text(MANUAL_COUNT,to_wstring(count)+(count==1?L" topic":L" topics")+L"  ·  Available offline");
        display();
    }
    void init()override{
        topics=load();
        SendDlgItemMessageW(h,MANUAL_SEARCH,EM_SETLIMITTEXT,149,0);
        filter();
    }
    void command(int id,int event)override{
        if(id==MANUAL_SEARCH&&event==EN_CHANGE)filter();
        if(id==MANUAL_LIST&&event==LBN_SELCHANGE)display();
    }
    void finish(const wstring& message)override{text(MANUAL_TEXT,message);}
};
void open(HWND owner){Reader reader;reader.show(owner,IDD_MANUAL);}
}
