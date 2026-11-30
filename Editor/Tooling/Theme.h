// Lemon 编辑器 — 主题 token 单点定义（M4.7a §2.4；决议 D2：贴近 Unity 深色）
// 全部 UI 色值/圆角从此处取用，散落 ImVec4 字面量一律收编；overlay 特征色除外
// （Interaction/ViewportRenderer.h overlay::——渲染通道契约，与 UI 主题解耦）。
#pragma once

#include "imgui.h"

namespace lemon::editor::theme {

// ---- 背景三层（中性深灰，Unity 深色系）----
inline constexpr ImVec4 kBgDeep{0.113f, 0.114f, 0.122f, 1.00f};  // 窗口/面板底
inline constexpr ImVec4 kBgMid{0.160f, 0.161f, 0.172f, 1.00f};   // 控件/输入框底
inline constexpr ImVec4 kBgHover{0.208f, 0.210f, 0.224f, 1.00f}; // 控件悬停
inline constexpr ImVec4 kBgActive{0.253f, 0.255f, 0.271f, 1.00f};// 控件按下
inline constexpr ImVec4 kPopupBg{0.108f, 0.109f, 0.118f, 0.96f}; // 弹层底（微透）
inline constexpr ImVec4 kBorder{0.224f, 0.225f, 0.239f, 1.00f};  // 分隔/边框

// ---- 框架 / 页签 / 表头（M15 批①：原 Theme.cpp 匿名色收编）----
inline constexpr ImVec4 kTitleBg{0.086f, 0.087f, 0.094f, 1.00f};   // #161618 页签条/状态栏
inline constexpr ImVec4 kMenuBg{0.130f, 0.131f, 0.141f, 1.00f};    // #212124 菜单/工具栏（TitleBgActive 同值）
inline constexpr ImVec4 kTabOn{0.173f, 0.174f, 0.186f, 1.00f};     // #2C2C2F 激活页签
inline constexpr ImVec4 kTabOff{0.096f, 0.097f, 0.105f, 1.00f};    // #18191B 未激活页签 / TabDimmed
inline constexpr ImVec4 kTableHead{0.140f, 0.141f, 0.151f, 1.00f}; // #242427 表头/分组行
inline constexpr ImVec4 kTransparent{0.0f, 0.0f, 0.0f, 0.0f};      // 透明哨兵（滚动条轨道等）

// ---- 主强调（决议 D3：Unity 蓝惯例）----
inline constexpr ImVec4 kAccent{0.298f, 0.573f, 0.851f, 1.00f};  // 亮蓝：播放态/主选
inline constexpr ImVec4 kAccentDim{0.208f, 0.302f, 0.400f, 1.00f}; // 灰蓝：编辑态 Play
inline constexpr ImVec4 kSelectRow{0.165f, 0.325f, 0.478f, 0.60f}; // 列表选中行
inline constexpr ImVec4 kPlayStop{0.678f, 0.239f, 0.212f, 1.00f};  // Stop 红调

// ---- 链接 / 墨色（M15 批①：原型派生常量登记）----
inline constexpr ImVec4 kLink{0.420f, 0.675f, 0.925f, 1.00f};  // #6BACEC 选中/悬停行上的 accent 链接
inline constexpr ImVec4 kInk{0.059f, 0.067f, 0.078f, 1.00f};   // #0F1114 accent 底字墨

// ---- 文本三级 + 警示三级 ----
inline constexpr ImVec4 kText{0.845f, 0.855f, 0.867f, 1.00f};
inline constexpr ImVec4 kTextDim{0.620f, 0.627f, 0.643f, 1.00f}; // #9EA0A4：13px 次级在各底色 ≥4.5:1（ADR-030 D-②/S3）
inline constexpr ImVec4 kTextBright{0.950f, 0.958f, 0.965f, 1.00f};
inline constexpr ImVec4 kTextError{0.937f, 0.345f, 0.345f, 1.00f};
inline constexpr ImVec4 kTextWarn{0.937f, 0.784f, 0.345f, 1.00f};
inline constexpr ImVec4 kTextOk{0.541f, 0.835f, 0.569f, 1.00f};

// ---- 面板局部（M15 批①：TilePalette / Animation 等色归位）----
inline constexpr ImVec4 kTileIndexText{0.600f, 0.600f, 0.600f, 1.00f};       // #999999 缺图序号
inline constexpr ImVec4 kTileGroupText{0.550f, 0.750f, 0.950f, 1.00f};       // #8CBFF2 瓦片组号
inline constexpr ImVec4 kAddCellBorder{0.450f, 0.550f, 0.650f, 0.600f};      // #738CA6 α0.60 「+」尾格描边
inline constexpr ImVec4 kAddCellText{0.600f, 0.700f, 0.800f, 1.00f};         // #99B3CC 「+」尾格文字
inline constexpr ImVec4 kThumbPlaceholderBg{0.240f, 0.240f, 0.250f, 1.00f};  // #3D3D40 缩略图缺失占位

// ---- 资产类型 tint（M15 批①评审收编：原 AssetBrowserPanel.cpp 局部色，等色）----
inline constexpr ImVec4 kAssetRmlTint{0.616f, 0.533f, 0.902f, 1.00f};   // #9D88E6 UI 文档（紫罗兰，与 Prefab 蓝区分）
inline constexpr ImVec4 kAssetRcssTint{0.839f, 0.522f, 0.757f, 1.00f};  // #D685C1 UI 样式（品红）
inline constexpr ImVec4 kAssetAudioTint{0.361f, 0.804f, 0.769f, 1.00f}; // #5CCDC4 音频（青）

// ---- 圆角/内距 ----
inline constexpr float kRounding = 3.0f; // 全控件统一（窗 4 / 控件 3，Unity 近似）

// ---- 语义尺寸（M15 批①；ADR-030 S1。kPad / kGap 已接 WindowPadding / ItemSpacing，其余后续批消费）----
inline constexpr float kMenuH = 28.0f;
inline constexpr float kToolbarH = 38.0f;
inline constexpr float kTabsH = 30.0f;
inline constexpr float kStatusH = 26.0f;
inline constexpr float kRowH = 24.0f;
inline constexpr float kCtrlH = 24.0f;
inline constexpr float kPad = 8.0f;
inline constexpr float kGap = 8.0f;

// ---- 字号（M15 批③，ADR-030 K2 / S2：字面按设计图 16 / 13，按行高定字号）----
// 设计字面（em px，与原型 SVG 的 text size 同口径）。
inline constexpr float kFontPrimaryEm = 16.0f;
inline constexpr float kFontSecondaryEm = 13.0f;
// 参考栈行高（PingFang SC 实测系数 1.400 ⇒ 22.4 / 18.2，ImGui 1.92 取整后 22 / 18）。
// 其余字体（STHeiti 1.000 / 雅黑实测）运行时按字体度量换算，见 FontPrimaryPx()。
inline constexpr float kFontPrimary = 22.0f;
inline constexpr float kFontSecondary = 18.0f;

// 运行时字号度量（ImGuiBackend 加载字体后写入；默认值 = 回退字体口径）。
inline float g_fontPrimaryPx = kFontPrimaryEm;
inline float g_fontSecondaryPx = kFontSecondaryEm;
inline void SetFontMetrics(float primaryPx, float secondaryPx) {
    g_fontPrimaryPx = primaryPx > 0.0f ? primaryPx : kFontPrimaryEm;
    g_fontSecondaryPx = secondaryPx > 0.0f ? secondaryPx : kFontSecondaryEm;
}
/// 主 / 次级行高（= ImGui 1.92 的 FontSize，整数值；面板排版按此算行盒与 PushFont）
inline float FontPrimaryPx() { return g_fontPrimaryPx; }
inline float FontSecondaryPx() { return g_fontSecondaryPx; }

// ---- 用户全局缩放（M15 批⑭ / ADR-030 K2）----
// 偏好值（1.0 / 1.25 / 1.5 / 2.0）启动时由 ImGuiBackend 写入；字体度量已乘过它，
// 本状态只服务「设计 px × 缩放」的 shell 自绘与 style 铺设。
inline float g_uiScale = 1.0f;
inline void SetUiScale(float s) { g_uiScale = s > 0.0f ? s : 1.0f; }
inline float UiScalePref() { return g_uiScale; }
/// 设计 16px 字面 = 1：自绘偏移随当前主字号与用户缩放缩放（勿在 SecondaryFontScope 内调用）
inline float UiScale() { return g_uiScale * ImGui::GetFontSize() / g_fontPrimaryPx; }
/// 设计 px → 当前用户缩放后的 px（shell 自绘字面用；面板内优先沿用既有 UiScale()）
inline float S(float designPx) { return designPx * g_uiScale; }

// ---- 语义尺寸的缩放访问器（M15 批⑭：shell 自绘消费；设计值仍以 k* 为准）----
inline float MenuH() { return kMenuH * g_uiScale; }
inline float ToolbarH() { return kToolbarH * g_uiScale; }
inline float TabsH() { return kTabsH * g_uiScale; }
inline float StatusH() { return kStatusH * g_uiScale; }
inline float CtrlH() { return kCtrlH * g_uiScale; }
inline float Pad() { return kPad * g_uiScale; }

// ---- 样式接线（M15 批①；值 = 现状。本批行为改动只有两处：FrameBorderSize 0→1、ScrollbarPadding 4 + 轨道透明）----
inline constexpr float kWindowRounding = 4.0f;
inline constexpr float kTabRounding = 4.0f;
inline constexpr float kScrollbarRounding = 3.0f;
inline constexpr float kBorderSize = 1.0f;
// FramePadding.y 不设常量：由 kCtrlH 与运行时行高推导（24 = 行高 + 2×y，批③）
inline constexpr float kItemGapY = 6.0f;
inline constexpr float kScrollbarSize = 13.0f;
inline constexpr float kScrollbarInset = 4.0f; // 13px 热区内 5px 滑块（P6）

/// 启动（与 DPI 变更重建字体时）调用一次：整体铺色 + 圆角/间距（乘 uiScale）。
/// M15 批⑭：参数 = 用户全局缩放（1.0/1.25/1.5/2.0；DPI 由 1.92 自动栅格，不再入乘）。
/// 替代 ImGui 默认深色与旧"柠檬黄点缀"——本函数是 ImGuiStyle 颜色的唯一写点。
void ApplyTheme(float uiScale);

} // namespace lemon::editor::theme
