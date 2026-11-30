// Lemon 编辑器 — 视口渲染器实现（M4.md §2.2/§3.1；内核 #2/#4/#11/#13）
#include "Interaction/ViewportRenderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "App/ImGuiBackend.h"
#include "Components/CoreComponents.h"
#include "Components/RenderComponents.h"
#include "Core/Log.h"
#include "Core/Math.h"
#include "ECS/Hierarchy.h"
#include "EditorContext.h"
#include "Renderer/GameFx.h" // renderer::AppendGameFx（Play 表现层段；M7a 批④ 下沉件）
#include "Tooling/IconCatalog.h" // M15 批④：IconKind → 原型 ICONS 片段
#include "Tooling/IconRaster.h"  // M15 批④：自写光栅化器（批④a 验收）

namespace lemon::editor {

using ecs::Entity;
using ecs::Scene;
using ecs::kSrEnabled;     // RenderComponents.h 单一来源
using ecs::kSrFlipMask;
static constexpr float kOverlayLayer = 63.0f; // overlay 排序层（最顶）

// ------------------------------------------------------- 图标形状页 ----
// M15 批④（ADR-030 K3）：图标源 = 原型 ui.mjs ICONS（16 栅格 / 1.5 描边），
// 自写光栅化器（Tooling/IconRaster.h，批④a 验收）烘 64px 覆盖率页；
// 槽位 = IconKind 枚举序，白形状 + alpha 覆盖 → ImGui::Image tint 染主题色。
rhi::Texture ProceduralAtlas::BuildIconPage(rhi::Device& device) {
    const auto t0 = std::chrono::steady_clock::now();
    constexpr uint32_t n = kIconCount, px = ProceduralAtlas::kIconPx;
    std::vector<uint8_t> out((size_t)n * px * px * 4, 0);
    uint32_t failed = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const char* key = IconKey((IconKind)i);
        const char* markup = IconMarkup((IconKind)i);
        iconraster::Mask mask;
        std::string err;
        if (!markup || !iconraster::RenderMarkup(markup, kIconStrokeWidth, (int)px,
                                                 kIconSupersample, mask, err)) {
            ++failed;
            LEMON_ERROR("editor icon #%u ('%s') failed: %s", i, key ? key : "?", err.c_str());
            continue;
        }
        for (uint32_t y = 0; y < px; ++y)
            for (uint32_t x = 0; x < px; ++x) {
                uint8_t* q = &out[(((size_t)y * n + i) * px + x) * 4];
                q[0] = q[1] = q[2] = 255;
                q[3] = mask.a[(size_t)y * px + x];
            }
    }
    const double ms = std::chrono::duration<double, std::milli>(
                          std::chrono::steady_clock::now() - t0)
                          .count();
    LEMON_LOG("editor icons: n=%u px=%u baked=%.1fms failed=%u", n, px, ms, failed);
    rhi::Texture tex = device.CreateTexture(
        {.width = n * px, .height = px, .debugName = "editorIcons"});
    device.UploadTexture(tex, out.data(), out.size());
    return tex;
}

// ------------------------------------------------------------- 调色板页 ----
void ProceduralAtlas::ReleaseGpu(rhi::Device& device) {
    // #95：换项目复位路径的旧代显式释放——Reset()+Build() 覆盖句柄 ≠ 释放资源，
    // 每次项目切换净漏 3 张纹理（调色板/图标/字体页；字体页句柄只在 registry，
    // 须在 Reset 前取回）。设备丢失路径不走这里（句柄已死，直接 Reset 重建）。
    // 采样器不释放（RHI 无 DestroySampler API，对象轻量）——Build 会重建覆盖。
    device.WaitIdle(); // 在途帧可能采样旧页
    uint32_t w = 0, h = 0;
    if (rhi::Texture f = atlas_.AtlasTexture(font_.AtlasSlot(), w, h); f.IsValid())
        device.DestroyTexture(f);
    // M7c 批①：烘焙字体页同款取回释放。HasBaked() 守卫必须——BakedSlot() 无
    // 外部页时是 0（= 程序化调色板槽，本函数上两行已释放），无守卫会把调色板
    // 页二次注销（UnregisterAtlas 撞活 sprite 断言，首次实跑抓的）
    if (font_.HasBaked()) {
        if (rhi::Texture f = atlas_.AtlasTexture(font_.BakedSlot(), w, h); f.IsValid()) {
            device.DestroyTexture(f);
            atlas_.UnregisterAtlas(font_.BakedSlot());
        }
        font_.ClearBaked(); // path 留档同清（防换项目 Build 时旧页复活一帧）
    }
    if (page_.IsValid()) device.DestroyTexture(page_);
    if (iconPage_.IsValid()) device.DestroyTexture(iconPage_);
    page_ = iconPage_ = {};
}

