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
void automationTests(){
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
    auto detail=xml({{"","Notification received"},{"bubble_text","Apps: Hacksoft Bridge&#10;Notifications: “Hotspot request approved”"},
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
    auto app=xml({{"app_selected_text","Hacksoft Bridge"},{"specific_keywords",""},{"done_button","Done"},{"name","Hotspot request approved"}});
    auto step=xml({{"keyword_edit_text","Hotspot request approved"},{"add_delete_keyword_icon","Add"},{"done_button","Done"}});
    auto on=xml({{"","Mobile Hotspot"},{"toggle_on","On"},{"toggle_off","Off"},{"button1","Done"}});
    auto name=xml({{"edit_routine_name","Hacksoft Bridge Hotspot"},{"done_button","Done"}});
    pages={xml({{"","Create routine"},{"","Add what will trigger this routine"}}),search,blank,
        xml({{"search_src_text","Notification"},{"","Notification received"}}),
        xml({{"app_selector","Apps"},{"specific_keywords",""}}),xml({{"menu_search","Search"}}),blank,
        xml({{"search_src_text","Hacksoft"},{"","Hacksoft Bridge"}}),
        xml({{"selected_view_title","Selected apps"},{"toolbar_custom_count_text","1"},{"","Hacksoft Bridge"},{"done_button","Done"}}),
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
