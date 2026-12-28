using Hacksoft.Bridge;
using System.Security.Cryptography;
static byte[] Read() => Convert.FromHexString(Console.ReadLine()!);
var key=Read();
if (Proof.Code(key)!=Console.ReadLine()) throw new InvalidDataException("Code mismatch");
using var alt=ECDsa.Create(ECCurve.NamedCurves.nistP256);
var q=alt.ExportParameters(false).Q;
var other=q.X!.Concat(q.Y!).ToArray();
foreach(char op in "PCH"){
    var bytes=Read();
    var challenge=bytes[..33];
    var sig=Read();
    if (bytes[33]!=op || !Proof.Verify(key,challenge,(byte)op,sig) ||
        Proof.Verify(other,challenge,(byte)op,sig) ||
        Proof.Verify(key,challenge,(byte)(op=='C'?'H':'C'),sig) ||
        Proof.Verify(key,challenge,(byte)op,sig[..63])) throw new InvalidDataException("Incorrect verification");
    challenge[5]^=1;
    if(Proof.Verify(key,challenge,(byte)op,sig)) throw new InvalidDataException("Wrong challenge accepted");
    Console.WriteLine($"Verified {op} and rejected altered requests");
}
