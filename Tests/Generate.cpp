#include "../Windows/Bridge.cpp"
#include <cstdio>
#include "AndroidToolsTests.h"
template<size_t N> void hex(const array<BYTE,N>& a){
    for (auto b:a) printf("%02X",b);
    puts("");
}
int main(){
    try{ testTools::automationTests(); }
    catch(const setup::Stop& stop){fwprintf(stderr,L"%ls\n",stop.why.c_str());return 7;}
    catch(...){return 6;}
    Key key;key.Open(true,true);
    hex(key.Pub());
    printf("%ls\n",key.Code().c_str());
    for (BYTE op : array<BYTE,8>{'P','C','H',0x8c,'F','R','T','X'}){
        array<BYTE,34> message{};
        message[0]=op=='P'?'P':'B';
        check(BCryptGenRandom(nullptr,&message[1],32,BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0);
        if(op==0x8c)memcpy(message.data()+1,"HBS2",4);
        if(op=='F')memcpy(message.data()+1,"HBS2RATEFILE",12);
        if(op=='R'||op=='T')memcpy(message.data()+1,"HBS2RATEAUTO",12);
        if(op=='X')memcpy(message.data()+1,"HBS2RATEAUTOOFF1",16);
        message[33]=op;
        hex(message);hex(key.Sign(message));
    }
    array<BYTE,34> hello{};
    hello[0]='B';hello[33]=0x8c;
    check(BCryptGenRandom(nullptr,&hello[1],32,BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0);
    memcpy(hello.data()+1,"HBS2RATE",8);
    auto extended=withRates(hello,{0x8c,866700,1201000});
    hex(extended);hex(key.Sign(extended));
    for(const auto& peer:paired()){
        BLUETOOTH_DEVICE_INFO found{};found.dwSize=sizeof found;found.Address=peer.Address;
        if(BluetoothGetDeviceInfo(nullptr,&found)!=ERROR_SUCCESS || !found.fAuthenticated) return 4;
    }
    return 0;
}
