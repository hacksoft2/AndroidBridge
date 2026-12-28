namespace Hacksoft.Bridge;

internal static class ConnectionLines
{
    static string Rate(uint kbps)=>kbps>=1000000?FormattableString.Invariant($"{kbps/1000000d:0.##} Gbps"):FormattableString.Invariant($"{kbps/1000d:0.##} Mbps");
    // Signed Windows status bits: USB, wireless, hotspot ADB, Wi-Fi joined, ADB unknown.
    internal static string[] Format(bool connected,string name,int status,int sharing,uint rxKbps=0,uint txKbps=0)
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
        var lines=new List<string>{"Bluetooth: "+bluetooth,"Hotspot: "+hotspot};
        if(known&&sharing!=0&&(status&8)!=0&&(rxKbps>0||txKbps>0)){
            var rates=new List<string>();
            if(rxKbps>0)rates.Add("↓ "+Rate(rxKbps));
            if(txKbps>0)rates.Add("↑ "+Rate(txKbps));
            lines.Add("Wi-Fi link: "+string.Join("  ",rates));
        }
        lines.Add("ADB: "+adb);
        return lines.ToArray();
    }
}