void ProceduralAtlas::Build(rhi::Device& device) {
    constexpr uint32_t kPageW = kPaletteSprites * kCellPx; // 512×64
    constexpr uint32_t kPageH = kCellPx;
    std::vector<uint8_t> px((size_t)kPageW * kPageH * 4, 0);
    // 0 白（overlay 染色底纹）/ 1 红 / 2 绿 / 3 蓝 / 4 柠檬黄 / 5 青 / 6 品红 / 7 棋盘
    static const uint8_t kPal[8][3] = {{255, 255, 255}, {235, 80, 80},  {90, 200, 90},
                                       {90, 120, 235},  {250, 220, 60}, {80, 220, 220},
                                       {220, 90, 220},  {200, 200, 200}};
    for (uint32_t s = 0; s < kPaletteSprites; ++s)
        for (uint32_t y = 0; y < kPageH; ++y)
            for (uint32_t x = 0; x < kCellPx; ++x) {
                uint8_t* p = &px[((size_t)y * kPageW + (size_t)s * kCellPx + x) * 4];
                if (s == 7) { // 棋盘 8px（点采样像素对齐验证）
                    bool cell = ((x / 8) + (y / 8)) % 2 == 0;
                    p[0] = p[1] = p[2] = cell ? 210 : 60;
                    p[3] = 255;
                    continue;
                }
                p[0] = kPal[s][0];
                p[1] = kPal[s][1];
                p[2] = kPal[s][2];
                p[3] = 255;
            }
    page_ = device.CreateTexture({.width = kPageW, .height = kPageH, .debugName = "editorPalette"});
    device.UploadTexture(page_, px.data(), px.size());
    device.BindTextureToSlot(page_, 0);
    atlas_.RegisterAtlas(0, page_, kPageW, kPageH);
    whiteId_ = atlas_.AddSprite(0, 0, 0, kCellPx, kCellPx); // 槽 0 白（overlay 底纹）
    for (uint32_t s = 1; s < kPaletteSprites; ++s)           // 彩色块依次登记
        atlas_.AddSprite(0, s * kCellPx, 0, kCellPx, kCellPx);

    font_.Init(device, atlas_, 1); // 字体页 → 图集槽 1（程序化 ASCII，anim-smoke 同款）

    iconPage_ = BuildIconPage(device); // 形状页 → 图集槽 2（M4.7b）
    device.BindTextureToSlot(iconPage_, 2);
    atlas_.RegisterAtlas(2, iconPage_, kIconCount * kIconPx, kIconPx);

    linear_ = device.CreateSampler({});
    point_ = device.CreateSampler({.min = rhi::FilterMode::Point, .mag = rhi::FilterMode::Point});
    device.BindSamplerToSlot(linear_, 0);
    device.BindSamplerToSlot(point_, 1);
    // M7c 批①：外部烘焙字体页重建（设备丢失路径 Registry().Reset 清页后接续；
    // 首次 Build 无外部页 = no-op；换项目路径旧页随 Reset 蒸发、path 留档被
    // EditorApp::LoadFxFontPage 重装载覆盖）
    font_.RebuildBaked(device, atlas_);
}

void ProceduralAtlas::IconUV(IconKind k, float& u0, float& v0, float& u1, float& v1) const {
    const float n = (float)kIconCount;
    const uint32_t i = (uint32_t)k;
    u0 = (float)i / n;
    u1 = (float)(i + 1) / n;
    v0 = 0.0f;
    v1 = 1.0f;
}

