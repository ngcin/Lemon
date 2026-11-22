// Lemon.SDK — 游戏文本本地化（M10 批④；ADR-023 D6：镜像 locale 表，动态 SetText 用）
// 数据通路 = 复用既有 Lemon.Table 导出面（vtable 零新增）：SetTable(guidHex) 一次
// 拉全表进托管字典（guid 寻址同 ADR-012 表轨——资产 16hex GUID）；表列契约 =
// key,text_zh,text_en（第 0 行列头；多语言 = 尾加 text_<locale> 列），与引擎侧
// {{tr:key}} 装载期替换消费同一张 .tab（引擎侧由宿主喂 UiSubsystem，本类只读
// play cache 快照——进 Play 时刻快照语义同 Table）。
// 失败语义：缺 key → warn 恰一次（随局清，Table 同款）+ 回退 key 本身（编辑器
// i18n 回退链先例——动态面无"原文"，key 即回退显示）。
using System;
using System.Collections.Generic;

namespace Lemon;

public static class Localization
{
    static readonly Dictionary<string, string> s_rows = new();
    static readonly HashSet<string> s_warned = new();
    static string s_guid = ""; // 绑定表 guid（SetLocale 换列重拉用）
    static string s_locale = "zh";
    static int s_keyCol = -1, s_valCol = -1;

    /// <summary>当前语言（列后缀；SetLocale 后生效）。</summary>
    public static string Locale => s_locale;

    /// <summary>绑定 locale 表（.tab 资产 16hex GUID；全表拉进托管镜像——低频
    /// 启动期一次）。缺列/无表 = 红字 + 清镜像（Tr 全走回退）。列契约与引擎侧
    /// 同源：key 列 + text_&lt;locale&gt; 列族。</summary>
    public static void SetTable(string guidHex)
    {
        s_rows.Clear();
        s_keyCol = s_valCol = -1;
        s_guid = guidHex ?? "";
        int rows = Table.Rows(s_guid);
        if (rows < 0) {
            WarnOnce("#table", $"Table 无此表 '{s_guid}'（宿主未注册/无 play cache？）");
            return;
        }
        // 列头扫描（row 0）：key 列 + 当前 locale 列
        for (int c = 0; ; c++) {
            string? h = Table.Str(s_guid, 0, c);
            if (h == null) break;
            if (h == "key") s_keyCol = c;
            else if (h == "text_" + s_locale) s_valCol = c;
        }
        if (s_keyCol < 0 || s_valCol < 0) {
            WarnOnce("#columns",
                $"表 '{s_guid}' 缺列（需 key + text_{s_locale}；实得列头见 .tab）");
            return;
        }
        for (int r = 1; r < rows; r++) {
            string? k = Table.Str(s_guid, r, s_keyCol);
            if (string.IsNullOrEmpty(k)) continue;
            s_rows[k] = Table.Str(s_guid, r, s_valCol) ?? "";
        }
    }

    /// <summary>语言切换：托管镜像换列（重拉已绑表）+ UI.SetLocale op（引擎变值
    /// 重灌——文档 {{tr:}} 按新 locale 重解析）。未绑表时仅记语言（SetTable 时按
    /// 新列拉）。</summary>
    public static void SetLocale(string locale)
    {
        if (string.IsNullOrEmpty(locale) || locale == s_locale) return;
        s_locale = locale;
        if (s_guid.Length > 0) SetTable(s_guid); // 换列重拉（低频，Table 面既有导出）
        UI.SetLocale(locale); // 引擎侧重灌（宿主喂的表列齐全；未知语言引擎侧 WARN 保持）
    }

    /// <summary>查表（动态 SetText 用）；缺 key = warn 恰一次 + 回退 key 本身
    /// （编辑器 i18n 先例）。未绑表/缺列 = 一律回退。</summary>
    public static string Tr(string? key)
    {
        if (string.IsNullOrEmpty(key)) return key ?? "";
        if (s_rows.TryGetValue(key, out string? v) && v.Length > 0) return v;
        WarnOnce(key, $"Localization.Tr：缺 key '{key}'（locale {s_locale}）——回退 key 本身");
        return key;
    }

    /// <summary>随局/换域清告警去重表（Table.ResetWarnTables 同款——Exports/
    /// DomainManager 调）。</summary>
    internal static void ResetWarnTables() => s_warned.Clear();

    static void WarnOnce(string tag, string msg)
    {
        if (s_warned.Add(tag))
            Console.Error.WriteLine("[lemon][warn] " + msg);
    }
}
