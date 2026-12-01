// Lemon 编辑器 — 入口（M4.md §1.1：lemon-editor 可执行目标；同源双入口 ADR-005）
// 用法：
//   lemon-editor                                   # 交互编辑
//   lemon-editor --validate                        # Vulkan 验证层常开
//   lemon-editor --smoke --frames 120 --validate --screenshot out.png [--demo]
//                  # 无头冒烟：跑 N 帧 + 自检断言 + 截屏（§6 #13；进 CI）
//   lemon-editor --project <dir>                   # 打开项目（M4.4：资产管线根目录）
//   lemon-editor --project <dir> --smoke --play --frames 240 [--script <Game.dll>]
//                  # 资产链/脚本刷怪冒烟（PNG 导入 + 热替换 + Instantiate.Spawn）
//   lemon-editor --final [--project <父目录>] [--frames 260]
//                  # M4.5 终验：向导建项目 → 判据场景 → Play/热重载/备份全量化
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "App/EditorApp.h"

namespace {

// 参数非法拒启（测试报告观察 1/2：此前 --frames abc/-5 静默按 0 = 无限运行、
// --smoke-close 乱值无告警跑普通模式——CI 手滑即挂起/错跑）
int usageExit(const char* why) {
    std::printf("%s\n", why);
    std::printf("usage: lemon-editor [--smoke] [--frames N] [--validate] [--demo] "
                "[--screenshot out.png] [--project dir] [--scene f.scene] "
                "[--save-scene f.scene] [--play] [--script Game.dll] [--final] "
                "[--no-reopen] [--smoke-close clean|dirty] [--smoke-drag] "
                "[--smoke-ui] [--smoke-anim] [--bench-survivor] [--gen-vs-template dir] "
                "[--smoke-template] [--smoke-guid] [--smoke-uirml] [--smoke-audio] "
                "[--smoke-light] [--bench-lights] [--smoke-fx] [--bench-survivor-lit] "
                "[--smoke-hidpi] [--smoke-prefs] [--smoke-lang zh-CN|en] "
                "[--smoke-tilemap] [--smoke-tile] [--smoke-ysort] "
                "[--smoke-package] [--gen-td-template dir] [--smoke-td] "
                "[--smoke-uibind] [--smoke-uikit] [--smoke-uipreview] [--smoke-uiloc] "
                "[--smoke-viewport] [--smoke-assets] [--ui-dump doc]\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    lemon::editor::EditorLaunch launch;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) {
            const char* v = argv[++i];
            char* end = nullptr;
            const long n = std::strtol(v, &end, 10);
            if (!v[0] || !end || *end != '\0' || n < 0)
                return usageExit("--frames 非法值：非数字或负数（应为 ≥0 整数；0 = 无限运行）");
            launch.frames = (int)n;
        } else if (!std::strcmp(argv[i], "--validate"))
            launch.validate = true;
        else if (!std::strcmp(argv[i], "--smoke"))
            launch.smoke = true;
        else if (!std::strcmp(argv[i], "--demo"))
            launch.demoWindow = true;
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc)
            launch.screenshot = argv[++i];
        else if (!std::strcmp(argv[i], "--project") && i + 1 < argc)
            launch.projectDir = argv[++i];
        else if (!std::strcmp(argv[i], "--scene") && i + 1 < argc)
            launch.openScene = argv[++i];
        else if (!std::strcmp(argv[i], "--save-scene") && i + 1 < argc)
            launch.saveScene = argv[++i];
        else if (!std::strcmp(argv[i], "--play"))
            launch.playTest = true;
        else if (!std::strcmp(argv[i], "--final"))
            launch.finalTest = launch.smoke = launch.playTest = true; // 终验（含冒烟+Play）
        else if (!std::strcmp(argv[i], "--script") && i + 1 < argc)
            launch.script = argv[++i];
        else if (!std::strcmp(argv[i], "--no-reopen"))
            launch.noReopen = true; // M4.6：跳过"自动重开上次项目"
        else if (!std::strcmp(argv[i], "--smoke-close") && i + 1 < argc) {
            const char* v = argv[++i];
            if (std::strcmp(v, "clean") && std::strcmp(v, "dirty"))
                return usageExit("--smoke-close 非法值（应为 clean|dirty）");
            launch.smokeClose = v; // clean|dirty：关闭状态机交互冒烟
        } else if (!std::strcmp(argv[i], "--smoke-drag"))
            launch.smokeDrag = true; // 视口拖拽注入冒烟（M4.7c 交互回归）
        else if (!std::strcmp(argv[i], "--smoke-ui"))
            launch.smokeUi = true; // 真人会话注入冒烟（快捷键/Undo/保存/重命名/导航等）
        else if (!std::strcmp(argv[i], "--smoke-anim"))
            launch.smokeAnim = launch.smoke = launch.playTest = true; // 动画链冒烟（M5 批③）
        else if (!std::strcmp(argv[i], "--smoke-assets"))
            launch.smokeAssets = true; // 资源面板 v2 真人操作链冒烟（ADR-024 批④）
        else if (!std::strcmp(argv[i], "--smoke-lang") && i + 1 < argc)
            launch.smokeLang = argv[++i]; // 冒烟语言覆写（默认钉 zh-CN；en 态宽度回归锚）
        else if (!std::strcmp(argv[i], "--bench-survivor"))
            launch.benchSurvivor = true; // M5 压测基线（1 万怪刷怪 + Immediate + 帧时）
        else if (!std::strcmp(argv[i], "--bench-scene"))
            launch.benchScene = true; // 任意 --project/--scene 场景压测（帧八段 + 逐系统分解，只报数）
        else if (!std::strcmp(argv[i], "--gen-vs-template") && i + 1 < argc)
            launch.genVsTemplate = argv[++i]; // M5 批④：模板生成（开发工具，跑一次）
        else if (!std::strcmp(argv[i], "--gen-td-template") && i + 1 < argc)
            launch.genTdTemplate = argv[++i]; // M9 批⑦：TD 模板生成（纯文件，跑一次入库）
        else if (!std::strcmp(argv[i], "--smoke-template"))
            launch.smokeTemplate = launch.smoke = launch.playTest = true; // 模板链冒烟
        else if (!std::strcmp(argv[i], "--smoke-audio"))
            launch.smokeAudio = true; // M6c 批①：音频资产链（须配 --project）
        else if (!std::strcmp(argv[i], "--smoke-guid"))
            launch.smokeGuid = true; // sprite 引用稳定性链冒烟（M6a 批⓪ T5，无头跑完即退）
        else if (!std::strcmp(argv[i], "--smoke-uirml"))
            launch.smokeUirml = launch.playTest = true; // RmlUi 呈现地基冒烟（M6b 批③a：
                                                         // gameRT 像素断言 + 独立裁决链）
        else if (!std::strcmp(argv[i], "--smoke-uibind"))
            launch.smokeUibind = true; // 绑定引擎面冒烟（M10 批②：内存夹具 + C++ 直驱
                                       // ApplyOps + DOM 探针；无 Play 无像素断言）
        else if (!std::strcmp(argv[i], "--smoke-uiloc"))
            launch.smokeUiloc = true; // 本地化引擎面冒烟（M10 批④：内存夹具 + locale 表
                                      // 直喂 + SetLocale op 正向重灌断言；无 Play 无像素）
        else if (!std::strcmp(argv[i], "--ui-dump") && i + 1 < argc)
            launch.uiDumpDoc = argv[++i]; // M10 批⑤：UI 走查观察口（f40/f140 两拍
                                          // DumpDocument + 诊断汇总进日志；verdict 无关）
        else if (!std::strcmp(argv[i], "--smoke-light"))
            launch.smokeLight = launch.smoke = true; // M8 批② 光贴图冒烟：三段式开灯帧
                                                     // + 关灯帧逐位同 + gizmo + 三档 lightRT
        else if (!std::strcmp(argv[i], "--bench-lights"))
            launch.benchLights = true; // M8 批②：64 灯场 fps 压测（BenchVerdict 聚合）
        else if (!std::strcmp(argv[i], "--smoke-fx"))
            launch.smokeFx = launch.smoke = true; // M8 批④ 后处理链冒烟：bloom/色调/
                                                   // 冲击波三断言 + 关灯帧逐位同 + 三档
        else if (!std::strcmp(argv[i], "--smoke-hidpi"))
            launch.smokeHidpi = launch.smoke = true; // review 2026-11-02 F12：HiDPI 密度
                                                     // 路径防回归（像素=逻辑×密度 + 设计
                                                     // 行高；须在无 LEMON_NO_HIGHDPI 的
                                                     // 进程跑——回归脚本专步 unset）
        else if (!std::strcmp(argv[i], "--smoke-prefs"))
            launch.smokePrefs = true; // M15 批⑭：首选项模态冒烟（f5 打开对话框 +
                                      // 缩放/字号生效；设置档经环境变量注入）
        else if (!std::strcmp(argv[i], "--smoke-tilemap"))
            launch.smokeTilemap = launch.smoke = true; // M9 批②：tilemap 竖切冒烟
                                                       //（夹具项目自播种；Edit vs Play
                                                       // gameRT 逐位同 + 三像素 + 复原）
        else if (!std::strcmp(argv[i], "--smoke-ysort"))
            launch.smokeYsort = true; // M12 批②：按 Y 排序冒烟（夹具项目自播种；跨图集页
                                      // 前后随 Y 翻转 + Edit vs Play 逐位同 + 检查器
                                      // 勾选行注入 + Undo 复原；独立裁决链）
        else if (!std::strcmp(argv[i], "--smoke-tile"))
            launch.smokeTile = true; // M9 批④：编辑器瓦片链（五工具输入画图 +
                                     // Undo/Redo/存读逐字节 + Edit/Play 逐位同）
        else if (!std::strcmp(argv[i], "--smoke-package"))
            launch.smokePackage = true; // S2 批②：打包面板冒烟（须配 --project——
                                        // 开面板 + dry-run 同链自证 + RESULT 裁决）
        else if (!std::strcmp(argv[i], "--smoke-td"))
            launch.smokeTd = launch.smoke = launch.playTest = true; // M9 批⑦ ⑦b：
                                                                    // TD 10 波自动通关
        else if (!std::strcmp(argv[i], "--smoke-uikit"))
            launch.smokeUikit = launch.smoke = launch.playTest = true; // M10 批③：
                                                                       // UiKit 零手写冒烟
                                                                       //（向导 blank+勾选闭环）
        else if (!std::strcmp(argv[i], "--smoke-uipreview"))
            launch.smokeUipreview = true; // M10 批①：非 Play Ui 预览冒烟（uirml 夹具
                                          // 复用；独立裁决链——不隐含 smoke/playTest）
        else if (!std::strcmp(argv[i], "--smoke-viewport"))
            launch.smokeViewport = true; // M13 批②：编辑器设计分辨率消费面冒烟（夹具项目
                                         // 空目录自播种 viewport=960×720；独立裁决链）
        else if (!std::strcmp(argv[i], "--bench-survivor-lit"))
            launch.benchSurvivorLit = true; // M8 批④：压测 A 干跑（survivor 全链 +
                                            // 64 灯 + 8 blob + FX；fps≥60 门禁，终验批⑥）
        else
            return usageExit((std::string("unknown arg: ") + argv[i]).c_str());
    }
    lemon::editor::EditorApp app;
    return app.Run(launch);
}