// ------------------------------------------------------------- 生命周期 ----
void ViewportRenderer::Init(rhi::Device& device, ImGuiBackend& ui) {
    device_ = &device;
    ui_ = &ui;
    assets_.Build(device);
    paletteIconTex_ = ui.RegisterViewportTexture(assets_.Page().id); // 图标源（M4.4）
    iconTex_ = ui.RegisterViewportTexture(assets_.IconPage().id);    // 形状页（M4.7b）
    const rhi::Format rtFormat = rhi::Format::RGBA8Unorm; // 与 EnsureRenderTarget 一致
    sceneBatcher_.Init(device, 0, 1, rtFormat, /*ringSlot=*/0); // 实例环各占一槽
    gameBatcher_.Init(device, 0, 1, rtFormat, /*ringSlot=*/1);  // （M4.7-P0 竞态修复）
    // M8 批②：光贴图三段式编排器（实例环 slot 2；双 RT 格式拍板 RGBA8Unorm，02 §8）
    lightCompositor_.Init(device, /*ringSlot=*/2, kSceneRtTexSlot, kLightRtTexSlot,
                          /*samplerLinear=*/0, rtFormat, rtFormat);
    // M8 批④：后处理链（显示终点 gameRT = RGBA8Unorm；管线/几何 init 期一次）
    postFx_.Init(device, /*samplerLinear=*/0, rtFormat);
    sceneCam_.center = {640, 360};
    sceneCam_.halfHeight = 360.0f;
    gameCam_.center = {640, 360};
    gameCam_.halfHeight = 360.0f;
    device.AddRecreateCallback("editor-viewport", [this](rhi::Device& d) {
        for (RT& rt : rts_) { // RT 已随资源表销毁；句柄失效，尺寸保留待下帧重建
            rt.tex = {};
            rt.imguiTexId = nullptr;
        }
        sceneRt_.tex = {}; // 光贴图 RT 同随资源表销毁（bindless 槽重建时重绑）
        lightRt_.tex = {};
        OnDeviceRecreated(d);
    });
}

void ViewportRenderer::OnDeviceRecreated(rhi::Device& device) {
    // 旧页登记清空（纹理已随设备丢失销毁；不 Reset 则 RegisterAtlas 槽位重用断言）
    assets_.Registry().Reset();
    assets_.Build(device); // 程序化页/字体页按原序重建 → spriteId 1..N 复原；
    // 导入页由 EditorApp 的 asset-gpu 回调按 DB 记账号升序重导入接续编号
    RebindProceduralIcons();
    // 合批器不在此重 Init（评审 D3，2026-09-30）：其自登记回调（注册序在本回调之前）
    // 已在同一次设备丢失序列里完成几何/管线/实例环重建；此处再 Init 只会重复登记
    // 回调 token 并覆盖刚重建的活资源（每次设备丢失净漏 2 buffer + 2 shader + 4 pipeline）
}

void ViewportRenderer::RebindProceduralIcons() {
    // 设备重建路径（旧纹理已死，注销旧 id 仅防句柄表残留）与换项目复位路径
    // （旧纹理活体，注销后再释放由 ProceduralAtlas 重建覆盖）共用
    if (!ui_) return;
    if (paletteIconTex_) ui_->UnregisterViewportTexture(paletteIconTex_);
    if (iconTex_) ui_->UnregisterViewportTexture(iconTex_);
    paletteIconTex_ = ui_->RegisterViewportTexture(assets_.Page().id);
    iconTex_ = ui_->RegisterViewportTexture(assets_.IconPage().id);
}

void* ViewportRenderer::EnsureRenderTarget(uint32_t idx, uint32_t wantW, uint32_t wantH,
                                           const char* debugName) {
    RT& rt = rts_[idx];
    if (wantW < 8 || wantH < 8) return rt.imguiTexId; // 面板过小（折叠中）
    if (rt.tex.IsValid() && rt.w == wantW && rt.h == wantH) {
        rt.pendFrames = 0; // 尺寸匹配：撤销待稳计数
        return rt.imguiTexId;
    }
    // 尺寸稳定节流（review 2026-10-02 #98）：活体尚在且尺寸漂移（拖 dock 分隔条
    // 逐帧变）→ 连续 kRtStableFrames 帧同尺寸才重建；漂移期旧 RT 继续服役
    //（Image 全幅拉伸采样，拖拽中轻微模糊可接受）。首建/设备重建后无活体 = 立即建
    if (rt.tex.IsValid()) {
        constexpr uint32_t kRtStableFrames = 3;
        if (rt.pendW != wantW || rt.pendH != wantH) {
            rt.pendW = wantW;
            rt.pendH = wantH;
            rt.pendFrames = 0;
        }
        if (++rt.pendFrames < kRtStableFrames) return rt.imguiTexId;
    }
    rt.pendFrames = 0;
    if (rt.tex.IsValid() || rt.imguiTexId) {
        device_->WaitIdle(); // 停稳重建低频；在途帧可能引用旧视图/描述符集（验证层实抓）
        if (rt.tex.IsValid()) device_->DestroyTexture(rt.tex);
        if (rt.imguiTexId) {
            ui_->UnregisterViewportTexture(rt.imguiTexId);
            rt.imguiTexId = nullptr;
        }
    }
    rt.w = wantW;
    rt.h = wantH;
    rt.tex = device_->CreateTexture({.width = wantW, .height = wantH,
                                     .renderTarget = true, .debugName = debugName});
    rt.imguiTexId = ui_->RegisterViewportTexture(rt.tex.id);
    return rt.imguiTexId;
}

