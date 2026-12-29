using Android.App;
using Android.Content;
using Android.Content.PM;
using Android.Content.Res;
using Android.Graphics;
using Android.Graphics.Drawables;
using Android.OS;
using Android.Views;
using Android.Widget;
using Color = Android.Graphics.Color;
using Icon = Android.Graphics.Drawables.Icon;
using P = Android.Manifest.Permission;
using Orientation = Android.Widget.Orientation;

namespace Hacksoft.Bridge;

[Activity(Name="ca.hacksoft.bridge.MainActivity",MainLauncher=true,Exported=true,LaunchMode=LaunchMode.SingleTop)]
[IntentFilter(new[]{"android.service.quicksettings.action.QS_TILE_PREFERENCES"},Categories=new[]{"android.intent.category.DEFAULT"})]
public sealed class MainActivity : Activity
{
    bool dark;
    LinearLayout content=null!;
    TextView state=null!, hint=null!, trust=null!, code=null!;
    Button power=null!, pair=null!, allow=null!, reject=null!, permissions=null!;
    LinearLayout verify=null!,computers=null!;
    string rowsState="";
    string displayed="";
    int D(int v)=>(int)(v*Resources!.DisplayMetrics!.Density+.5);
    Color C(string light,string night)=>Color.ParseColor(dark?night:light);
    Color Ink=>C("#102D41","#F0F6FB");
    Color Muted=>C("#486177","#AEC1D1");
    Color Accent=>C("#006C60","#69E4CB");
    GradientDrawable Surface(Color bg,int radius) {
        var d=new GradientDrawable(); d.SetColor(bg); d.SetCornerRadius(D(radius));return d;
    }
    LinearLayout Box(LinearLayout parent,Color background) {
        var card=new LinearLayout(this){Orientation=Orientation.Vertical,Background=Surface(background,21)};
        card.SetPadding(D(18),D(16),D(18),D(16));
        var lp=new LinearLayout.LayoutParams(-1,-2);lp.SetMargins(0,D(14),0,0);
        parent.AddView(card,lp); return card;
    }
    TextView Text(LinearLayout parent,string value,int size,Color color,bool bold=false) {
        var label=new TextView(this){Text=value,TextSize=size};
        label.SetTextColor(color);label.SetPadding(0,D(2),0,D(3));
        if(bold) label.SetTypeface(Typeface.Default,TypefaceStyle.Bold);
        parent.AddView(label,new LinearLayout.LayoutParams(-1,-2));return label;
    }
    Button ActionButton(LinearLayout parent,string label,Action click,bool primary=false) {
        var btn=new Button(this){Text=label,TextSize=16};
        btn.SetAllCaps(false);btn.SetMinHeight(D(49));
        btn.SetTextColor(primary?C("#FFFFFF","#00382E"):Ink);
        btn.Background=Surface(primary?Accent:C("#E6EEF4","#283D50"),14);
        var lp=new LinearLayout.LayoutParams(-1,-2);lp.SetMargins(0,D(10),0,0);
        parent.AddView(btn,lp);
        btn.Click+=(_,_)=>{try{click();}catch(Exception){Info("Action unavailable. Check Bluetooth and app permissions.");}};
        return btn;
    }
    void Info(string msg)=>Toast.MakeText(this,msg,ToastLength.Long)?.Show();
    bool Allowed(string p)=>CheckSelfPermission(p)==Permission.Granted;
    bool CanConnect=>Allowed(P.BluetoothConnect);
    void AskPermissions() {
        var needed=new[]{P.BluetoothConnect,P.PostNotifications}.Where(x=>!Allowed(x)).ToArray();
        if(needed.Length>0)RequestPermissions(needed,45);
    }
    protected override void OnCreate(Bundle? savedInstanceState) {
        base.OnCreate(savedInstanceState);
        dark=(Resources!.Configuration!.UiMode&UiMode.NightMask)==UiMode.NightYes;
        var scroll=new ScrollView(this){FillViewport=true};
        scroll.SetBackgroundColor(C("#F2F6FA","#0D1823"));
        content=new LinearLayout(this){Orientation=Orientation.Vertical};
        content.SetPadding(D(20),D(50),D(20),D(48));
        scroll.AddView(content);
        SetContentView(scroll);
        Text(content,"H A C K S O F T",12,Accent,true);
        var version=PackageManager!.GetPackageInfo(PackageName!,Android.Content.PM.PackageManager.PackageInfoFlags.Of(0L))!.VersionName;
        const string title="Android Bridge";
        var heading=new Android.Text.SpannableString(title+"  "+version);
        heading.SetSpan(new Android.Text.Style.RelativeSizeSpan(0.57f),title.Length,heading.Length(),Android.Text.SpanTypes.ExclusiveExclusive);
        Text(content,"",28,Ink,true).TextFormatted=heading;
        var status=Box(content,C("#DAF5ED","#123B39"));
        state=Text(status,"",21,Accent,true);
        hint=Text(status,"",14,Ink);
        power=ActionButton(status,"Turn on bridge",Toggle,true);
        verify=Box(content,C("#FFF1D0","#463927"));
        Text(verify,"Verify this computer",19,Ink,true);
        Text(verify,"Only approve if the code matches the one on your PC.",14,Ink);
        code=Text(verify,"",24,Ink,true);
        allow=ActionButton(verify,"Codes match • Approve",()=>Confirm(true),true);
        reject=ActionButton(verify,"Reject",()=>Confirm(false));
        var computer=Box(content,C("#FFFFFF","#172838"));
        Text(computer,"Trusted computers",18,Ink,true);
        trust=Text(computer,"",15,Muted);
        permissions=ActionButton(computer,"Allow nearby devices and alerts",AskPermissions);
        computers=new LinearLayout(this){Orientation=Orientation.Vertical};
        computer.AddView(computers,new LinearLayout.LayoutParams(-1,-2));
        pair=ActionButton(computer,"Pair a computer",Pair);
        var files=Box(content,C("#FFFFFF","#172838"));
        Text(files,"File transfer",18,Ink,true);
        ActionButton(files,"Send files to PC",()=>StartActivity(new Intent(this,typeof(SendActivity))));
        var quick=Box(content,C("#FFFFFF","#172838"));
        Text(quick,"Quick Settings",18,Ink,true);
        Text(quick,"Tap the tile to switch the bridge on or off. Hold it to open these settings.",14,Muted);
        ActionButton(quick,"Add bridge tile",AddTile);
        ActionButton(quick,"Open Mobile Hotspot",()=>StartActivity(BridgeService.SettingsIntent()));
        var help=Box(content,C("#FFFFFF","#172838"));
        Text(help,"Help",18,Ink,true);
        ActionButton(help,"User manual",ShowManual);
        ActionButton(help,"Hotspot setup",ShowHotspotSetup);
    }
    void ShowHotspotSetup(){
        var scroll=new ScrollView(this);
        var body=new LinearLayout(this){Orientation=Orientation.Vertical};
        body.SetPadding(D(22),D(12),D(22),D(16));
        body.SetBackgroundColor(C("#FFFFFF","#172838"));
        scroll.AddView(body);
        if(string.Equals(Build.Manufacturer,"samsung",StringComparison.OrdinalIgnoreCase)){
            Text(body,"Automatic setup from Windows",18,Ink,true);
            Text(body,"Connect this phone to ADB by USB or Wi-Fi. Keep it unlocked in portrait mode.",15,Ink);
            Text(body,"On your PC, select Set up automatic hotspot. Leave the phone untouched while the PC checks Samsung Modes and Routines. Approve any permission prompts you accept.",15,Ink);
            Text(body,"The PC checks the On and Off routines separately and creates missing routines. If it finds a possible match, check that routine before adding one.",15,Muted);
            Text(body,"Manual setup",18,Ink,true);
            Text(body,"Use these steps only if automatic setup cannot finish.",15,Muted);
            Text(body,"1. In Routines, tap +. Under If, select Notification received.",15,Ink);
            Text(body,"2. Select only Hacksoft Android Bridge. Under Keywords, enter this phrase.",15,Ink);
            Text(body,BridgeService.RoutineTrigger,16,Accent,true).SetTextIsSelectable(true);
            Text(body,"3. Under Then, select Mobile Hotspot → On. Save as Hacksoft Bridge Hotspot.",15,Ink);
            Text(body,"4. Create a separate routine with the same app filter and this keyword.",15,Ink);
            Text(body,BridgeService.StopTrigger,16,Accent,true).SetTextIsSelectable(true);
            Text(body,"5. Select Mobile Hotspot → Off. Save as Hacksoft Stop Sharing.",15,Ink);
            Text(body,"Leave bridge notifications on. If your phone lacks either filter, skip manual setup.",14,Muted);
            ActionButton(body,"Open Modes and Routines",()=>StartActivity(
                new Intent("com.samsung.android.app.routines.action.SETTINGS").SetPackage("com.samsung.android.app.routines")));
        }else{
            Text(body,"Set up the phone hotspot",18,Ink,true);
            Text(body,"Set a hotspot name and password. Turn on sharing once and connect your PC in Windows Wi-Fi settings. Choose the saved network in Bridge Settings.",15,Ink);
            Text(body,"Select Turn on mobile hotspot on the PC. If Android asks you to finish on the phone, tap the notification or open Mobile Hotspot.",15,Ink);
            ActionButton(body,"Open Mobile Hotspot",()=>StartActivity(BridgeService.SettingsIntent()));
        }
        new AlertDialog.Builder(this)!.SetTitle("Hotspot setup")!.SetView(scroll)!
            .SetPositiveButton("Close",(_,_)=>{})!.Show();
    }
    protected override void OnStart() {base.OnStart(); BridgeService.Changed+=Update;}
    protected override void OnStop() {BridgeService.Changed-=Update;base.OnStop();}
    protected override void OnResume(){base.OnResume();Refresh();}
    public override void OnRequestPermissionsResult(int requestCode,string[] permissions,Permission[] grantResults) {
        base.OnRequestPermissionsResult(requestCode,permissions,grantResults);
        Refresh();
        if (!CanConnect) Info("Allow Nearby devices in Settings → Apps → Hacksoft Android Bridge → Permissions.");
    }
    void Update()=>RunOnUiThread(Refresh);
    void Refresh() {
        var saved=BridgeService.Computers(this);
        bool trusted=saved.All.Count>0,on=BridgeService.Enabled,enrolling=BridgeService.Current?.Enrolling==true;
        state.Text=BridgeService.Status;
        hint.Text=enrolling?"On the PC, select this phone and click Pair. Keep this screen open.":
            on?"Trusted computers can connect automatically.":"Turning the bridge off stops remote requests. It leaves your hotspot unchanged.";
        power.Text=on?"Turn off bridge":trusted?"Turn on bridge":"Set up bridge";
        displayed=BridgeService.Current?.Code??"";
        code.Text=displayed; verify.Visibility=displayed.Length==0?ViewStates.Gone:ViewStates.Visible;
        trust.Text=trusted?"Each computer must be approved once. Forget removes access for that computer.":
            "Pair your PC in Bluetooth settings first. Then select it below and compare the codes.";
        pair.Text=enrolling?"Cancel pairing":trusted?"Pair another computer":"Pair a computer";
        var connected=saved.All.Where(pc=>BridgeService.Current?.IsConnected(pc.Address)==true).Select(pc=>pc.Address).ToHashSet();
        string snapshot=saved.Encode()+"|"+enrolling+"|"+string.Join(",",connected);
        if(snapshot!=rowsState){
            rowsState=snapshot;
            computers.RemoveAllViews();
            foreach(var pc in saved.All){
                var row=Box(computers,C("#F2F6FA","#102131"));
                Text(row,pc.Label,16,Ink,true);
                bool online=connected.Contains(pc.Address);
                Text(row,online?"Connected":"Saved",14,online?Accent:Muted,true);
                if(!enrolling){
                    var forget=ActionButton(row,"Forget",()=>Forget(pc));
                    forget.ContentDescription="Forget "+pc.Label;
                    forget.SetTextColor(C("#9F2329","#FFA8A8"));
                }
            }
        }
        permissions.Visibility=CanConnect && Allowed(P.PostNotifications)?ViewStates.Gone:ViewStates.Visible;
    }
    bool Ready() {
        if (!CanConnect){AskPermissions();return false;}
        if (BridgeService.Adapter(this)?.IsEnabled!=true){StartActivity(new Intent(Android.Provider.Settings.ActionBluetoothSettings));return false;}
        return true;
    }
    void Toggle() {
        if(BridgeService.Enabled){BridgeService.Stop();return;}
        if(!BridgeService.HasTrusted(this)){Pair();return;}
        if(Ready()) BridgeService.Start(this);
    }
    void Confirm(bool yes) {
        if(((KeyguardManager)GetSystemService(KeyguardService)!).IsDeviceLocked)return;
        BridgeService.Current?.Confirm(displayed,yes);
        if(!yes) BridgeService.Stop();
        verify.Visibility=ViewStates.Gone;
    }
    void Forget(TrustedComputer pc){
        bool last=BridgeService.Computers(this).All.Count==1;
        new AlertDialog.Builder(this)!.SetTitle("Forget "+pc.Label+"?")!
            .SetMessage((last?"The bridge will stop. ":"")+"This computer will need approval again. Other computers and Android Bluetooth pairings stay saved.")!
            .SetNegativeButton("Cancel",(_,_)=>{})!.SetPositiveButton("Forget",(_,_)=>{
                if(((KeyguardManager)GetSystemService(KeyguardService)!).IsDeviceLocked)return;
                if(!BridgeService.Forget(this,pc))Info("Could not update trusted computers. Try again.");
                Refresh();
            })!.Show();
    }
    void Pair() {
        if(BridgeService.Current?.Enrolling==true){BridgeService.Stop();return;}
        if(!Ready())return;
        var saved=BridgeService.Computers(this);
        var devices=BridgeService.Adapter(this)!.BondedDevices!.Where(d=>d.Address!=null&&!saved.Contains(d.Address)).OrderBy(d=>d.Name).ToArray();
        var names=devices.Select(d=>BridgeService.SafeName(d.Name)+"  ·  "+d.Address![^5..]).ToArray();
        new AlertDialog.Builder(this)!.SetTitle(devices.Length>0?"Select your paired PC":"Pair another PC in Bluetooth settings")!
            .SetItems(names,(_,e)=>BridgeService.Start(this,devices[e.Which].Address))!
            .SetNeutralButton("Bluetooth settings",(_,_)=>StartActivity(new Intent(Android.Provider.Settings.ActionBluetoothSettings)))!
            .SetNegativeButton("Cancel",(_,_)=>{})!.Show();
    }
    void ShowManual(){
        using var stream=typeof(MainActivity).Assembly.GetManifestResourceStream("Bridge.AndroidManual");
        if(stream==null){Info("User manual unavailable. Reinstall Hacksoft Android Bridge.");return;}
        using var reader=new StreamReader(stream);
        var topics=reader.ReadToEnd().Replace("\r","").Split("\n## ").Skip(1)
            .Select(section=>section.Split('\n',2)).Where(parts=>parts.Length==2).ToArray();
        new AlertDialog.Builder(this)!.SetTitle("Android user manual")!
            .SetItems(topics.Select(t=>t[0]).ToArray(),(_,e)=>{
                var topic=topics[e.Which];
                new AlertDialog.Builder(this)!.SetTitle(topic[0])!.SetMessage(topic[1].Trim())!
                    .SetNeutralButton("All topics",(_,_)=>ShowManual())!
                    .SetPositiveButton("Close",(_,_)=>{})!.Show();
            })!.SetNegativeButton("Close",(_,_)=>{})!.Show();
    }
    void AddTile() {
        var bar=(StatusBarManager)GetSystemService(StatusBarService)!;
        bar.RequestAddTileService(BridgeTile.Id(this),"Hacksoft Android Bridge", Icon.CreateWithResource(this,Resource.Drawable.bridge)!,MainExecutor!,new TileResponse(this));
    }
    sealed class TileResponse(MainActivity owner):Java.Lang.Object,Java.Util.Functions.IConsumer {
        public void Accept(Java.Lang.Object? value) {
            owner.Info(value?.ToString() switch {"1"=>"The tile is already in Quick Settings.","2"=>"Bridge tile added.",_=>"Open Quick Settings and use Edit to add Hacksoft Android Bridge."});
        }
    }
}
