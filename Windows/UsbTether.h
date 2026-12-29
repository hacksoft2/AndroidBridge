#pragma once
namespace usbTether {
using namespace setup;
struct Result { UsbTarget target; wstring gateway,message; };
vector<UsbTarget> candidates(const wstring& list){
    vector<UsbTarget> output;
    for(const auto& p:mirror::phones(list))
        if(!p.wireless)output.push_back({p.id,p.serial,p.model()});
    return output;
}
UsbTarget selectTarget(const vector<UsbTarget>& list,const wstring& serial){
    UsbTarget found;
    for(const auto& row:list){
        if(!serial.empty()&&serial!=row.serial)continue;
        require(found.id.empty(),L"Multiple USB phones detected. Select a unique USB DeviceSerial.");
        found=row;
    }
    require(!found.id.empty(),L"No matching authorized USB phone. Connect a data cable and approve USB debugging on the phone.");
    return found;
}
wstring phoneAddress(const wstring& listing){
    std::wistringstream lines(listing);
    wstring line;
    while(std::getline(lines,line)){
        std::wistringstream words(line);
        wstring index,iface,family,address;
        words>>index>>iface>>family>>address;
        if(family!=L"inet"||(iface.find(L"rndis")!=0&&iface.find(L"usb")!=0&&iface.find(L"ncm")!=0))continue;
        address=address.substr(0,address.find(L'/'));
        IN_ADDR ip{};
        if(InetPtonW(AF_INET,address.c_str(),&ip)==1&&ip.S_un.S_addr)return address;
    }
    return {};
}
bool ethernetGateway(const wstring& address){
    ULONG size=32768;
    vector<BYTE> memory(size);
    for(int i=0;i<3;++i){
        auto first=(IP_ADAPTER_ADDRESSES*)memory.data();
        auto error=GetAdaptersAddresses(AF_INET,GAA_FLAG_INCLUDE_GATEWAYS,nullptr,first,&size);
        if(error==ERROR_BUFFER_OVERFLOW){memory.resize(size);continue;}
        if(error)break;
        for(auto it=first;it;it=it->Next){
            if(it->IfType!=IF_TYPE_ETHERNET_CSMACD||it->OperStatus!=IfOperStatusUp)continue;
            for(auto route=it->FirstGatewayAddress;route;route=route->Next){
                auto addr=(sockaddr_in*)route->Address.lpSockaddr;
                wchar_t ip[64]{};
                if(addr&&addr->sin_family==AF_INET&&InetNtopW(AF_INET,&addr->sin_addr,ip,64)&&address==ip)return true;
            }
        }
        break;
    }
    return false;
}
bool networking(const wstring& functions){
    auto tokens=L","+functions+L",";
    return tokens.find(L",rndis,")!=wstring::npos||tokens.find(L",ncm,")!=wstring::npos;
}
template<class Call,class Gateway,class Pause>
Result change(const UsbTarget& choice,bool enable,Call call,Gateway gateway,Pause pause){
    auto rows=candidates(call(L"devices -l"));
    auto target=selectTarget(rows,choice.serial);
    require(choice.id.empty()||choice.id==target.id,L"The selected USB connection changed. Reopen the tray menu.");
    auto prefix=L"-t "+target.id+L" ";
    // Recheck physical transport. Never send a mode change to a Wi-Fi connection.
    require(call(prefix+L"get-devpath").find(L"usb:")==0||call(L"-d get-serialno")==target.serial,
        L"Cannot verify the USB cable. Check the phone and the ADB connection.");
    auto functions=call(prefix+L"shell svc usb getFunctions");
    require(functions.empty()||functions==L"none"||functions==L"mtp"||functions==L"ptp"||
            functions==L"midi"||functions==L"adb"||networking(functions),
            L"Unsupported USB mode. Use USB tethering in the phone settings.");
    if(!enable&&!networking(functions))return {target,{},L"USB tethering is already off."};
    if(networking(functions)!=enable){
        // A USB function change can tear down this transport before ADB returns.
        // A new ID is permitted only for the same USB serial after this point.
        call(prefix+(enable?L"shell svc usb setFunctions rndis":L"shell svc usb setFunctions"));
    }
    for(int i=0;i<25;i++){
        pause();
        auto current=candidates(call(L"devices -l"));
        if(std::none_of(current.begin(),current.end(),[&](const auto& row){return row.serial==target.serial;}))continue;
        auto currentTarget=selectTarget(current,target.serial);
        auto command=L"-t "+currentTarget.id+L" shell ";
        if(!enable){
            auto mode=call(command+L"getprop sys.usb.state");
            if(mode==L"none"||mode==L"adb"||mode==L"mtp,adb"||mode==L"ptp,adb"||mode==L"midi,adb")
                return {currentTarget,{},L"USB tethering is off."};
        }else{
            auto address=phoneAddress(call(command+L"ip -o -4 addr show"));
            if(!address.empty()&&gateway(address))
                return {currentTarget,address,L"USB tethering connected. Windows has the phone’s USB gateway."};
        }
    }
    throw Stop{enable?L"USB gateway not confirmed. Check USB tethering on the phone and the Windows USB network driver.":
        L"USB tethering stop not confirmed. Check the phone’s USB settings."};
}
Result run(const UsbTarget& target,bool enable,const std::atomic<bool>& cancel){
    Handle lock;
    lock.h=CreateMutexW(nullptr,FALSE,L"Local\\Hacksoft.AndroidBridge.UsbTether");
    require(lock.h&&GetLastError()!=ERROR_ALREADY_EXISTS,L"Another USB tethering request is in progress.");
    auto adb=adbPath();
    return change(target,enable,[&](const wstring& args){
        require(!cancel,L"USB request canceled.");
        return tidy(wide(runAdb(adb,args,cancel,5000,true)));
    },ethernetGateway,[]{Sleep(650);});
}
}