// ---------------------------------------------------------------- 提取 ----
// M7a 批③：提取本体 = 引擎 renderer::SceneExtractor（搬家非复制；编辑器/lemon-game
// 共用，防第三套实现）。编辑器保持每渲染帧直调时序（Render 内、插值 alpha 契约）
// ——不装 RenderExtractSystem（管线驱动形态 = 批④ lemon-game 装配）。
void ViewportRenderer::ExtractScene(EditorContext& ctx) {
    extractor_.Extract(ctx.ActiveScene(), assets_.Registry(), rm_);
}

// ---------------------------------------------------------------- 渲染 ----
void ViewportRenderer::Render(rhi::CommandList& cl, EditorContext& ctx, float simAlpha) {
    // M8 批②：质量 EMA 按渲染帧钟推进（编辑器壳首接，ADR-019 M5；只降不升，
    // 降档联动 lightRT 缩放与光数上限——EnsureLightTargets 按档重建）。批④ 起
    // Low 档同时关 FX 链（QualityParams.fxChain——"关 FX 零成本"档位语义）
    const auto now = std::chrono::steady_clock::now();
    if (lastRenderTime_.time_since_epoch().count() != 0) {
        const float dt = std::clamp(
            std::chrono::duration<float>(now - lastRenderTime_).count(), 0.0f, 0.1f);
        quality_.Update(dt * 1000.0, dt);
        postFx_.Simulate(dt); // M8 批④：冲击波生命推进（表现层，渲染帧钟）
    }
    lastRenderTime_ = now;
    // E5（ADR-025 D3）：提炼准备视图 = 双视口并集 + margin（保守）。准备段只对
    // 交集外实体打洞；per-viewport 仍按各自视口精确剔除。无有效 RT = 全量。
    {
        bool have = false;
        Rect u{};
        for (uint32_t i = 0; i < 2; ++i) {
            if (!rts_[i].tex.IsValid() || rts_[i].w == 0 || rts_[i].h == 0) continue;
            const float aspect = (float)rts_[i].w / (float)rts_[i].h;
            const Rect v = (i == 0 ? sceneCam_ : gameCam_).ViewRect(aspect).Expanded(256.0f);
            if (!have) {
                u = v;
                have = true;
            } else {
                u.min.x = std::min(u.min.x, v.min.x);
                u.min.y = std::min(u.min.y, v.min.y);
                u.max.x = std::max(u.max.x, v.max.x);
                u.max.y = std::max(u.max.y, v.max.y);
            }
        }
        if (have)
            rm_.SetExtractView(u);
        else
            rm_.ClearExtractView();
    }
    ExtractScene(ctx);
    RenderViewport(cl, 0, sceneBatcher_, sceneCam_, /*withOverlay=*/true, ctx, simAlpha);
    RenderViewport(cl, 1, gameBatcher_, gameCam_, /*withOverlay=*/false, ctx, simAlpha);
    overlay_.clear();
}

