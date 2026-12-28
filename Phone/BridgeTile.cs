using Android.App;
using Android.Content;
using Android.Service.QuickSettings;
using Android.Content.PM;

namespace Hacksoft.Bridge;

[Service(Name="ca.hacksoft.bridge.BridgeTile", Exported=true, Label="Hacksoft Android Bridge",
         Icon="@drawable/bridge",Permission="android.permission.BIND_QUICK_SETTINGS_TILE")]
[IntentFilter(new[]{"android.service.quicksettings.action.QS_TILE"})]
[MetaData("android.service.quicksettings.TOGGLEABLE_TILE",Value="true")]
[MetaData("android.service.quicksettings.ACTIVE_TILE",Value="true")]
public sealed class BridgeTile : TileService
{
    internal static ComponentName Id(Context c)=>new(c.PackageName!,"ca.hacksoft.bridge.BridgeTile");
    internal static void Sync(Context c) {try{ RequestListeningState(c,Id(c)); }catch(Exception){}}
    public override void OnStartListening() { base.OnStartListening(); DrawState(); }
    void DrawState() {
        var tile=QsTile;
        if(tile==null)return;
        tile.State=BridgeService.Enabled ? TileState.Active : TileState.Inactive;
        tile.Label="Hacksoft Android Bridge";
        tile.Subtitle=BridgeService.Enabled ? (BridgeService.Current?.Connected==true?"Connected":"Listening") : "Off";
        tile.UpdateTile();
    }
    void Open() => StartActivityAndCollapse(PendingIntent.GetActivity(this,3,BridgeService.Screen(this),PendingIntentFlags.Immutable)!);
    void Toggle() {
        if(BridgeService.Enabled) BridgeService.Stop();
        else if (!BridgeService.HasTrusted(this) || CheckSelfPermission(Android.Manifest.Permission.BluetoothConnect)!=Permission.Granted) Open();
        else {
            try {if (BridgeService.Adapter(this)?.IsEnabled==true) BridgeService.Start(this); else Open();}
            catch(Exception){ Open(); }
        }
        DrawState();
    }
    public override void OnClick() {
        base.OnClick();
        if (IsLocked) UnlockAndRun(new Java.Lang.Runnable(Toggle)); else Toggle();
    }
}
