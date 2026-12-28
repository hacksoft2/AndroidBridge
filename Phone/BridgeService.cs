using Android.App;
using Android.Bluetooth;
using Android.Content;
using Android.Content.PM;
using Android.OS;
using Android.Net;
using System.Security.Cryptography;
using Timer = System.Threading.Timer;

namespace Hacksoft.Bridge;

[Service(Name="ca.hacksoft.bridge.ReceiverService", Exported=false,
         ForegroundServiceType=ForegroundService.TypeConnectedDevice)]
public sealed class BridgeService : Service
{
    internal static BridgeService? Current;
    internal static string Status = "Bridge off";
    internal static event Action? Changed;
    internal static bool Enabled => Current is { stopped:false };
    internal static ISharedPreferences Pref(Context c) => c.GetSharedPreferences("trust", FileCreationMode.Private)!;
    internal static string Trusted(Context c) => Pref(c).GetString("device","")!;
    internal static BluetoothAdapter? Adapter(Context c) => ((BluetoothManager?)c.GetSystemService(BluetoothService))?.Adapter;
    internal static Intent Screen(Context c) => new Intent(c,typeof(MainActivity)).AddFlags(ActivityFlags.NewTask|ActivityFlags.SingleTop);
    internal static Intent SettingsIntent() => new Intent("android.settings.WIFI_AP_SETTINGS").AddFlags(ActivityFlags.NewTask).SetPackage("com.android.settings");
    internal static void Start(Context c, string? enroll=null) {
        if (Enabled) return;
        var i=new Intent(c,typeof(BridgeService));
        if (enroll!=null) i.PutExtra("candidate",enroll);
        c.StartForegroundService(i);
    }
    internal static void Stop() => Current?.Shutdown("Bridge off");
    internal static void Publish(Context c,string s) {
        Status=s;
        Changed?.Invoke();
        BridgeTile.Sync(c);
    }

    volatile bool stopped;
    volatile BluetoothServerSocket? server;
    volatile BluetoothSocket? connection;
    internal volatile string? Code;
    internal volatile bool Connected;
    string candidate="";
    long deadline;
    readonly object gate=new();
    TaskCompletionSource<bool>? confirmation;
    readonly CancellationTokenSource lifetime=new();
    NotificationManager Alerts => (NotificationManager)GetSystemService(NotificationService)!;
    const string Listener="bridge", Requests="hotspot";
    public override IBinder? OnBind(Intent? intent)=>null;
    public override StartCommandResult OnStartCommand(Intent? intent, StartCommandFlags flags, int startId) {
        if (Current!=null) return StartCommandResult.NotSticky;
        stopped=false;
        Current=this;
        candidate=intent?.GetStringExtra("candidate")??"";
        deadline=SystemClock.ElapsedRealtime()+90000;
        try {
            Alerts.CreateNotificationChannel(new NotificationChannel(Listener,"Bluetooth bridge",NotificationImportance.Low));
            Alerts.CreateNotificationChannel(new NotificationChannel(Requests,"Hotspot requests",NotificationImportance.Default));
            StartForeground(41,Notice("Starting Bluetooth…"),ForegroundService.TypeConnectedDevice);
            if (candidate.Length>0 && Trusted(this).Length>0) throw new InvalidOperationException();
            _=Task.Run(Listen);
        } catch (Exception) { Shutdown("Check Nearby devices permission and Bluetooth."); }
        return StartCommandResult.NotSticky;
    }
    Notification Notice(string text) => new Notification.Builder(this,Listener)
        .SetSmallIcon(Resource.Drawable.bridge)!.SetContentTitle("Hacksoft Bridge")!.SetContentText(text)!
        .SetContentIntent(PendingIntent.GetActivity(this,1,Screen(this),PendingIntentFlags.Immutable))!
        .SetOngoing(true)!.SetOnlyAlertOnce(true)!.SetVisibility(NotificationVisibility.Private)!.Build()!;
    void Report(string text) {
        MainExecutor!.Execute(new Java.Lang.Runnable(()=>{
            if (stopped || Current!=this) return;
            Publish(this,text);
            try { Alerts.Notify(41,Notice(text)); } catch (Exception) {}
        }));
    }
    static void CloseSocket(BluetoothSocket? peer) {try{peer?.Close();}catch(Exception){}}
    void Cleanup() {
        lock(gate) {
            if(stopped)return;
            stopped=true;
            lifetime.Cancel();
            confirmation?.TrySetResult(false);
            Code=null;
            Connected=false;
        }
        CloseSocket(connection);
        try {server?.Close();} catch(Exception){}
        try {Alerts.Cancel(42);} catch(Exception){}
        if(Current==this) Current=null;
    }
    void Shutdown(string reason) {
        if (stopped) return;
        Cleanup();
        StopForeground(StopForegroundFlags.Remove);
        StopSelf();
        Publish(this,reason);
    }
    public override void OnDestroy() {
        if (!stopped){ Cleanup(); Publish(this,"Bridge off"); }
        base.OnDestroy();
    }
    internal void Confirm(string visibleCode,bool accept) {
        lock(gate) {
            if(!stopped && Code==visibleCode) confirmation?.TrySetResult(accept);
        }
    }
    bool Enrolling => candidate.Length!=0;
    async Task Listen() {
        var reason="Bluetooth unavailable. Check permissions and turn on Bluetooth.";
        try {
            var adapter=Adapter(this);
            if(adapter==null || !adapter.IsEnabled)return;
            string address=Enrolling ? candidate : Trusted(this);
            if(address.Length==0){reason="Pair a computer first.";return;}
            using var listener=adapter.ListenUsingRfcommWithServiceRecord("Hacksoft Bridge",Java.Util.UUID.FromString(Proof.Uuid))!;
            server=listener;
            if(stopped) {listener.Close();return;}
            Report(Enrolling ? "Waiting for pairing · 90 seconds" : "Listening for your computer");
            while(!stopped) {
                if(Enrolling && SystemClock.ElapsedRealtime()>=deadline) {reason="Pairing expired. Tap Pair a computer to retry.";return;}
                BluetoothSocket? socket;
                try {socket=Enrolling ? listener.Accept(1500) : listener.Accept();}
                catch(Java.IO.IOException) when(Enrolling && adapter.IsEnabled && !stopped) {
                    await Task.Delay(150,lifetime.Token); continue;
                }
                if(socket==null) continue;
                connection=socket;
                using(socket) {
                    try {
                        var remote=socket.RemoteDevice;
                        if(stopped || remote==null || !address.Equals(remote.Address,StringComparison.OrdinalIgnoreCase) || remote.BondState!=Bond.Bonded) continue;
                        await Serve(socket,remote,address);
                    } catch(Exception) {
                        if(!stopped && !adapter.IsEnabled)return;
                    } finally {
                        CloseSocket(socket);
                        connection=null;
                        Connected=false;
                        Code=null;
                        if(!stopped) Report(Enrolling ? "Waiting for pairing" : "Listening for your computer");
                    }
                }
            }
        } catch (Exception) { }
        finally {
            if(!stopped)MainExecutor!.Execute(new Java.Lang.Runnable(()=>Shutdown(reason)));
        }
    }

