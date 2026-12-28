using Android.App;
using Android.Content;
using Android.OS;
using Android.Widget;
using System.Text;
using Uri=Android.Net.Uri;
using Timer=System.Threading.Timer;

namespace Hacksoft.Bridge;

internal sealed record SendItem(string Name,Uri? Source,byte[]? Text);
internal sealed class FileOffer(SendItem[] items)
{
    internal readonly SendItem[] Items=items;
    internal readonly TaskCompletionSource<string> Done=new(TaskCreationOptions.RunContinuationsAsynchronously);
    internal void Finish(string text)=>Done.TrySetResult(text);
}

public sealed partial class BridgeService
{
    internal bool OfferFiles(string address,FileOffer offer){
        lock(gate){
            if(stopped||!peers.TryGetValue(address,out var peer)||!active.Has(peer)||peer.Offer!=null)return false;
            peer.Offer=offer;
            return true;
        }
    }
    void Transfer(FileOffer offer,Stream input,Stream output,Timer watchdog,CancellationToken cancel){
        // Framing uses a byte count, length-prefixed UTF-8 names and 16 KiB chunks.
        // No content leaves this app until Windows accepts this particular batch.
        output.WriteByte(checked((byte)offer.Items.Length));
        foreach(var item in offer.Items){
            byte[] name=Encoding.UTF8.GetBytes(item.Name);
            output.WriteByte(checked((byte)name.Length));
            output.Write(name);
        }
        output.Flush();
        int decision=input.ReadByte();
        if(decision==0){offer.Finish("The PC declined the request or it expired.");return;}
        if(decision!=1)throw new IOException();
        byte[] buffer=new byte[16384];
        foreach(var item in offer.Items){
            watchdog.Change(45000,Timeout.Infinite);
            cancel.ThrowIfCancellationRequested();
            using Stream source=item.Source==null ? new MemoryStream(item.Text!) :
                ContentResolver!.OpenInputStream(item.Source)??throw new IOException();
            for(;;){
                cancel.ThrowIfCancellationRequested();
                int n=source.Read(buffer,0,buffer.Length);
                output.WriteByte((byte)n);
                output.WriteByte((byte)(n>>8));
                if(n==0)break;
                output.Write(buffer,0,n);
                watchdog.Change(45000,Timeout.Infinite);
            }
            output.Flush();
            if(input.ReadByte()!=1)throw new IOException();
        }
        offer.Finish(offer.Items.Length==1?"File saved on the PC.":$"{offer.Items.Length} files saved on the PC.");
    }
}

[Activity(Name="ca.hacksoft.bridge.SendActivity",Exported=true,Label="Send to PC · Hacksoft",
    ExcludeFromRecents=true,ConfigurationChanges=Android.Content.PM.ConfigChanges.Orientation|Android.Content.PM.ConfigChanges.ScreenSize|Android.Content.PM.ConfigChanges.UiMode)]
