// Lemon.SDK — 声明式绑定模型（M10 批②，ADR-023 D1/D3）----
// 文档侧 data-lemon-bind="key"（文本）/ data-lemon-bind-attr="attr|key[, attr|key]*"
// （属性，attr 名在文档侧声明——模型不持 DOM 知识）；模型侧 OnFill 推值，引擎按
// 绑定表（key→目标集）施加。push 方向：UI.Apply() 时 C# 内部 fill（无跨界回调），
// 同值模型级去重 → 稳态帧零 op（去重自 SetText 逐 op 升级为逐 key）。
// 生命周期：UI.Bind 注册 → Unloaded park / Loaded·Reloaded resume+作废（Hide 不
// 解绑：隐藏照常推送，Show 即现值）；弃批/换域路径全量作废（漏一处 = 静默丢写，
// 与 s_lastSent 同纪律）。key 未在文档声明 = 引擎响亮失败（M2 同款）。
using System.Collections.Generic;

namespace Lemon;

/// <summary>绑定模型基类（组合形态——LemonBehaviour 单继承，宿主行为体内嵌模型
/// 或独立类均可）。</summary>
public abstract class UiModel
{
    private readonly Dictionary<string, string> _last = new();

    internal void InvalidateCache() => _last.Clear();

    /// <summary>同值早退判定（返回 true = 与上次同值，本帧不产 op）。</summary>
    internal bool Take(string cacheKey, string value)
    {
        if (_last.TryGetValue(cacheKey, out var v) && v == value) return false;
        _last[cacheKey] = value;
        return true;
    }

    /// <summary>填充钩子（每次 UI.Apply() 调用；读游戏态 → b.Text/b.Attr 推值）。
    /// 异常隔离：抛出 = 红字一次、本模型本帧跳过，不毁整批 staging（事件派发同款）。</summary>
    protected internal abstract void OnFill(UiBindBuffer b);
}

/// <summary>OnFill 推值缓冲（Apply 期复用单例——Fill 内不得持有引用跨帧）。</summary>
public sealed class UiBindBuffer
{
    private readonly List<KeyValuePair<string, string>> _text = new();
    private readonly List<KeyValuePair<string, string>> _attr = new();
    internal IReadOnlyList<KeyValuePair<string, string>> TextOps => _text;
    internal IReadOnlyList<KeyValuePair<string, string>> AttrOps => _attr;
    internal void Clear()
    {
        _text.Clear();
        _attr.Clear();
    }

    /// <summary>文本推值（= 文档 data-lemon-bind="key" 的全部文本目标）。</summary>
    public void Text(string key, string value) => _text.Add(new(key ?? "", value ?? ""));

    /// <summary>属性推值（= 该 key 的全部属性目标；attr 名取文档声明；
    /// src 值 16 位 GUID hex 自动转 "guid:" 资产协议——引擎侧同 SetAttr）。</summary>
    public void Attr(string key, string value) => _attr.Add(new(key ?? "", value ?? ""));
}
