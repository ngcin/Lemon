// 命中特效：一次性 clip 播完即回收（避免特效实体残留拖累压测口径）。
using Lemon;

public sealed class EffectBrain : LemonBehaviour
{
    private int _born;
    protected override void Awake() { _born = Time.FrameCount; }
    protected override void Update()
    {
        if (Time.FrameCount - _born > 16 && gameObject.Alive) gameObject.Destroy();
    }
}
