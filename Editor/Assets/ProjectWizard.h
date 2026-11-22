// Lemon 编辑器 — 新建项目向导（M4.md §5 M4.5；06 §1 布局 + §7 模板）
// blank 模板：目录骨架 + project.lemon + Game/ 脚本工程（HintPath 引 SDK）+
// 种子资产 spawn.png（固定 guid，SpawnerBehaviour 引用）+ Scenes/Main.scene。
// 纯文件系统 + SceneArchive（零 GPU/ImGui——lemon-editor-core 可单测）。
// 06 §1 模型：引擎独立安装、项目引用（升级永不触碰用户目录）；SDK 路径在创建期
// 以绝对 HintPath 固化（M5 随安装器改相对/环境变量锚点时再迁）。
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lemon::editor {

/// 类名是否 C# 关键字（review 2026-11-02 F29）：标识符字符校验只拦字符集，
/// 关键字类名（class/static/…）过校验后模板生成 `public sealed class class`
/// 炸编译，两类失败都伪装成「15s 挂载超时（编译失败？）」——校验链单源
///（Inspector 新建脚本对话框 + AddBehaviourScript 同判）。保留字 + 易混
/// 上下文关键字（record/var/async 等）一律拒（fail-safe 方向）。
bool IsCSharpKeyword(std::string_view name);

struct ProjectDesc {
    std::string parentDir;       // 绝对父目录（项目落 <parent>/<name>/）
    std::string name;            // 项目名（= 目录名；csproj 程序集名随模板）
    std::string sdkDir;          // Lemon.SDK.dll 所在目录（绝对；HintPath）
    std::string engineVersion;   // 写入 project.lemon 的引擎版本锚点
    std::string templateName;    // "blank"（缺省，代码生成）| "vs-survivor"（目录拷贝，M5 批④）
    std::string templateDir;     // 模板源根（LEMON_TEMPLATE_DIR/vs-survivor；空 = 内置解析）
    // M10 批③（ADR-023 D7）：勾选安装 UiKit 组件库（blank 分支消费——拷 kit 资产
    // + GameMain 注册 + Main.scene 种子实体挂三控制器 = 零手写得菜单/暂停/HUD；
    // vs/TD 模板分支已随模板内置，本位忽略）。kit 源根 = LEMON_TEMPLATE_DIR/Shared/UiKit
    bool uikit = false;
};

class ProjectWizard {
public:
    /// 创建项目（06 §1 向导：blank = 代码生成；vs-survivor = 模板目录拷贝 +
    /// project.lemon 重写（新项目 GUID=存档隔离键）+ Game/*.csproj HintPath 重锚）。
    /// 成功返回项目根绝对路径；失败（目录已存在/不可写/模板缺失）返回空。
    /// outSpawnGuid 非空时回写种子资产 guid（blank 专属；模板分支不写）。
    static std::string Create(const ProjectDesc& d, uint64_t* outSpawnGuid = nullptr);

    /// Game/ 脚本工程内容（csproj + GameMain + 示例脚本；独立出来供测试断言）
    static bool WriteGameProject(const ProjectDesc& d, uint64_t spawnGuid);

    /// 编译命令拼串（批⑭ #34 单源——BuildGameProject 消费，纯函数可单测）：
    /// POSIX 双引号内转义 `\ " $ `` 四件（sh 在 "..." 内仍展开 $( )/反引号 = 命令
    /// 注入面）；Windows（cmd /c）无字符级转义口，含 `"`/`%` 的路径拒收。
    /// 含换行的路径两平台一律拒。返回空串 = 拒收（红字已发）。
    static std::string BuildDotnetCommand(const std::string& csprojAbs,
                                          const std::string& outDir);

    /// dotnet build 包装（热重载/向导共用）：编译 <csproj> → 输出目录 outDir。
    /// 返回 0 = 成功；非 0 = 退出码（-1 = 启动 dotnet 失败/路径含 cmd 元字符拒收）。
    /// outOutput 非空时回捕合并 stdout/stderr（M4.6 §5-6 编译错误解析原料）。
    static int BuildGameProject(const std::string& csprojAbs, const std::string& outDir,
                                double* outSeconds = nullptr,
                                std::string* outOutput = nullptr);

    /// 从 dotnet build 输出提取错误行（M4.6 §5-6；纯函数可单测）：
    /// `path/file.cs(l,c): error CSxxxx: message [csproj]` → 去 csproj 尾巴，原行返回。
    static std::vector<std::string> ExtractCompileErrors(const std::string& dotnetOutput);

    /// 新建行为脚本（M4.6 §5-4）：模板 .cs 落 gameDir/<类名>.cs（已存在 = false），
    /// GameMain.cs 注册行**尾插**（最后一个 Register< 之后——typeId = 注册序的
    /// 跨帧稳定契约；review 2026-11-02 F14 与 Inspector 新流 CreateNewScript
    /// 收敛同语义）。knownTypeNames = 已注册类型短名表（菜单通道传
    /// ScriptTypeNames()——短名撞车拒建；缺省空表 = 跳过该判）。
    /// 锚点缺失 = 告警手注册，文件仍建。
    static bool AddBehaviourScript(
        const std::string& gameDirAbs, const std::string& className,
        const std::vector<std::string>& knownTypeNames = {});

    /// 旧布局迁移（2026-10-14 布局归一）：顶层 Game/ 脚本工程 → Assets/Scripts/。
    /// 前提 = Game/ 内有 .csproj 且 Assets/Scripts 不存在（并存 = 告警交手动合并）；
    /// 迁移前清 obj/bin（restore 产物含旧绝对路径，迁后必失配）。返回 true = 已迁移。
    static bool MigrateLegacyGameDir(const std::string& projectRoot);
};

} // namespace lemon::editor
