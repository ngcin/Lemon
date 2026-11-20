// Lemon 编辑器 — --smoke-package 冒烟（S2 批②）：打包面板薄壳机器证。
// Seed = 开 Package 面板 + 即发 dry-run（前置探测 + 计划行，秒级；与 CLI/回归
// package-win-dry 步同一条脚本链——薄壳纪律：编辑器冒烟不打独立探测路径）。
// 裁决 = 末帧 PackageRunner 终态 + RESULT(dry-run) 行双判。prlctl 缺席机器
// 不进本冒烟（回归步 SKIP 先例守门），故探测行恒可判。
#include "App/EditorApp.h"
#include "Assets/PackageRunner.h"

#include <cstdio>

#include "Core/Log.h"

namespace lemon::editor {

/// 预循环播种（Run 主循环 smoke 播种区调用；面板 OnGui 每帧 Poll 驱动）
void EditorApp::SmokePackageSeed() {
    if (PanelRegistry::Entry* e = panels_.FindEntry("Package")) e->open = true;
    PackageRunner::Options opt;
    opt.scriptPath = LEMON_PACKAGE_SCRIPT;
    opt.projectDir = ctx_.Assets().ProjectRoot();
    opt.outDir = ctx_.Assets().ProjectRoot() + "/.lemon/pkg"; // 面板默认值同源
    opt.dryRun = true;
    if (!pkgRunner_.Start(opt))
        LEMON_ERROR("package-smoke: dry-run 启动失败");
}

/// 末帧裁决（退出码单源；结论行 = 回归 grep 锚）
bool EditorApp::SmokePackageVerdict() {
    PackageRunner& p = pkgRunner_;
    const bool done = p.GetState() == PackageRunner::State::Done;
    const bool ok = done && p.ExitCode() == 0 &&
                    p.ResultLine().find("=> OK") != std::string::npos;
    std::printf("package-smoke: state=%s exit=%d result=\"%s\" => %s\n",
                p.GetState() == PackageRunner::State::Done ? "done"
                    : p.GetState() == PackageRunner::State::Cancelled ? "cancelled"
                                                                      : "running",
                p.ExitCode(), p.ResultLine().c_str(), ok ? "OK" : "FAIL");
    return ok;
}

} // namespace lemon::editor
