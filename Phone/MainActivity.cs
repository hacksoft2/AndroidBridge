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
    LinearLayout verify=null!;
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
        Text(content,"Bluetooth bridge",30,Ink,true);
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
        Text(computer,"Trusted computer",18,Ink,true);
        trust=Text(computer,"",15,Muted);
        permissions=ActionButton(computer,"Allow nearby devices and alerts",AskPermissions);
        pair=ActionButton(computer,"Pair a computer",Pair);
        var quick=Box(content,C("#FFFFFF","#172838"));
        Text(quick,"Quick Settings",18,Ink,true);
        Text(quick,"Tap the tile to switch the bridge on or off. Hold it to open these settings.",14,Muted);
        ActionButton(quick,"Add bridge tile",AddTile);
        ActionButton(quick,"Open Mobile Hotspot",()=>StartActivity(BridgeService.SettingsIntent()));
        if(string.Equals(Build.Manufacturer,"samsung",StringComparison.OrdinalIgnoreCase)){
            var automation=Box(content,C("#FFFFFF","#172838"));
            Text(automation,"Automatic hotspot",18,Ink,true);
            Text(automation,"Set up one Samsung routine. Use both filters so only an approved request starts sharing.",14,Muted);
            Text(automation,"1. In Routines, tap +. Under If, select Notification received.",15,Ink);
            Text(automation,"2. Select only Hacksoft Bridge. Under Keywords, enter this phrase.",15,Ink);
            Text(automation,BridgeService.RoutineTrigger,16,Accent,true).SetTextIsSelectable(true);
            Text(automation,"3. Under Then, select Mobile Hotspot → On. Save the routine.",15,Ink);
            Text(automation,"Leave bridge notifications on. If your phone lacks either filter, skip this setup.",14,Muted);
            ActionButton(automation,"Open Modes and Routines",()=>StartActivity(
                new Intent("com.samsung.android.app.routines.action.SETTINGS").SetPackage("com.samsung.android.app.routines")));
        } else Text(quick,"If the hotspot does not start, open Mobile Hotspot to check your settings.",14,Muted);
    }
    protected override void OnStart() {base.OnStart(); BridgeService.Changed+=Update;}
    protected override void OnStop() {BridgeService.Changed-=Update;base.OnStop();}
    protected override void OnResume(){base.OnResume();Refresh();}
    public override void OnRequestPermissionsResult(int requestCode,string[] permissions,Permission[] grantResults) {
        base.OnRequestPermissionsResult(requestCode,permissions,grantResults);
        Refresh();
        if (!CanConnect) Info("Allow Nearby devices in Settings → Apps → Hacksoft Bridge → Permissions.");
    }
    void Update()=>RunOnUiThread(Refresh);
    void Refresh() {
        bool trusted=BridgeService.Trusted(this).Length>0, on=BridgeService.Enabled;
        state.Text=BridgeService.Status;
        hint.Text=on ? (trusted?"Only the approved computer can request the hotspot.":"On the PC, select this phone and click Pair. Keep this screen open.")
            : "Turning the bridge off stops remote requests. It leaves your hotspot unchanged.";
        power.Text=on?"Turn off bridge":trusted?"Turn on bridge":"Set up bridge";
        displayed=BridgeService.Current?.Code??"";
        code.Text=displayed; verify.Visibility=displayed.Length==0?ViewStates.Gone:ViewStates.Visible;
        trust.Text=trusted ? BridgeService.Pref(this).GetString("name","Computer") : "Pair your PC in Bluetooth settings first. Then select it below and compare the codes.";
        pair.Text=trusted?"Forget this computer":on?"Cancel pairing":"Pair a computer";
        permissions.Visibility=CanConnect && Allowed(P.PostNotifications)?ViewStates.Gone:ViewStates.Visible;
    }
    bool Ready() {
        if (!CanConnect){AskPermissions();return false;}
        if (BridgeService.Adapter(this)?.IsEnabled!=true){StartActivity(new Intent(Android.Provider.Settings.ActionBluetoothSettings));return false;}
        return true;
    }
    void Toggle() {
        if(BridgeService.Enabled){BridgeService.Stop();return;}
        if(BridgeService.Trusted(this).Length==0){Pair();return;}
        if(Ready()) BridgeService.Start(this);
    }
    void Confirm(bool yes) {
        if(((KeyguardManager)GetSystemService(KeyguardService)!).IsDeviceLocked)return;
        BridgeService.Current?.Confirm(displayed,yes);
        if(!yes) BridgeService.Stop();
        verify.Visibility=ViewStates.Gone;
    }
    void Pair() {
        if(BridgeService.Trusted(this).Length>0) {
            new AlertDialog.Builder(this)!.SetTitle("Forget this computer?")!
                .SetMessage("The bridge will stop. New requests will require pairing again.")!
                .SetNegativeButton("Cancel",(_,_)=>{})!.SetPositiveButton("Forget",(_,_)=>{
                    BridgeService.Stop();BridgeService.Pref(this).Edit()!.Clear()!.Commit();Refresh();
                })!.Show();return;
        }
        if(BridgeService.Enabled){BridgeService.Stop();return;}
        if(!Ready())return;
        var devices=BridgeService.Adapter(this)!.BondedDevices!.OrderBy(d=>d.Name).ToArray();
        var names=devices.Select(d=>(d.Name??"Device")+"  ·  "+d.Address![^5..]).ToArray();
        new AlertDialog.Builder(this)!.SetTitle("Select your paired PC")!
            .SetItems(names,(_,e)=>BridgeService.Start(this,devices[e.Which].Address))!
            .SetNeutralButton("Bluetooth settings",(_,_)=>StartActivity(new Intent(Android.Provider.Settings.ActionBluetoothSettings)))!
            .SetNegativeButton("Cancel",(_,_)=>{})!.Show();
    }
    void AddTile() {
        var bar=(StatusBarManager)GetSystemService(StatusBarService)!;
        bar.RequestAddTileService(BridgeTile.Id(this),"Hacksoft Bridge", Icon.CreateWithResource(this,Resource.Drawable.bridge)!,MainExecutor!,new TileResponse(this));
    }
    sealed class TileResponse(MainActivity owner):Java.Lang.Object,Java.Util.Functions.IConsumer {
        public void Accept(Java.Lang.Object? value) {
            owner.Info(value?.ToString() switch {"1"=>"The tile is already in Quick Settings.","2"=>"Bridge tile added.",_=>"Open Quick Settings and use Edit to add Hacksoft Bridge."});
        }
    }
}