void ViewportRenderer::RenderViewport(rhi::CommandList& cl, uint32_t idx, SpriteBatcher& batcher,
                                      const Camera2D& cam, bool withOverlay,
                                      EditorContext& ctx, float simAlpha) {
    RT& rt = rts_[idx];
    if (!rt.tex.IsValid()) return;
    const float aspect = (float)rt.w / (float)rt.h;
    const Rect view = cam.ViewRect(aspect);
    rm_.SetViewport(cam.center, (view.max.x - view.min.x) * 0.5f,
                    (view.max.y - view.min.y) * 0.5f, 200.0f); // SetViewport 取半宽/半高
    auto packets = rm_.Extract(assets_.Registry(), simAlpha,
                               std::getenv("LEMON_EXTRACT_SERIAL") ? nullptr
                                                                   : &ctx.ActiveWorld().Jobs());
    if (idx == 0) lastSceneVisible_ = rm_.LastStats().visible;

    // 复用缓冲（2026-09-26 渲染提取批：提取段零分配）——两视口串行调用、
    // Bake 消费完即弃，单缓冲安全
    auto& textPackets = textBuf_;
    textPackets.clear();
    auto& fxBarPackets = fxBarBuf_;
    fxBarPackets.clear();
    if (withOverlay) {
        // 实体名标签（屏幕恒定字号：字级 × 1/zoom 反缩放；锚点 = 实体底边中点下方）。
        // M5 性能批纪律：视口外不画（世界 AABB + 屏幕边距），预算封顶 kMaxLabels——
        // 万级实体全画既不可读也不可跑；谓词与 ExtractScene 对齐（禁用/悬空精灵无标签，
        // 原先禁用精灵也画标签是漏网）
        constexpr uint32_t kMaxLabels = 256;
        const float labelScale = 0.9f / cam.zoom;
        const uint32_t ink = overlay::kLabelInk; // 与冒烟像素断言共用（overlay::）
        const float margin = 128.0f / cam.zoom; // 屏幕像素 → 世界空间边距
        auto& reg = assets_.Registry();
        uint32_t labels = 0;
        for (auto [ent, tf, sr] : ctx.ActiveScene().View<ecs::Transform2D, ecs::SpriteRenderer>().each()) {
            (void)tf;
            if (labels >= kMaxLabels) break;
            if (!(sr.flags & kSrEnabled)) continue;
            if (!reg.IsValidSprite(sr.spriteId)) continue;
            Entity e = Scene::FromEntt(ent);
            ecs::WorldTransform2D wt{};
            ecs::ComputeWorldTransform(ctx.ActiveScene(), e, wt);
            if (wt.pos.x < view.min.x - margin || wt.pos.x > view.max.x + margin ||
                wt.pos.y < view.min.y - margin || wt.pos.y > view.max.y + margin)
                continue; // 视口（+边距）外
            char label[40];
            if (const ecs::Meta* m = ctx.ActiveScene().TryGet<ecs::Meta>(e); m && m->tag[0])
                std::snprintf(label, sizeof(label), "%s", m->tag);
            else
                std::snprintf(label, sizeof(label), "#%u", (uint32_t)(e.id & 0xFFFFFFFF));
            const uint32_t spriteH = reg.IsValidSprite(sr.spriteId)
                                         ? reg.GetSprite(sr.spriteId).heightPx
                                         : ProceduralAtlas::kCellPx;
            Vec2 anchor{wt.pos.x - assets_.Font().TextWidth(label, labelScale) * 0.5f,
                        wt.pos.y + wt.scale.y * spriteH * 0.5f + 4.0f / cam.zoom};
            assets_.Font().DrawTextBuiltIn(textPackets, label, anchor, labelScale, ink);
            ++labels;
        }
    }

    // M6a 批①：世界空间表现通道（GameView 专属；06 §8 恒定原则——恒走 sprite
    // 管线）。本体 = 引擎 renderer::AppendGameFx（M7a 批④ 下沉，lemon-game 共用，
    // 防第三套实现）；此处保留渲染帧时钟（lastFxTime_）与出 Play 复位。
    if (!withOverlay && ctx.Playing()) {
        const auto now = std::chrono::steady_clock::now();
        const float fxDt = lastFxTime_.time_since_epoch().count() == 0
                               ? 0.0f
                               : std::clamp(
                                     std::chrono::duration<float>(now - lastFxTime_).count(),
                                     0.0f, 0.1f);
        lastFxTime_ = now;
        renderer::AppendGameFx(ctx.ActiveWorld().Fx(), ctx.ActiveScene(), view,
                               assets_.WhiteSprite(), assets_.Font(), assets_.Registry(),
                               fxDt, fxBarPackets, textPackets);
    } else if (!withOverlay) {
        lastFxTime_ = {}; // 出 Play 复位（重进 Play 首帧 dt=0）
    }

    const float clear[4] = {0.09f, 0.10f, 0.13f, 1.0f};
    // M8 批④ GameView 三分支（02 §4 FX Pass；SceneView idx=0 恒走原路径——编辑视口
    // 不吃光照/后处理，同因）：
    //   开灯 + fxChain：sceneRT → lightRT → 合成 fxSceneRT（offscreen composite）
    //     → FX 链（bloom 双滤波）→ gameRT 块（fxFinal + 豁免段 + RmlUi）
    //   关灯 + fxChain：场景段 fxSceneRT → FX 链 → gameRT 块（同上，豁免段结构同构）
    //   Low 档（fxChain=false）：批②③ 原路径逐字保留（关链零成本机械口径）
    const bool lightsOn = idx == 1 && (rm_.AliveLightCount() > 0 || rm_.AliveBlobCount() > 0);
    const bool fxOn = idx == 1 && quality_.Params().fxChain;
    if (lightsOn) {
        EnsureLightTargets(rt.w, rt.h);
        if (fxOn) postFx_.EnsureTargets(rt.w, rt.h);
        const auto lightItems = rm_.ExtractLights(simAlpha);
        const auto blobItems = rm_.ExtractBlobs(simAlpha);
        lightCompositor_.Prepare(lightItems, blobItems, quality_.Params().lightBudget,
                                 &assets_.Registry());

        const Mat3x2 vp = cam.ViewProj(aspect);
        // 分段帧容量一次声明（两段总量；段间扩容会重建实例环，首段已录命令引用
        // 旧 buffer = 提交期 UAF——Bake append 头注契约）
        batcher.Reserve((uint32_t)(packets.size() + textPackets.size() + fxBarPackets.size()));
        // 场景段：精灵/粒子（受光层 ≤250；text/fxBar 走豁免通道不在此段）
        batcher.Bake(assets_.Registry(), packets);
        cl.BeginOffscreenPass(sceneRt_.tex, clear);
        cl.SetViewportScissor(sceneRt_.w, sceneRt_.h);
        batcher.Record(cl, vp);
        cl.EndPass();
        // 光照段：lightRT CLEAR = ambient 底色，光源四边形 + blob 椭圆暗斑按混合叠加
        lightCompositor_.RenderLightPass(cl, lightRt_.tex, &assets_.Registry(), vp, lightRt_.w,
                                         lightRt_.h);
        // 合成段 + FX 链（M8 批④）：终点 fxSceneRT（RGBA8Unorm——02 §8 拍板）；
        // Low 档 = 批②③ 原语义 gameRT 直写（豁免段后画）
        if (fxOn) {
            cl.BeginOffscreenPass(postFx_.SceneRt(), clear);
            cl.SetViewportScissor(rt.w, rt.h);
            lightCompositor_.RenderComposite(cl, /*offscreen=*/true);
            cl.EndPass();
            postFx_.RenderChain(cl); // bloom 五离屏块（extract→down×2→up×2）
            cl.BeginOffscreenPass(rt.tex, clear);
            cl.SetViewportScissor(rt.w, rt.h);
            postFx_.RenderFinal(cl); // 显示终点 gameRT 块内：扰动+加色+色调
        } else {
            cl.BeginOffscreenPass(rt.tex, clear);
            cl.SetViewportScissor(rt.w, rt.h);
            lightCompositor_.RenderComposite(cl);
        }
        // 豁免段（ADR-019 M3：血条 251/飘字 252/位图文本 254 与 RmlUi 不受光不吃
        // FX——按产包通道切分：text/fxBar 走 FX 后追加烘焙）→ UI
        // F35 对齐注记：游戏壳 GameEntry 同构段已提炼 FinishExemptAndUi/FinishFxAndUi
        // 单点（编辑器侧 append 烘焙形态不同暂不共享），改豁免段排布两侧同步
        const uint32_t headBatches = batcher.LastBatchCount();
        batcher.Bake(assets_.Registry(), {}, {}, textPackets,
                     std::span<const SpritePacket>(fxBarPackets), /*append=*/true);
        batcher.RecordRange(cl, vp, headBatches, batcher.LastBatchCount() - headBatches);
        // 批③a（ADR-014）：RmlUi 叠画于豁免段之上——同一 gameRT 块内、EndPass 之前。
        // M10 批①（ADR-023 D5）：门控扩"Ui 预览卡片态"——非 Play 也走同一 gameUi_ 钩
        // （同一 RenderInterface，T3 无分叉红线）；Edit 态 shown 集只含 origin=Edit 文档
        // （StopPlay 清场豁免链保证，D-2），预览渲 context 即渲 Edit 文档
        if (gameUi_ && (ctx.Playing() || uiPreview_)) gameUi_(cl, rt.w, rt.h);
        cl.EndPass();
        return;
    }
    if (fxOn) {
        // FX 开 + 关灯帧（M8 批④）：场景段渲 fxSceneRT → FX 链 → gameRT 块。豁免段
        // 结构与开灯帧同构（text/fxBar 不吃 FX）；从原"一次全量 Bake"拆双段——
        // Reserve 帧容量一次声明（append 契约同上）
        postFx_.EnsureTargets(rt.w, rt.h);
        const Mat3x2 vp = cam.ViewProj(aspect);
        batcher.Reserve((uint32_t)(packets.size() + textPackets.size() + fxBarPackets.size()));
        batcher.Bake(assets_.Registry(), packets);
        cl.BeginOffscreenPass(postFx_.SceneRt(), clear);
        cl.SetViewportScissor(rt.w, rt.h);
        batcher.Record(cl, vp);
        cl.EndPass();
        postFx_.RenderChain(cl);
        cl.BeginOffscreenPass(rt.tex, clear);
        cl.SetViewportScissor(rt.w, rt.h);
        postFx_.RenderFinal(cl);
        const uint32_t headBatches = batcher.LastBatchCount();
        batcher.Bake(assets_.Registry(), {}, {}, textPackets,
                     std::span<const SpritePacket>(fxBarPackets), /*append=*/true);
        batcher.RecordRange(cl, vp, headBatches, batcher.LastBatchCount() - headBatches);
        // M10 批①：Ui 预览卡片态同门控扩展（与上方开灯帧同注——同一 gameUi_ 钩）
        if (gameUi_ && (ctx.Playing() || uiPreview_)) gameUi_(cl, rt.w, rt.h);
        cl.EndPass();
        return;
    }

    batcher.Bake(assets_.Registry(), packets, {},
                 textPackets, withOverlay ? std::span<const SpritePacket>(overlay_)
                                          : std::span<const SpritePacket>(fxBarPackets));

    cl.BeginOffscreenPass(rt.tex, clear); // RT 显式声明（#11）；EndPass 转 SHADER_READ
    cl.SetViewportScissor(rt.w, rt.h);
    batcher.Record(cl, cam.ViewProj(aspect));
    // 批③a（ADR-014）：游戏 UI（RmlUi）叠画于 sprite 之上——同一动态渲染块内、
    // EndPass 之前（离屏块 loadOp 恒 CLEAR，块后另开块会清内容；此为唯一合法插入点）。
    // M10 批①（ADR-023 D5）：门控扩"Ui 预览卡片态"（仅 GameView 视口）——非 Play
    // 预览与 Play 同一 gameUi_ 钩（T3 无分叉红线）；"GameView = Play 时即游戏画面"
    // 语义不动：ctx.Playing() 恒先真
    if (idx == 1 && gameUi_ && (ctx.Playing() || uiPreview_)) gameUi_(cl, rt.w, rt.h);
    cl.EndPass();
}

