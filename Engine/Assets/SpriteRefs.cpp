// Lemon 引擎 — SpriteRefs 实现（M7a 批②；语义自 EditorContext::ResolveSpriteRefs
// 逐行移植——纯函数化，查询面经 SpriteRefSource 注入）
#include "Assets/SpriteRefs.h"

#include <functional>

#include "Components/CoreComponents.h" // ecs::Hierarchy（子树链遍历）

namespace lemon::assets {
namespace {

/// 单组件归一体（整场/树域两入口共享——语义分叉 = 孵化路径与装载路径渲染口径
/// 漂移，此处物理上只此一份）
void ResolveOne(ecs::SpriteRenderer& sr, const SpriteRefSource& src,
                SpriteRefStats& st) {
    if (sr.spriteGuid != 0) {
        const SpriteEntryView* en = src.SpriteByGuid(sr.spriteGuid);
        if (en && en->alive && en->spriteId != 0) {
            // id 落在合法域内 = 已是当前进程真值，保号不覆写（guid 只锚资产，
            // cell 是层内偏移）：切片表 = cell 区间 [sliceBase, +count)，整图 =
            // 本体号（区间判定语义见 SpriteRefs.h 文件头）
            const uint32_t cur = sr.spriteId;
            const bool inRange =
                (en->sliceCount == 0 && cur == en->spriteId) ||
                (en->sliceCount > 0 && cur >= en->sliceBase &&
                 cur < en->sliceBase + en->sliceCount);
            if (!inRange)
                sr.spriteId = en->sliceCount > 0 ? en->sliceBase : en->spriteId;
        } else {
            ++st.danglingGuid;
        }
    } else if (sr.spriteId >= src.SpriteIdBase()) {
        if (const SpriteEntryView* en = src.SpriteByWholeId(sr.spriteId);
            en && en->alive) {
            sr.spriteGuid = en->guid;
            ++st.backfilled;
        }
    }
}

} // namespace

SpriteRefStats ResolveSpriteRefs(ecs::Scene& scene, const SpriteRefSource& src) {
    SpriteRefStats st;
    scene.Each([&](ecs::Entity e) {
        if (ecs::SpriteRenderer* sr = scene.TryGet<ecs::SpriteRenderer>(e))
            ResolveOne(*sr, src, st);
    });
    return st;
}

SpriteRefStats ResolveTreeSpriteRefs(ecs::Scene& scene, const SpriteRefSource& src,
                                     ecs::Entity root) {
    SpriteRefStats st;
    if (root.IsNull()) return st;
    // 递归拉平为显式栈无必要：prefab 树深 = 作者档形状（实测个位数），且
    // ResolveTreeScripts 同款递归先例在案
    std::function<void(ecs::Entity)> walk = [&](ecs::Entity e) {
        if (ecs::SpriteRenderer* sr = scene.TryGet<ecs::SpriteRenderer>(e))
            ResolveOne(*sr, src, st);
        if (const ecs::Hierarchy* h = scene.TryGet<ecs::Hierarchy>(e))
            for (ecs::Entity c = h->firstChild; !c.IsNull();) {
                const ecs::Entity next = scene.Get<ecs::Hierarchy>(c).next;
                walk(c);
                c = next;
            }
    };
    walk(root);
    return st;
}

} // namespace lemon::assets