[IntentFilter(new[]{Intent.ActionSend,Intent.ActionSendMultiple},Categories=new[]{Intent.CategoryDefault},DataMimeType="*/*")]
public sealed class SendActivity : Activity
{
    const int Pick=81;
    protected override void OnCreate(Bundle? savedInstanceState){
        base.OnCreate(savedInstanceState);
        if(savedInstanceState!=null){Finish();return;}
        if(Intent?.Action==Android.Content.Intent.ActionSend||Intent?.Action==Android.Content.Intent.ActionSendMultiple){
            ReadSelection(Intent!);return;
        }
        if(!BridgeService.Enabled){Message("Turn on the bridge and connect your PC first.");return;}
        var picker=new Intent(Android.Content.Intent.ActionOpenDocument);
        picker.SetType("*/*");
        picker.AddCategory(Android.Content.Intent.CategoryOpenable);
        picker.PutExtra(Android.Content.Intent.ExtraAllowMultiple,true);
        try{StartActivityForResult(picker,Pick);}catch(Exception){Message("Could not open the file picker.");}
    }
    protected override void OnActivityResult(int requestCode,Result resultCode,Intent? data){
        base.OnActivityResult(requestCode,resultCode,data);
        if(requestCode!=Pick||resultCode!=Result.Ok||data==null){Finish();return;}
        ReadSelection(data);
    }
    void Message(string text){
        if(IsFinishing||IsDestroyed)return;
        new AlertDialog.Builder(this)!.SetTitle("Send to PC")!.SetMessage(text)!
            .SetPositiveButton("Close",(_,_)=>Finish())!.SetCancelable(false)!.Show();
    }
    static string FileName(string? name,int index){
        var clean=new string((name??"").Where(c=>!char.IsControl(c)&&!char.IsSurrogate(c)&&
            char.GetUnicodeCategory(c)!=System.Globalization.UnicodeCategory.Format).Select(c=>
            "\\/:*?\"<>|".Contains(c)?'_':c).ToArray()).Trim().TrimEnd('.');
        if(clean.Length==0)return $"File-{index}";
        if(Encoding.UTF8.GetByteCount(clean)>240)throw new IOException();
        return clean;
    }
    SendItem[] Files(List<Uri> sources,string? text){
        if(sources.Count==0){
            if(string.IsNullOrWhiteSpace(text))throw new IOException();
            return [new SendItem("Shared text.txt",null,Encoding.UTF8.GetBytes(text))];
        }
        return sources.Select((uri,i)=>{
            if(uri.Scheme!="content"||uri.Host==PackageName)throw new IOException();
            using var row=ContentResolver!.Query(uri,["_display_name"],null,null,null);
            string? name=row?.MoveToFirst()==true?row.GetString(0):null;
            return new SendItem(FileName(name,i+1),uri,null);
        }).ToArray();
    }
    async void ReadSelection(Intent data){
        try{
            List<Uri> sources=[];
            if(data.ClipData is { } clip){
                for(int i=0;i<clip.ItemCount;i++)if(clip.GetItemAt(i)?.Uri is Uri uri)sources.Add(uri);
            }
            if(sources.Count==0){
                if(data.Action==Android.Content.Intent.ActionOpenDocument&&data.Data is Uri file)sources.Add(file);
                else if(data.Action==Android.Content.Intent.ActionSendMultiple){
                    var list=data.GetParcelableArrayListExtra(Android.Content.Intent.ExtraStream,Java.Lang.Class.FromType(typeof(Uri)));
                    if(list!=null)sources.AddRange(list.OfType<Uri>());
                }else if(data.GetParcelableExtra(Android.Content.Intent.ExtraStream,Java.Lang.Class.FromType(typeof(Uri))) is Uri stream)sources.Add(stream);
            }
            if(sources.Count>32){Message("Select up to 32 files at a time.");return;}
            string? text=data.GetStringExtra(Android.Content.Intent.ExtraText);
            var items=await Task.Run(()=>Files(sources,text));
            if(IsFinishing||IsDestroyed)return;
            var pcs=BridgeService.Computers(this).All.Where(pc=>BridgeService.Current?.IsConnected(pc.Address)==true).ToArray();
            if(pcs.Length==0){Message("Connect a trusted PC over Bluetooth and try again.");return;}
            var summary=string.Join("\n",items.Select(item=>item.Name));
            if(items[0].Text!=null&&text!=null)summary+="\n"+text[..Math.Min(250,text.Length)];
            void Confirm(TrustedComputer pc){
                new AlertDialog.Builder(this)!.SetTitle("Send to "+pc.Label+"?")!.SetMessage(summary)!
                    .SetCancelable(false)!.SetNegativeButton("Cancel",(_,_)=>Finish())!
                    .SetPositiveButton("Send",(_,_)=>Send(pc,items))!.Show();
            }
            if(pcs.Length==1)Confirm(pcs[0]);
            else new AlertDialog.Builder(this)!.SetTitle("Choose a connected PC")!.SetCancelable(false)!
                .SetItems(pcs.Select(p=>p.Label).ToArray(),(_,e)=>Confirm(pcs[e.Which]))!
                .SetNegativeButton("Cancel",(_,_)=>Finish())!.Show();
        }catch(Exception){Message("Could not read the selection. Choose accessible files with shorter names or share plain text.");}
    }
    async void Send(TrustedComputer pc,SendItem[] items){
        var offer=new FileOffer(items);
        if(BridgeService.Current?.OfferFiles(pc.Address,offer)!=true){
            Message("The PC is busy or disconnected. Try again.");return;
        }
        var status=new AlertDialog.Builder(this)!.SetTitle("Sending to "+pc.Name)!
            .SetMessage("On the PC, click the incoming notification or select Receive files in the tray menu. Choose a folder within two minutes. Keep the bridge on until the transfer finishes.")!
            .SetCancelable(false)!.Show();
        var result=await offer.Done.Task;
        if(!IsDestroyed&&!IsFinishing){status?.Dismiss();Message(result);}
    }
}