    async Task Serve(BluetoothSocket socket,BluetoothDevice device,string address) {
        using var input=socket.InputStream!;
        using var output=socket.OutputStream!;
        using var watchdog=new Timer(_=>CloseSocket(socket),null,12000,Timeout.Infinite);
        byte[] publicKey=Enrolling ? new byte[64] : Convert.FromBase64String(Pref(this).GetString("key","")!);
        while(!stopped) {
            var challenge=RandomNumberGenerator.GetBytes(33);
            challenge[0]=(byte)(Enrolling?'P':'B');
            output.Write(challenge); output.Flush();
            int cmd=input.ReadByte();
            if(cmd<0)return;
            if(Enrolling) input.ReadExactly(publicKey);
            var signature=new byte[64];
            input.ReadExactly(signature);
            if(stopped || device.BondState!=Bond.Bonded || !Proof.Verify(publicKey,challenge,(byte)cmd,signature)) {
                output.WriteByte((byte)'D'); output.Flush();return;
            }
            byte result=(byte)'O';
            if(Enrolling) {
                long remaining=deadline-SystemClock.ElapsedRealtime();
                if(remaining<=0)return;
                watchdog.Change(remaining+500,Timeout.Infinite);
                var confirm=new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
                lock(gate){confirmation=confirm; Code=Proof.Code(publicKey);}
                Report("Compare the code on both screens");
                bool accepted=await confirm.Task.WaitAsync(TimeSpan.FromMilliseconds(remaining),lifetime.Token);
                lock(gate){
                    confirmation=null; Code=null;
                    if(!accepted || stopped || SystemClock.ElapsedRealtime()>=deadline || device.BondState!=Bond.Bonded)return;
                    if(!Pref(this).Edit()!.PutString("device",address)!.PutString("name",device.Name??"Computer")!
                        .PutString("key",Convert.ToBase64String(publicKey))!.Commit())return;
                    candidate="";
                }
                result=(byte)'A';
            }
            if(!Connected){ Connected=true; Report("Computer connected"); }
            if(cmd=='H') result=await RequestHotspot();
            watchdog.Change(45000,Timeout.Infinite);
            output.WriteByte(result); output.Flush();
        }
    }

    sealed class TetherResult : Java.Lang.Object,TetheringManager.IStartTetheringCallback {
        internal readonly TaskCompletionSource<bool> Done=new(TaskCreationOptions.RunContinuationsAsynchronously);
        public void OnTetheringStarted()=>Done.TrySetResult(true);
        public void OnTetheringFailed(int error)=>Done.TrySetResult(false);
    }
    long lastRequest=-60000;
    async Task<byte> RequestHotspot() {
        if(stopped)return (byte)'D';
        if(SystemClock.ElapsedRealtime()-lastRequest<10000)return (byte)'R';
        lastRequest=SystemClock.ElapsedRealtime();
        try {
            var mgr=(TetheringManager?)GetSystemService(Java.Lang.Class.FromType(typeof(TetheringManager)));
            var req=new TetheringManager.TetheringRequest.Builder((int)TetheringManagerTetheringType.Wifi).Build();
            var cb=new TetherResult();
            if(mgr!=null && !stopped) {
                mgr.StartTethering(req!,MainExecutor!,cb);
                if(await cb.Done.Task.WaitAsync(TimeSpan.FromSeconds(7),lifetime.Token)) {
                    Report("Android accepted the hotspot request"); return (byte)'O';
                }
            }
        } catch(Exception){}
        if(stopped)return (byte)'D';
        Report("Open Mobile Hotspot to finish");
        try {
            var open=PendingIntent.GetActivity(this,2,SettingsIntent(),PendingIntentFlags.Immutable);
            var note=new Notification.Builder(this,Requests).SetSmallIcon(Resource.Drawable.bridge)!
                .SetContentTitle("Hotspot request approved")!.SetContentText("Tap to open Mobile Hotspot and turn it on.")!
                .SetAutoCancel(true)!.SetVisibility(NotificationVisibility.Private)!.SetTimeoutAfter(120000)!
                .SetContentIntent(open)!.Build();
            if(!stopped)Alerts.Notify(42,note!);
        }catch(Exception){}
        return (byte)'M';
    }
}