void ViewportRenderer::EnsureLightTargets(uint32_t gameW, uint32_t gameH) {
    // sceneRT 全分辨率跟随 gameRT（其重建已被面板侧尺寸稳定节流约束——漂移期
    // gameRT 尺寸不动，此处用实际尺寸保证合成 1:1 采样）
    if (!sceneRt_.tex.IsValid() || sceneRt_.w != gameW || sceneRt_.h != gameH) {
        if (sceneRt_.tex.IsValid()) {
            device_->WaitIdle(); // 低频重建（gameRT 同款停稳语义）
            device_->DestroyTexture(sceneRt_.tex);
        }
        sceneRt_.w = gameW;
        sceneRt_.h = gameH;
        sceneRt_.tex = device_->CreateTexture({.width = gameW, .height = gameH,
                                               .renderTarget = true, .debugName = "gameSceneRT"});
        device_->BindTextureToSlot(sceneRt_.tex, kSceneRtTexSlot); // 建时绑一次（M4.7-P0）
    }
    // lightRT 按质量档缩放（ADR-019 M5/D8：Low=1/4·Med=1/2·High=全分辨率；档变 =
    // scale 变 = 尺寸变 → 自然重建；≥8px 防面板极小）
    const float scale = quality_.Params().lightRtScale;
    const uint32_t lw = std::max(8u, (uint32_t)std::lroundf((float)gameW * scale));
    const uint32_t lh = std::max(8u, (uint32_t)std::lroundf((float)gameH * scale));
    if (!lightRt_.tex.IsValid() || lightRt_.w != lw || lightRt_.h != lh) {
        if (lightRt_.tex.IsValid()) {
            device_->WaitIdle();
            device_->DestroyTexture(lightRt_.tex);
        }
        lightRt_.w = lw;
        lightRt_.h = lh;
        lightRt_.tex = device_->CreateTexture({.width = lw, .height = lh,
                                               .renderTarget = true, .debugName = "gameLightRT"});
        device_->BindTextureToSlot(lightRt_.tex, kLightRtTexSlot);
    }
}

