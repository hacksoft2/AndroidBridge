using Hacksoft.Bridge;
using System.Security.Cryptography;
static byte[] Read() => Convert.FromHexString(Console.ReadLine()!);
var key=Read();
if (Proof.Code(key)!=Console.ReadLine()) throw new InvalidDataException("Code mismatch");
using var alt=ECDsa.Create(ECCurve.NamedCurves.nistP256);
var q=alt.ExportParameters(false).Q;
var other=q.X!.Concat(q.Y!).ToArray();
foreach(char op in "PCH\u008cFRTX"){
    var bytes=Read();
    var challenge=bytes[..33];
    var sig=Read();
    if (bytes[33]!=op || !Proof.Verify(key,challenge,(byte)op,sig) ||
        Proof.Verify(other,challenge,(byte)op,sig) ||
        Proof.Verify(key,challenge,(byte)(op=='C'?'H':'C'),sig) ||
        Proof.Verify(key,challenge,(byte)op,sig[..63])) throw new InvalidDataException("Incorrect verification");
    if(op==0x8c&&Proof.Verify(key,challenge,0x89,sig))throw new InvalidDataException("Altered status accepted");
    if(op=='X'){
        challenge[16]=(byte)'0';
        if(Proof.CanStop(challenge))throw new InvalidDataException("Stop accepted for inactive hotspot");
        challenge[16]=(byte)'1';
    }
    challenge[5]^=1;
    if(Proof.Verify(key,challenge,(byte)op,sig)) throw new InvalidDataException("Wrong challenge accepted");
    Console.WriteLine($"Verified {(op==0x8c?"status":op.ToString())} and rejected altered requests");
}
var policy=new HotspotRecovery(HotspotRecovery.Unknown);
if(policy.Allowed(true))throw new InvalidDataException("Unknown hotspot status");
policy.Observe(true,true);
policy.Observe(false,true);
if(policy.Allowed(true))throw new InvalidDataException("Automatic restart after a stop");
policy=new HotspotRecovery(policy.Saved);
policy.Observe(false,true);
if(policy.Allowed(true))throw new InvalidDataException("Lost hotspot pause");
policy.Observe(true,true);
if(!policy.Allowed(true))throw new InvalidDataException("Manual activation did not clear pause");
policy.Observe(false,false);
policy.Observe(false,true);
if(policy.Allowed(false)||!policy.Allowed(true))throw new InvalidDataException("Incorrect away preference");
Console.WriteLine("Verified hotspot pause, persistence and resumption");
var lines=ConnectionLines.Format(true,"Laptop",12,1);
if(lines.Length!=3||lines[0]!="Bluetooth: Connected · Laptop"||lines[1]!="Hotspot: Connected · Laptop"||
    lines[2]!="ADB: Laptop · Hotspot"||ConnectionLines.Format(true,"Laptop",3,0)[2]!="ADB: Laptop · USB + Wireless"||
    ConnectionLines.Format(true,"Laptop",16,0)[2]!="ADB: Unverified"||
    ConnectionLines.Format(false,"Laptop",12,1).Any(s=>s.Contains("Laptop")))throw new InvalidDataException("Unexpected notification");
var frame=Read();
var signature=Read();
var rates=frame[34..];
if(frame[33]!=0xac || !Proof.Verify(key,frame[..33],frame[33],signature,rates)
    || Proof.Verify(key,frame[..33],frame[33],signature)
    || Proof.Verify(key,frame[..33],0x8c,signature,rates))
    throw new InvalidDataException("Unexpected rate signature");
var speed=ConnectionLines.Format(true,"Laptop",12,1,BitConverter.ToUInt32(rates),BitConverter.ToUInt32(rates,4));
if(speed.Length!=4||!speed[2].Contains("866.7 Mbps")||!speed[2].Contains("1.2 Gbps")
    ||ConnectionLines.Format(true,"Laptop",4,1,200000,300000).Length!=3
    ||ConnectionLines.Format(true,"Laptop",12,0,200000,300000).Length!=3
    ||ConnectionLines.Format(false,"Laptop",12,1,200000,300000).Length!=3)
    throw new InvalidDataException("Incorrect rate display");
rates[0]^=1;
if(Proof.Verify(key,frame[..33],frame[33],signature,rates))throw new InvalidDataException("Accepted altered rate");
Console.WriteLine("Verified signed Wi-Fi rates and notification visibility");
var legacy=TrustedComputers.Load(null,"01:02:03:04:05:06","Laptop",Convert.ToBase64String(key));
var first=legacy.Find("01:02:03:04:05:06");
if(first==null||legacy.Add(first.Address,"Again",Convert.ToBase64String(other))||
    !legacy.Add("01:02:03:04:05:07","Laptop",Convert.ToBase64String(other)))throw new InvalidDataException("Pairing migration");
var second=legacy.Find("01:02:03:04:05:07");
var saved=TrustedComputers.Load(legacy.Encode());
if(second==null||second.Label==first.Label||saved.Find(second.Address)!=second||saved.Find(first.Address)!=first||
    saved.Find("01:02:03:04:05:08")!=null||saved.All.Count!=2)throw new InvalidDataException("Trust lookup");
var connected=new ActiveComputers<TrustedComputer>();
connected.Focus(first);
connected.Focus(second);
if(connected.Displayed!=second||!connected.Has(first))throw new InvalidDataException("Second session");
connected.Focus(first);
if(connected.Displayed!=first||!connected.Has(second))throw new InvalidDataException("Request focus");
if(!connected.Remove(first)||connected.Displayed!=second||connected.Has(first)||
    !saved.Forget(first)||saved.Contains(first.Address)||saved.Find(second.Address)!=second||
    saved.Forget(first)||!saved.Forget(second)||TrustedComputers.Load(saved.Encode(),first.Address,first.Name,first.Key).All.Count!=0)
    throw new InvalidDataException("Per-computer removal");
Console.WriteLine("Verified migration, trust lookup, concurrent connections, request focus and individual removal");
