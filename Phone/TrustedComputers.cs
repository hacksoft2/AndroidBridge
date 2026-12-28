#nullable enable
using System.Text;

namespace Hacksoft.Bridge;

// Keep the address and the approved public key together.
internal sealed record TrustedComputer(string Address,string Name,string Key)
{
    internal string Label => Name+" · "+Address[^5..];
}

internal sealed class TrustedComputers
{
    readonly List<TrustedComputer> items=new();
    internal IReadOnlyList<TrustedComputer> All => items;
    internal TrustedComputer? Find(string address)=>items.FirstOrDefault(x=>StringComparer.OrdinalIgnoreCase.Equals(x.Address,address));
    internal bool Contains(string address)=>Find(address)!=null;
    internal bool Add(string address,string name,string key) {
        if(address.Length!=17 || Contains(address) || items.Any(x=>x.Key==key))return false;
        for(int i=0;i<17;i++)if(i%3==2?address[i]!=':':!Uri.IsHexDigit(address[i]))return false;
        try { if(Convert.FromBase64String(key).Length!=64)return false; }
        catch(FormatException){return false;}
        items.Insert(0,new(address,name,key));
        return true;
    }
    internal bool Forget(TrustedComputer pc)=>items.Remove(pc);
    internal string Encode()=>string.Join("\n",items.Select(x=>x.Address+"|"+Convert.ToBase64String(Encoding.UTF8.GetBytes(x.Name))+"|"+x.Key));
    internal static TrustedComputers Load(string? data,string device="",string name="",string key="") {
        var saved=new TrustedComputers();
        // A present but empty list means the last PC was forgotten. Never restore stale legacy fields.
        if(data==null){saved.Add(device,name,key);return saved;}
        foreach(string line in data.Split('\n').Reverse()){
            var fields=line.Split('|');
            if(fields.Length!=3)continue;
            try { saved.Add(fields[0],Encoding.UTF8.GetString(Convert.FromBase64String(fields[1])),fields[2]); }
            catch(FormatException){}
        }
        return saved;
    }
}

// The service holds its gate when changing session order. An ordinary heartbeat
// never takes over the notification from another authenticated computer.
internal sealed class ActiveComputers<T> where T:class
{
    readonly List<T> recent=new();
    internal T? Displayed=>recent.FirstOrDefault();
    internal void Focus(T session){
        Remove(session);
        recent.Insert(0,session);
    }
    internal bool Remove(T session)=>recent.Remove(session);
    internal bool Has(T session)=>recent.Contains(session);
}
