#pragma once
namespace recovery {
struct Options {
    bool wifi=false,adb=false,away=false;
    static Options load(){
        using preferences::read;
        return {read(L"RestoreHotspot")==L"1",read(L"ReconnectAdb")==L"1",read(L"RestartIfAway")==L"1"};
    }
    void save()const{
        using preferences::write;
        setup::require(write(L"RestoreHotspot",wifi?L"1":L"0")&&write(L"ReconnectAdb",adb?L"1":L"0")&&
            write(L"RestartIfAway",wifi&&away?L"1":L"0"),L"Could not save automatic reconnection settings.");
    }
    BYTE request()const{return wifi&&away?'T':'R';}
};
inline bool paused(){return preferences::read(L"AdbPaused")==L"1";}
inline void pause(bool value){
    setup::require(preferences::write(L"AdbPaused",value?L"1":L"0"),L"Cannot save the ADB reconnection preference.");
}
// Only an observed departure after a working hotspot can arm a return.
// Wi-Fi and ADB transitions are independent. Never poll-connect to a device.
struct Watch {
    bool online=false,used=false,away=false,joined=false,hadAdb=false,initial=true;
    ULONGLONG missingSince=0;
    void lost(){
        if(online)away=used;
        online=false;joined=false;hadAdb=false;missingSince=0;
    }
    bool trusted(){
        bool returning=away;
        initial=!returning;online=true;away=false;used=false;joined=false;hadAdb=false;missingSince=0;
        return returning;
    }
    struct Events {bool join=false,pause=false;};
    Events observe(bool gateway,bool adb,ULONGLONG now){
        if(!online)return {};
        Events e;
        bool baseline=initial;initial=false;
        if(!gateway){
            joined=false;hadAdb=false;missingSince=0;
            return e;
        }
        // An external adb disconnect is indistinguishable from losing just
        // its transport. Allow time for a radio loss to show up in Windows.
        used=true;e.join=!joined&&!baseline;joined=true;
        if(adb){hadAdb=true;missingSince=0;}
        else if(hadAdb){
            if(!missingSince)missingSince=now;
            else if(now-missingSince>=12000){e.pause=true;hadAdb=false;missingSince=0;}
        }
        return e;
    }
};
}
