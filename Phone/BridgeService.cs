using Android.App;
using Android.Bluetooth;
using Android.Content;
using Android.Content.PM;
using Android.OS;
using Android.Net;
using System.Security.Cryptography;
using Timer = System.Threading.Timer;

namespace Hacksoft.Bridge;

// Android 14+ lets the user swipe an ongoing status away. A dismissal can
// refresh a running listener, but it must never start a stopped service.
[BroadcastReceiver(Name="ca.hacksoft.bridge.StatusDismissed",Exported=false)]
public sealed class StatusDismissed : BroadcastReceiver
{
    public override void OnReceive(Context? context,Intent? intent) => BridgeService.Current?.RestoreNotice();
}

[Service(Name="ca.hacksoft.bridge.ReceiverService", Exported=false,
         ForegroundServiceType=ForegroundService.TypeConnectedDevice)]
public sealed partial class BridgeService : Service
{
    internal static BridgeService? Current;
    internal static string Status = "Bridge off";
    internal static event Action? Changed;
    internal static bool Enabled => Current is { stopped:false };
    internal static ISharedPreferences Pref(Context c) => c.GetSharedPreferences("trust", FileCreationMode.Private)!;
    internal static TrustedComputers Computers(Context c){
        var p=Pref(c);
        return TrustedComputers.Load(p.GetString("computers",null),p.GetString("device","")!,
            SafeName(p.GetString("name","Computer")),p.GetString("key","")!);
    }
    static bool Save(Context c,TrustedComputers computers) => Pref(c).Edit()!
        .PutString("computers",computers.Encode())!.Remove("device")!.Remove("name")!.Remove("key")!.Commit();
    internal static bool HasTrusted(Context c)=>Computers(c).All.Count>0;
    internal static bool Forget(Context c,TrustedComputer pc){
        var service=Current;
        Peer? peer=null;
        bool last;
        lock(service?.gate??typeof(BridgeService)){
            if(service?.Enrolling==true)return false;
            var saved=Computers(c);
            if(!saved.Forget(pc)||!Save(c,saved))return false;
            last=saved.All.Count==0;
            if(service!=null&&service.peers.TryGetValue(pc.Address,out peer))service.Detach(peer);
        }
        if(peer!=null)CloseSocket(peer.Socket);
        if(last)Stop();
        return true;
    }
    internal static BluetoothAdapter? Adapter(Context c) => ((BluetoothManager?)c.GetSystemService(BluetoothService))?.Adapter;
    internal static Intent Screen(Context c) => new Intent(c,typeof(MainActivity)).AddFlags(ActivityFlags.NewTask|ActivityFlags.SingleTop);
    internal static Intent SettingsIntent() => new Intent("android.settings.WIFI_AP_SETTINGS").AddFlags(ActivityFlags.NewTask).SetPackage("com.android.settings");
    internal static void Start(Context c, string? enroll=null) {
        if (Enabled) {
            if(enroll==null||Current?.Enrolling==true)return;
            Stop();
        }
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
    sealed class Peer(BluetoothSocket socket,string address){
        internal readonly BluetoothSocket Socket=socket;
        internal readonly string Address=address;
        internal readonly CancellationTokenSource Closed=new();
        internal string Name="Computer";
        internal byte[]? Tag;
        internal int Status=-1;
        internal uint Rx,Tx;
        internal FileOffer? Offer;
    }
    readonly Dictionary<string,Peer> peers=new(StringComparer.OrdinalIgnoreCase);
    readonly ActiveComputers<Peer> active=new();
    internal bool IsConnected(string address){
        lock(gate)return peers.TryGetValue(address,out var peer)&&active.Has(peer);
    }
    bool Live(Peer peer)=>!stopped && peers.TryGetValue(peer.Address,out var current)&&current==peer;
    void Focus(Peer peer){
        active.Focus(peer);
        Connected=true;
        try{marker??=new SessionMarker();marker.Tag=peer.Tag;}catch(Exception){}
        Report("Computer connected");
    }
    void Detach(Peer peer){
        if(!Live(peer))return;
        peers.Remove(peer.Address);
        peer.Closed.Cancel();
        peer.Offer?.Finish("Transfer interrupted. Reconnect and try again.");
        if(active.Remove(peer)){
            Connected=active.Displayed!=null;
            if(marker!=null)marker.Tag=active.Displayed?.Tag;
            Report(Connected?"Computer connected":"Listening for trusted computers");
        }else if(Enrolling){
            confirmation?.TrySetResult(false);
            Code=null;
            Report("Waiting for pairing");
        }
    }
    internal volatile string? Code;
    internal volatile bool Connected;
    volatile string candidate="";
    long deadline;
    readonly object gate=new();
    TaskCompletionSource<bool>? confirmation;
    readonly CancellationTokenSource lifetime=new();
    NotificationManager Alerts => (NotificationManager)GetSystemService(NotificationService)!;
    const string Listener="bridge", Requests="hotspot", Automation="automation";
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
            Alerts.CreateNotificationChannel(new NotificationChannel(Automation,"Automatic hotspot",NotificationImportance.Low));
            StartForeground(41,Notice("Starting Bluetooth…"),ForegroundService.TypeConnectedDevice);
            if (candidate.Length>0 && Computers(this).Contains(candidate)) throw new InvalidOperationException();
            ObserveHotspot();
            _=Task.Run(Listen);
        } catch (Exception) { Shutdown("Check Nearby devices permission and Bluetooth."); }
        return StartCommandResult.NotSticky;
    }
    volatile int sharing=-1;
    HotspotRecovery recovery=new(HotspotRecovery.Unknown);
    bool MayRestore(bool restartAway){lock(gate)return recovery.Allowed(restartAway);}
    TetheringManager? tethering;
    WifiState? observer;
    internal static string SafeName(string? value) {
        string name=new string((value??"").Where(c=>!char.IsControl(c)&&c!='\u2028'&&c!='\u2029').Take(48).ToArray()).Trim();
        // A remote name must not trigger the user's notification-based Samsung routine.
        if(name.Length==0||name.Contains(RoutineTrigger,StringComparison.OrdinalIgnoreCase)||
           name.Contains(StopTrigger,StringComparison.OrdinalIgnoreCase))return "Computer";
        return char.IsHighSurrogate(name[^1])?name[..^1]:name;
    }
    Notification Notice(string text) {
        string[] lines;
        lock(gate){
            var pc=active.Displayed;
            lines=ConnectionLines.Format(pc!=null,pc?.Name??"",pc?.Status??-1,sharing,pc?.Rx??0,pc?.Tx??0);
        }
        var expanded=new Notification.InboxStyle();
        foreach(var line in lines)expanded.AddLine(line);
        return new Notification.Builder(this,Listener)
            .SetSmallIcon(Resource.Drawable.bridge)!.SetContentTitle("Hacksoft Android Bridge")!
            .SetContentText(Connected&&text=="Computer connected" ? lines[0] : text)!
            .SetContentIntent(PendingIntent.GetActivity(this,1,Screen(this),PendingIntentFlags.Immutable))!
            .SetDeleteIntent(PendingIntent.GetBroadcast(this,41,new Intent(this,typeof(StatusDismissed)),PendingIntentFlags.Immutable))!
            .SetStyle(expanded)!.SetOngoing(true)!.SetAutoCancel(false)!.SetOnlyAlertOnce(true)!.SetVisibility(NotificationVisibility.Private)!.Build()!;
    }
    internal async void RestoreNotice(){
        if(stopped||Current!=this)return;
        try{
            // Let System UI finish removing the old row. No polling or new alert.
            await Task.Delay(600,lifetime.Token);
            if(!stopped&&Current==this)RefreshNotice();
        }catch(System.OperationCanceledException){}
    }
    void RefreshNotice(){
        MainExecutor!.Execute(new Java.Lang.Runnable(()=>{
            if(stopped||Current!=this)return;
            try{ Alerts.Notify(41,Notice(Connected?"Computer connected":Status)); }catch(Exception){}
        }));
    }
    void ObserveHotspot(){
        try{
            tethering=(TetheringManager?)GetSystemService(Java.Lang.Class.FromType(typeof(TetheringManager)));
            recovery=new HotspotRecovery(Pref(this).GetInt("hotspotState",HotspotRecovery.Unknown));
            observer=new WifiState{Changed=on=>{
                if(stopped)return;
                lock(gate){
                    sharing=on?1:0;
                    recovery.Observe(on,Connected);
                    Pref(this).Edit()!.PutInt("hotspotState",recovery.Saved)!.Apply();
                }
                RefreshNotice();
            }};
            tethering?.RegisterTetheringEventCallback(MainExecutor!,observer);
        }catch(Exception){observer=null;}
    }
    // An authorized local ADB transport can read a short-lived session marker.
    // No commands, credentials, serial numbers or persistent identifiers are exchanged here.
    sealed class SessionMarker : IDisposable {
        const string Endpoint="ca.hacksoft.bridge.status.v1";
        readonly LocalServerSocket listener=new(Endpoint);
        internal volatile byte[]? Tag;
        volatile bool closed;
        internal SessionMarker(){
            _=Task.Run(()=>{
                while(!closed){
                    try{
                        using var peer=listener.Accept();
                        if(peer==null)return;
                        try{
                            if(!closed&&Tag is byte[] tag){peer.OutputStream!.Write(tag);peer.OutputStream.Flush();}
                        }catch(Exception){}
                        finally{try{peer.Close();}catch(Exception){}}
                    }catch(Exception){break;}
                }
            });
        }
        public void Dispose(){
            closed=true;Tag=null;
            // Release a pending Accept even on phones where Close alone leaves it blocked.
            try{
                using var wake=new LocalSocket();
                wake.Connect(new LocalSocketAddress(Endpoint));
                wake.Close();
            }catch(Exception){}
            try{listener.Close();}catch(Exception){}
        }
    }
    SessionMarker? marker;
    void Report(string text) {
        MainExecutor!.Execute(new Java.Lang.Runnable(()=>{
            if (stopped || Current!=this) return;
            Publish(this,text);
            try { Alerts.Notify(41,Notice(text)); } catch (Exception) {}
        }));
    }
    static void CloseSocket(BluetoothSocket? peer) {try{peer?.Close();}catch(Exception){}}
    void Cleanup() {
        Peer[] closing;
        lock(gate) {
            if(stopped)return;
            stopped=true;
            closing=peers.Values.ToArray();
            peers.Clear();
            foreach(var peer in closing){active.Remove(peer);peer.Closed.Cancel();peer.Offer?.Finish("Bridge stopped.");}
            lifetime.Cancel();
            confirmation?.TrySetResult(false);
            Code=null;
            Connected=false;
        }
        if(observer!=null)try{tethering?.UnregisterTetheringEventCallback(observer);}catch(Exception){}
        foreach(var peer in closing)CloseSocket(peer.Socket);
        marker?.Dispose();
        try {server?.Close();} catch(Exception){}
        try {Alerts.Cancel(42); Alerts.Cancel(43);} catch(Exception){}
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
    internal bool Enrolling => candidate.Length!=0;
    async Task Listen() {
        var reason="Bluetooth unavailable. Check permissions and turn on Bluetooth.";
        try {
            var adapter=Adapter(this);
            if(adapter==null || !adapter.IsEnabled)return;
            if(!Enrolling&&!HasTrusted(this)){reason="Pair a computer first.";return;}
            using var listener=adapter.ListenUsingRfcommWithServiceRecord("Hacksoft Android Bridge",Java.Util.UUID.FromString(Proof.Uuid))!;
            server=listener;
            if(stopped){listener.Close();return;}
            Report(Enrolling?"Waiting for pairing · 90 seconds":"Listening for trusted computers");
            while(!stopped) {
                if(Enrolling && SystemClock.ElapsedRealtime()>=deadline){reason="Pairing expired. Tap Pair a computer to retry.";return;}
                BluetoothSocket? socket;
                bool timedAccept=Enrolling;
                try {socket=timedAccept ? listener.Accept(1500) : listener.Accept();}
                catch(Java.IO.IOException) when(adapter.IsEnabled && !stopped && timedAccept) {
                    await Task.Delay(150,lifetime.Token);continue;
                }
                if(socket==null)continue;
                bool handedOff=false;
                try{
                    var device=socket.RemoteDevice;
                    if(device?.Address is not string address||device.BondState!=Bond.Bonded)continue;
                    lock(gate){
                        if(stopped||peers.ContainsKey(address))continue;
                        var trusted=Computers(this).Find(address);
                        if(Enrolling?!StringComparer.OrdinalIgnoreCase.Equals(candidate,address):trusted==null)continue;
                        var peer=new Peer(socket,address);
                        peers.Add(address,peer);
                        _=Task.Run(()=>HandlePeer(peer,device,trusted));
                        handedOff=true;
                    }
                }finally{if(!handedOff){CloseSocket(socket);socket.Dispose();}}
            }
        }catch(Exception){}
        finally{
            if(!stopped)MainExecutor!.Execute(new Java.Lang.Runnable(()=>Shutdown(reason)));
        }
    }
    async Task HandlePeer(Peer peer,BluetoothDevice device,TrustedComputer? trusted){
        using(peer.Socket)
        using(peer.Closed){
            try {await Serve(peer,device,trusted);}
            catch(Exception){/* A failed or disconnected peer must not stop other PCs. */}
            finally{
                lock(gate)Detach(peer);
                CloseSocket(peer.Socket);
            }
        }
    }

    async Task Serve(Peer peer,BluetoothDevice device,TrustedComputer? trusted) {
        var socket=peer.Socket;
        using var input=socket.InputStream!;
        using var output=socket.OutputStream!;
        using var watchdog=new Timer(_=>CloseSocket(socket),null,12000,Timeout.Infinite);
        bool pairing=trusted==null;
        byte[] publicKey=pairing?new byte[64]:Convert.FromBase64String(trusted!.Key);
        while(!stopped&&!peer.Closed.IsCancellationRequested){
            var challenge=RandomNumberGenerator.GetBytes(33);
            if(peer.Tag!=null){
                // Preserve the AUTO prefix for older clients. Leave 16 fresh random bytes.
                "HBS2RATEAUTOOFF"u8.CopyTo(challenge.AsSpan(1));
                challenge[16]=(byte)(sharing switch {1=>'1',0=>'0',_=>'?'});
            }
            FileOffer? offer;
            lock(gate)offer=peer.Offer;
            if(offer!=null)"HBS2RATEFILE"u8.CopyTo(challenge.AsSpan(1));
            challenge[0]=(byte)(pairing?'P':'B');
            output.Write(challenge);output.Flush();
            int cmd=input.ReadByte();
            if(cmd<0)return;
            if(pairing)input.ReadExactly(publicKey);
            byte[] speed=Proof.HasRates((byte)cmd)?new byte[8]:Array.Empty<byte>();
            if(speed.Length>0)input.ReadExactly(speed);
            var signature=new byte[64];
            input.ReadExactly(signature);
            if(stopped||device.BondState!=Bond.Bonded||!Proof.Verify(publicKey,challenge,(byte)cmd,signature,speed)){
                output.WriteByte((byte)'D');output.Flush();return;
            }
            byte result=(byte)'O';
            if(pairing){
                long remaining=deadline-SystemClock.ElapsedRealtime();
                if(remaining<=0)return;
                watchdog.Change(remaining+500,Timeout.Infinite);
                var confirm=new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
                lock(gate){
                    if(!Live(peer)||!StringComparer.OrdinalIgnoreCase.Equals(candidate,peer.Address))return;
                    confirmation=confirm;Code=Proof.Code(publicKey);
                }
                Report("Compare the code on both screens");
                bool accepted=await confirm.Task.WaitAsync(TimeSpan.FromMilliseconds(remaining),peer.Closed.Token);
                lock(gate){
                    confirmation=null;Code=null;
                    if(!accepted||!Live(peer)||SystemClock.ElapsedRealtime()>=deadline||device.BondState!=Bond.Bonded)return;
                    var saved=Computers(this);
                    if(!saved.Add(peer.Address,SafeName(device.Name),Convert.ToBase64String(publicKey))||!Save(this,saved))return;
                    candidate="";pairing=false;
                }
                result=(byte)'A';
            }
            lock(gate){
                if(!Live(peer))return;
                if(peer.Tag==null){
                    peer.Name=SafeName(device.Name??trusted?.Name);
                    peer.Tag=challenge[1..13];
                    Focus(peer);
                }else if(Proof.IsStatus((byte)cmd)){
                    int next=cmd&31;
                    uint rx=speed.Length==8?System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(speed):0;
                    uint tx=speed.Length==8?System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(speed.AsSpan(4)):0;
                    if(next!=peer.Status||rx!=peer.Rx||tx!=peer.Tx){
                        peer.Status=next;peer.Rx=rx;peer.Tx=tx;
                        if(peer==active.Displayed)RefreshNotice();
                    }
                }else if(cmd=='H'||cmd=='R'||cmd=='T'||cmd=='X')Focus(peer);
            }
            if(offer!=null){
                if(cmd=='F'){
                    lock(gate)if(!Live(peer)||peer.Offer!=offer)return;
                    watchdog.Change(150000,Timeout.Infinite);
                    output.WriteByte((byte)'O');
                    Transfer(offer,input,output,watchdog,peer.Closed.Token);
                    lock(gate)peer.Offer=null;
                    watchdog.Change(45000,Timeout.Infinite);
                    continue;
                }
                offer.Finish("Update Hacksoft Android Bridge on the PC to receive files.");
                lock(gate)peer.Offer=null;
            }
            if(cmd=='H'||cmd=='R'||cmd=='T')result=await RequestHotspot(peer,cmd!='H',cmd=='T');
            else if(cmd=='X')result=await StopSharing(peer);
            watchdog.Change(45000,Timeout.Infinite);
            output.WriteByte(result);output.Flush();
        }
    }

    // This string is also the Samsung routine's filter. Never use it in service
    // status messages, pairing, or any notification without a signed H request.
    internal const string RoutineTrigger="Hotspot request approved";
    internal const string StopTrigger="Stop sharing approved";
    sealed class WifiState : Java.Lang.Object,TetheringManager.ITetheringEventCallback {
        internal Action<bool>? Changed;
        internal readonly TaskCompletionSource<bool> Initial=new(TaskCreationOptions.RunContinuationsAsynchronously);
        internal readonly TaskCompletionSource<bool> Active=new(TaskCreationOptions.RunContinuationsAsynchronously);
        public void OnTetheredInterfacesChanged(ICollection<TetheringInterface> interfaces) {
            bool wifi=interfaces.Any(i=>(int)i.Type==(int)TetheringManagerTetheringType.Wifi);
            if(wifi) Active.TrySetResult(true);
            Initial.TrySetResult(wifi);
            Changed?.Invoke(wifi);
        }
    }
    sealed class TetherResult : Java.Lang.Object,TetheringManager.IStartTetheringCallback {
        internal readonly TaskCompletionSource<int> Done=new(TaskCreationOptions.RunContinuationsAsynchronously);
        public void OnTetheringStarted()=>Done.TrySetResult(0);
        public void OnTetheringFailed(int error)=>Done.TrySetResult(error);
    }
    long lastRequest=-60000;
    byte ConfirmHotspot() {
        try { Alerts.Cancel(42); Alerts.Cancel(43); } catch(Exception){}
        Report("Wi-Fi hotspot is on");
        return (byte)'O';
    }
    bool SendTrigger(Peer peer,bool stop=false) {
        try {
            if(stopped || !Alerts.AreNotificationsEnabled() ||
               Alerts.GetNotificationChannel(Automation)?.Importance==NotificationImportance.None)return false;
            Alerts.Cancel(42);
            Alerts.Cancel(43);
            var note=new Notification.Builder(this,Automation).SetSmallIcon(Resource.Drawable.bridge)!
                .SetContentTitle(stop?StopTrigger:RoutineTrigger)!
                .SetContentText(stop?"Stopping Wi-Fi sharing":RoutineTrigger+" · Starting Wi-Fi sharing")!
                .SetVisibility(NotificationVisibility.Private)!.SetTimeoutAfter(12000)!.Build();
            lock(gate){
                if(!Live(peer))return false;
                Alerts.Notify(42,note!);
            }
            return true;
        }catch(Exception){return false;}
    }
    readonly SemaphoreSlim hotspotGate=new(1,1);
    sealed class StopResult : Java.Lang.Object,TetheringManager.IStopTetheringCallback {
        internal readonly TaskCompletionSource<bool> Done=new(TaskCreationOptions.RunContinuationsAsynchronously);
        public void OnStopTetheringSucceeded()=>Done.TrySetResult(true);
        public void OnStopTetheringFailed(int error)=>Done.TrySetResult(false);
    }
    async Task<byte> StopSharing(Peer peer){
        if(!hotspotGate.Wait(0))return (byte)'R';
        try{
            var token=peer.Closed.Token;
            if(sharing<0)return (byte)'N';
            if(sharing==1&&tethering!=null){
                try{
                    var cb=new StopResult();
                    var req=new TetheringManager.TetheringRequest.Builder((int)TetheringManagerTetheringType.Wifi).Build();
                    lock(gate){
                        if(!Live(peer))return (byte)'D';
                        tethering.StopTethering(req!,MainExecutor!,cb);
                    }
                    if(await cb.Done.Task.WaitAsync(TimeSpan.FromMilliseconds(1500),token))
                        for(int i=0;i<15&&sharing==1;i++)await Task.Delay(100,token);
                }catch(Exception) when(!token.IsCancellationRequested){}
            }
            token.ThrowIfCancellationRequested();
            // Samsung can restrict direct tethering control. Use a distinct Off-only rule.
            if(sharing==1&&SendTrigger(peer,true))
                for(int i=0;i<75&&sharing==1;i++)await Task.Delay(100,token);
            if(sharing!=0){
                Report("Cannot confirm hotspot stop. Check Hotspot setup.");
                return (byte)'N';
            }
            lastRequest=-60000;
            try{Alerts.Cancel(42);Alerts.Cancel(43);}catch(Exception){}
            Report("Wi-Fi hotspot is off");
            return (byte)'X';
        }finally{hotspotGate.Release();}
    }
    async Task<byte> RequestHotspot(Peer peer,bool automatic,bool restartAway) {
        if(!hotspotGate.Wait(0))return (byte)'R';
        try{return await StartSharing(peer,automatic,restartAway);}
        finally{hotspotGate.Release();}
    }
    async Task<byte> StartSharing(Peer peer,bool automatic,bool restartAway) {
        if(automatic&&!MayRestore(restartAway))return (byte)'S';
        var token=peer.Closed.Token;
        if(token.IsCancellationRequested)return (byte)'D';
        if(SystemClock.ElapsedRealtime()-lastRequest<10000)return (byte)'R';
        lastRequest=SystemClock.ElapsedRealtime();
        var watch=new WifiState();
        TetheringManager? manager=null;
        bool registered=false,signal=false;
        string reason="Tethering service unavailable";
        // Allow the PC to receive the reply within its 13.5 second read timeout.
        long until=lastRequest+11000;
        try {
            try {
                manager=(TetheringManager?)GetSystemService(Java.Lang.Class.FromType(typeof(TetheringManager)));
                if(manager!=null){
                    manager.RegisterTetheringEventCallback(MainExecutor!,watch);
                    registered=true;
                    if(await watch.Initial.Task.WaitAsync(TimeSpan.FromMilliseconds(1000),token))
                        return ConfirmHotspot();
                }
            } catch(Exception ex){ reason="Status check: "+ex.GetType().Name; }
            if(token.IsCancellationRequested)return (byte)'D';
            if(watch.Active.Task.IsCompletedSuccessfully)return ConfirmHotspot();
            if(manager!=null){
                try{
                    var req=new TetheringManager.TetheringRequest.Builder((int)TetheringManagerTetheringType.Wifi).Build();
                    var cb=new TetherResult();
                    lock(gate){
                        if(!Live(peer))return (byte)'D';
                        if(automatic&&!MayRestore(restartAway))return (byte)'S';
                        manager.StartTethering(req!,MainExecutor!,cb);
                    }
                    int result=await cb.Done.Task.WaitAsync(TimeSpan.FromMilliseconds(1600),token);
                    reason=result==0 ? "Start accepted, waiting for Wi-Fi" : "Android tethering error "+result;
                    if(result==0 && registered)
                        await Task.WhenAny(watch.Active.Task,Task.Delay(1500,token));
                }catch(Exception ex){ reason="Direct start: "+ex.GetType().Name; }
            }
            if(token.IsCancellationRequested)return (byte)'D';
            if(watch.Active.Task.IsCompletedSuccessfully)return ConfirmHotspot();
            if(automatic&&!MayRestore(restartAway))return (byte)'S';
            signal=SendTrigger(peer);
            Report(signal ? "Waiting for the hotspot" : "Check notification access");
            long left=until-SystemClock.ElapsedRealtime();
            if(registered && left>0)
                await Task.WhenAny(watch.Active.Task,Task.Delay((int)left,token));
            if(token.IsCancellationRequested)return (byte)'D';
            if(watch.Active.Task.IsCompletedSuccessfully)return ConfirmHotspot();
        } finally {
            if(registered)try{manager!.UnregisterTetheringEventCallback(watch);}catch(Exception){}
        }
        if(token.IsCancellationRequested)return (byte)'D';
        Report(!signal ? "Allow hotspot notifications" :
            !registered ? "Cannot read Wi-Fi tethering status" : "Hotspot unconfirmed · "+reason);
        try {
            var open=PendingIntent.GetActivity(this,2,SettingsIntent(),PendingIntentFlags.Immutable);
            var note=new Notification.Builder(this,Requests).SetSmallIcon(Resource.Drawable.bridge)!
                .SetContentTitle("Hotspot not confirmed")!.SetContentText("Check your routine or tap for Mobile Hotspot settings.")!
                .SetAutoCancel(true)!.SetVisibility(NotificationVisibility.Private)!.SetTimeoutAfter(120000)!
                .SetContentIntent(open)!.Build();
            if(!token.IsCancellationRequested)Alerts.Notify(43,note!);
        }catch(Exception){}
        return (byte)'M';
    }
}
