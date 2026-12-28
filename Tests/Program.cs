using Hacksoft.Bridge;
using System.Security.Cryptography;
static byte[] Read() => Convert.FromHexString(Console.ReadLine()!);
var key=Read();
if (Proof.Code(key)!=Console.ReadLine()) throw new InvalidDataException("Code mismatch");
using var alt=ECDsa.Create(ECCurve.NamedCurves.nistP256);
var q=alt.ExportParameters(false).Q;
var other=q.X!.Concat(q.Y!).ToArray();
foreach(char op in "PCH\u008c"){
    var bytes=Read();
    var challenge=bytes[..33];
    var sig=Read();
    if (bytes[33]!=op || !Proof.Verify(key,challenge,(byte)op,sig) ||
        Proof.Verify(other,challenge,(byte)op,sig) ||
        Proof.Verify(key,challenge,(byte)(op=='C'?'H':'C'),sig) ||
        Proof.Verify(key,challenge,(byte)op,sig[..63])) throw new InvalidDataException("Incorrect verification");
    if(op==0x8c&&Proof.Verify(key,challenge,0x89,sig))throw new InvalidDataException("Altered status accepted");
    challenge[5]^=1;
    if(Proof.Verify(key,challenge,(byte)op,sig)) throw new InvalidDataException("Wrong challenge accepted");
    Console.WriteLine($"Verified {(op==0x8c?"status":op.ToString())} and rejected altered requests");
}
var lines=ConnectionLines.Format(true,"Laptop",12,1);
if(lines.Length!=3||lines[0]!="Bluetooth: Connected · Laptop"||lines[1]!="Hotspot: Connected · Laptop"||
    lines[2]!="ADB: Laptop · Hotspot"||ConnectionLines.Format(true,"Laptop",3,0)[2]!="ADB: Laptop · USB + Wireless"||
    ConnectionLines.Format(true,"Laptop",16,0)[2]!="ADB: Unverified"||
    ConnectionLines.Format(false,"Laptop",12,1).Any(s=>s.Contains("Laptop")))throw new InvalidDataException("Unexpected notification");
