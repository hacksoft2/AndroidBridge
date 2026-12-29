namespace Hacksoft.Bridge;

// The Android callback has no reason field. Preserve a stop across Bluetooth
// sessions and service restarts. An explicit request can always start sharing.
internal sealed class HotspotRecovery(int previous)
{
    internal const int Unknown=-1, Idle=0, Active=1, Paused=2, Away=3;
    internal int Saved { get; private set; } = previous;
    internal bool Observed { get; private set; }
    internal bool Allowed(bool restartAway) => Observed && Saved!=Paused && (Saved!=Away || restartAway);
    internal void Observe(bool sharing,bool linked){
        Observed=true;
        if(sharing)Saved=Active;
        else if(Saved==Active)Saved=linked?Paused:Away;
        else if(Saved==Unknown)Saved=Idle;
    }
}
