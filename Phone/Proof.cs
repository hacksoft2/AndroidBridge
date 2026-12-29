using System.Security.Cryptography;

namespace Hacksoft.Bridge;

// A fresh server challenge for every message, including the initial pairing.
// Only public coordinates are sent. The Windows signing key never leaves CNG.
internal static class Proof
{
    internal const string Uuid = "f04c84b3-eaa3-4037-98d6-7b9c2470ee62";
    internal static string Code(byte[] key)
    {
        string s = Convert.ToHexString(SHA256.HashData(key), 0, 6);
        return $"{s[..4]}  {s[4..8]}  {s[8..12]}";
    }
    internal static bool HasRates(byte cmd) => (cmd & 0xe0)==0xa0;
    internal static bool IsStatus(byte cmd) => (cmd & 0xe0)==0x80 || HasRates(cmd);
    internal static bool CanStop(ReadOnlySpan<byte> challenge) =>
        challenge.Length==33 && challenge[0]=='B' && challenge.Slice(1,16).SequenceEqual("HBS2RATEAUTOOFF1"u8);
    internal static bool Verify(byte[] key, byte[] challenge, byte command, byte[] signature,ReadOnlySpan<byte> rates=default)
    {
        if (key.Length != 64 || challenge.Length != 33 || signature.Length != 64) return false;
        if(HasRates(command)){
            if(rates.Length!=8 || (command&8)==0 || !challenge.AsSpan(1,8).SequenceEqual("HBS2RATE"u8))return false;
        }else if(!rates.IsEmpty)return false;
        bool status = IsStatus(command) && challenge.AsSpan(1,4).SequenceEqual("HBS2"u8);
        bool restore=(command=='R'||command=='T') && challenge.AsSpan(1,12).SequenceEqual("HBS2RATEAUTO"u8);
        bool files=command=='F' && challenge.AsSpan(1,12).SequenceEqual("HBS2RATEFILE"u8);
        if (challenge[0] == 'P' ? command != 'P' : challenge[0] != 'B' || (command != 'C' && command != 'H' && !status && !files && !restore && !(command=='X' && CanStop(challenge)))) return false;
        try {
            using var signer = ECDsa.Create(new ECParameters {
                Curve = ECCurve.NamedCurves.nistP256,
                Q = new ECPoint { X=key[..32], Y=key[32..] }
            });
            byte[] message = new byte[34+rates.Length];
            challenge.CopyTo(message, 0);
            message[33] = command;
            rates.CopyTo(message.AsSpan(34));
            return signer.VerifyData(message, signature, HashAlgorithmName.SHA256,
                DSASignatureFormat.IeeeP1363FixedFieldConcatenation);
        } catch (CryptographicException) { return false; }
    }
}
