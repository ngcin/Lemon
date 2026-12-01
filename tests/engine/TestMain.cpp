// Lemon 引擎单测入口（M7c 批⓪ T2：域 TU 汇总调用；调用序 = Core→Renderer→ECS→
// Scene→Tilemap→Gameplay→Assets→Editor→Audio→Light→PostFx，域内保持原文件定义序）
#include "TestFramework.h"

int g_checks = 0;

int main() {
    RunCoreTests();
    RunRendererTests();
    RunEcsTests();
    RunSceneTests();
    RunTilemapTests();
    RunGameplayTests();
#ifdef LEMON_EDITOR_CORE
    RunAssetsTests();
#endif
#ifdef LEMON_EDITOR_CORE
    RunEditorTests();
#endif
    RunAudioTests();
    RunLightTests();
    RunPostFxTests();
    // 批⑮ #92：checks 下限绊线——此前 g_checks 只打印不校验，「删断言/删用例」
    // 类静默回归（套件照样 exit 0）无任何拦截。阈值随批上调（当前 35,682，
    // mutation 体检钉板 +48：EntityRef 防御族/clip 边界/HexToGuid 直测/查询边界
    // 族，Reports/2026-11-08-mutation-audit.md；批 Q1 +6：HexToGuid 超长拒收族
    // = F19 防回归位；M9 批② +61：派生查询/resolve 分级/钳制滑墙族/chunk 渲染族；
    // M9 批③ +66：47 类规则/落笔 3×3 重算/派生快照/样例资产防锈；
    // M9 批④ +38：tileset empty/序列化 roundtrip/样例空瓦/笔刷五件与 Undo 回写；
    // M9 批⑤ +56：流场 BFS/采样墙排除/摊销/孪生锁步/早退零漂移/哈希空池闸；
    // 绊线 = 防大幅缩水非逐位钉死）；
    // LEMON_EDITOR_CORE 关（无编辑器域）时总数低一档，按同差值放宽
#ifdef LEMON_EDITOR_CORE
    constexpr int kChecksFloor = 36300; // M15 批⑮：菜单命令表快照/不变量 +470（36,677 实测）
#else
    constexpr int kChecksFloor = 25000;
#endif
    if (g_checks < kChecksFloor) {
        LEMON_LOG("FAIL: engine-tests check count %d < floor %d（静默断言丢失绊线，"
                  "M8.5 批⑮ #92）", g_checks, kChecksFloor);
        return 1;
    }
    LEMON_LOG("engine-tests: %d checks OK (floor %d)", g_checks, kChecksFloor);
    return 0;
}