// ------------------------------------------------------------- overlay ----
void ViewportRenderer::PushOverlayQuad(Vec2 pos, Vec2 size, float rot, uint32_t rgba,
                                       int16_t order) {
    SpritePacket p{};
    p.spriteId = assets_.WhiteSprite();
    p.colorBits = rgba;
    p.posX = pos.x;
    p.posY = pos.y;
    p.rot = rot;
    // SpritePacket.scale = 世界像素边长（Extract/DrawText 同约定；shader 直接作四边形
    // 世界 extent 消费）——M4.7-P0：此处曾误除 kCellPx(64) 致 overlay 整体缩小 64 倍
    // （1.5px 线宽 → 0.023px），网格/选框/手柄全部亚像素不可见
    p.scaleX = size.x;
    p.scaleY = size.y;
    p.key = renderer::MakeBatchKey(0, renderer::BlendKind::Alpha, renderer::FilterKind::Linear,
                                   (uint32_t)kOverlayLayer);
    p.sortKey = ((uint64_t)(uint32_t)kOverlayLayer << 56) | ((uint64_t)(uint16_t)order << 40);
    overlay_.push_back(p);
}

void ViewportRenderer::PushOverlayLine(Vec2 a, Vec2 b, uint32_t rgba, float lineW, int16_t order) {
    Vec2 d = b - a;
    float len = Length(d);
    if (len < 1e-3f) return;
    PushOverlayQuad((a + b) * 0.5f, Vec2{len, lineW}, std::atan2(d.y, d.x), rgba, order);
}

