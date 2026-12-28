#pragma once
// Module-only connections use the same Windows identity and Android consent
// protocol as the tray worker. Drop RFCOMM after the single signed request.
namespace standalone {
using setup::require;
using setup::Stop;
ULONGLONG saved(){return get<ULONGLONG>(L"Phone",RRF_RT_REG_QWORD,0);}
wstring address(ULONGLONG id){
    wchar_t value[20]{};swprintf_s(value,L"%012llX",id);return value;
}
BLUETOOTH_DEVICE_INFO device(const wstring& value){
    for(auto& p:paired())if(setup::same(address(p.Address.ullLong),value))return p;
    throw Stop{L"Select a paired Bluetooth address from Get-BridgePhone."};
}
BYTE exchange(Link& link,Key& key,bool pairing,bool hotspot){
    array<BYTE,34> hello{};link.read(hello.data(),33);
    require(hello[0]=='B'||(pairing&&hello[0]=='P'),L"Select Pair a computer on Android and run Register-BridgePhone.");
    hello[33]=hello[0]=='P'?'P':hotspot?'H':'C';
    auto proof=key.Sign(hello);link.write(&hello[33],1);
    if(hello[33]=='P'){auto pub=key.Pub();link.write(pub.data(),64);}
    link.write(proof.data(),64);
    BYTE answer{};link.read(&answer,1,hello[33]=='P'?95000:13500);
    require(answer!='D',L"Phone approval failed. Check the trusted computer on Android.");
    if(!hotspot)require(answer==(hello[33]=='P'?'A':'O'),L"Bluetooth approval failed.");
    return answer;
}
void connect(ULONGLONG id,bool pairing){
    try{
        Key key;key.Open(false);
        Link link(revision.load());link.Open(id);
        exchange(link,key,pairing,false);
        if(pairing){
            require(RegSetKeyValueW(HKEY_CURRENT_USER,store,L"Phone",REG_QWORD,&id,sizeof id)==ERROR_SUCCESS,L"Could not save the approved phone.");
        }else{
            auto result=exchange(link,key,false,true);
            require(result!='R',L"Wait 10 seconds before requesting the hotspot again.");
            require(result=='O'||result=='M',L"The phone did not confirm the hotspot request.");
        }
    }catch(const Stop&){throw;}
    catch(...){throw Stop{L"Bluetooth failed. Check the phone tile, Bluetooth pairing and Android approval."};}
}
void request(){
    auto id=saved();
    require(id!=0,L"Run Get-BridgePhone and Register-BridgePhone, or use -WiFiOnly with an active hotspot.");
    connect(id,false);
}
}
