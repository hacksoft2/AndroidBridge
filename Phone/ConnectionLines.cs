namespace Hacksoft.Bridge;

internal static class ConnectionLines
{
    // Signed Windows status bits: USB, wireless, hotspot ADB, Wi-Fi joined, ADB unknown.
    internal static string[] Format(bool connected,string name,int status,int sharing)
    {
        bool known=connected&&status>=0;
        string bluetooth=connected?"Connected · "+name:"Disconnected";
        string hotspot=sharing==0?"Off":known&&(status&8)!=0?"Connected · "+name:
            sharing==1?(known?"On · PC not joined":"On"):"Unknown";
        string adb="Unknown";
        if(known){
            var routes=new List<string>();
            if((status&1)!=0)routes.Add("USB");
            if((status&2)!=0)routes.Add("Wireless");
            if((status&4)!=0)routes.Add("Hotspot");
            adb=routes.Count>0?name+" · "+string.Join(" + ",routes):
                (status&16)!=0?"Unverified":"Disconnected";
        }
        return ["Bluetooth: "+bluetooth,"Hotspot: "+hotspot,"ADB: "+adb];
    }
}