void ViewportRenderer::PushOverlayRect(Vec2 center, Vec2 size, float rot, uint32_t rgba,
                                       float lineW, int16_t order) {
    const float cs = std::cos(rot), sn = std::sin(rot);
    auto corner = [&](float sx, float sy) {
        return Vec2{center.x + cs * sx * size.x * 0.5f - sn * sy * size.y * 0.5f,
                    center.y + sn * sx * size.x * 0.5f + cs * sy * size.y * 0.5f};
    };
    Vec2 c0 = corner(-1, -1), c1 = corner(1, -1), c2 = corner(1, 1), c3 = corner(-1, 1);
    PushOverlayLine(c0, c1, rgba, lineW, order);
    PushOverlayLine(c1, c2, rgba, lineW, order);
    PushOverlayLine(c2, c3, rgba, lineW, order);
    PushOverlayLine(c3, c0, rgba, lineW, order);
}

// --------------------------------------------------------------- 拾取 ----
bool ViewportRenderer::WorldBoundsOf(EditorContext& ctx, Entity e, Vec2& center, Vec2& size,
                                     float& rot) const {
    Scene& s = ctx.ActiveScene();
    if (!s.Alive(e)) return false;
    const ecs::Transform2D* t = s.TryGet<ecs::Transform2D>(e);
    if (!t) return false;
    ecs::WorldTransform2D wt{};
    if (!ecs::ComputeWorldTransform(s, e, wt)) {
        wt.pos = t->pos;
        wt.rot = t->rot;
        wt.scale = t->scale;
    }
    center = wt.pos;
    rot = wt.rot;
    if (const ecs::SpriteRenderer* sr = s.TryGet<ecs::SpriteRenderer>(e);
        sr && assets_.Registry().IsValidSprite(sr->spriteId)) {
        const auto& info = assets_.Registry().GetSprite(sr->spriteId);
        size = Vec2{wt.scale.x * info.widthPx, wt.scale.y * info.heightPx};
    } else {
        size = Vec2{24.0f * wt.scale.x, 24.0f * wt.scale.y};
    }
    return true;
}

ecs::Entity ViewportRenderer::Pick(EditorContext& ctx, Vec2 worldPos) const {
    Scene& s = ctx.ActiveScene();
    Entity best = Entity::Null();
    float bestD = 1e30f;
    s.Each([&](Entity e) {
        Vec2 c, sz;
        float rot = 0;
        if (!WorldBoundsOf(ctx, e, c, sz, rot)) return;
        Vec2 d{worldPos.x - c.x, worldPos.y - c.y};
        const float cs = std::cos(-rot), sn = std::sin(-rot);
        Vec2 l{cs * d.x - sn * d.y, sn * d.x + cs * d.y};
        if (std::fabs(l.x) > sz.x * 0.5f || std::fabs(l.y) > sz.y * 0.5f) return;
        float dist = Length(d);
        if (dist < bestD) {
            bestD = dist;
            best = e;
        }
    });
    return best;
}

Vec2 ViewportRenderer::WorldToScreen(const Camera2D& cam, Vec2 world, uint32_t rtW,
                                     uint32_t rtH) const {
    const float aspect = (float)rtW / (float)rtH;
    Vec2 ndc = cam.ViewProj(aspect).Apply(world); // [-1,1]，Y 向下
    return Vec2{(ndc.x * 0.5f + 0.5f) * (float)rtW, (ndc.y * 0.5f + 0.5f) * (float)rtH};
}

Vec2 ViewportRenderer::ScreenToWorld(const Camera2D& cam, Vec2 screen, uint32_t rtW,
                                     uint32_t rtH) const {
    const float aspect = (float)rtW / (float)rtH;
    // ViewProj = Ortho(center, hw, hh)：world = (screen01*2-1)*(hw,hh) + center
    const float hw = cam.HalfWidth(aspect), hh = cam.halfHeight;
    return Vec2{(screen.x / (float)rtW * 2.0f - 1.0f) * hw + cam.center.x,
                (screen.y / (float)rtH * 2.0f - 1.0f) * hh + cam.center.y};
}

} // namespace lemon::editor
