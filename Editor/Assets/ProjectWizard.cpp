// Lemon 编辑器 — 项目向导实现（blank 模板；06 §1/§7）
// stb_image_write 只经 Tooling/StbImpl.cpp 的唯一定义 TU（隔离纪律同 AssetGpuCache）。
#include "Assets/ProjectWizard.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <unordered_set>
#include <sstream>

#include "stb_image_write.h"

#include "Assets/AssetDatabase.h"
#include "Assets/ProjectFile.h" // M13 批③：模板 viewport 携带（ADR-028 D8）
#include "Components/CoreComponents.h"
#include "Core/Guid.h"
#include "Core/Log.h"
#include "ECS/Scene.h"
#include "Scripting/ScriptBox.h"
#include "Serialization/SceneArchive.h"
#include <nlohmann/json.hpp>

namespace lemon::editor {
namespace fs = std::filesystem;
using ecs::SceneArchive;

namespace {

// M10 批③（ADR-023 D7）：UiKit 组件库安装（blank 分支勾选消费）。源根 =
// LEMON_TEMPLATE_DIR/Shared/UiKit（rcss+五 rml+meta 于顶层，控制器于 Scripts/）——
// 逐文件拷入项目（rcss/rml → Assets/UI/，控制器 .cs → Assets/Scripts/，.meta 随行
// = guid 稳定引用锚）。kit 缺失 = 告警不阻断（项目照常创建，UI 组件留手装）。
// 零引擎改动语义：控制器只消费 Lemon.SDK 面（与用户脚本同层编译）。
void InstallUiKit(const fs::path& root) {
    std::error_code ec;
    const fs::path kit =
        fs::path(LEMON_TEMPLATE_DIR) / "Shared" / "UiKit";
    if (!fs::is_directory(kit, ec)) {
        LEMON_WARN("UiKit 组件库缺失（%s）——项目照常创建（组件留手装）",
                   kit.string().c_str());
        return;
    }
    fs::create_directories(root / "Assets" / "UI", ec);
    fs::create_directories(root / "Assets" / "Scripts", ec);
    int copied = 0;
    for (auto it = fs::directory_iterator(kit, ec); it != fs::directory_iterator();
         it.increment(ec)) {
        if (ec || !it->is_regular_file(ec)) continue;
        fs::copy(it->path(), root / "Assets" / "UI" / it->path().filename(),
                 fs::copy_options::overwrite_existing, ec);
        if (ec) {
            LEMON_WARN("UiKit 拷贝失败：%s（%s）", it->path().filename().string().c_str(),
                       ec.message().c_str());
            continue;
        }
        ++copied;
    }
    const fs::path scripts = kit / "Scripts";
    for (auto it = fs::directory_iterator(scripts, ec); it != fs::directory_iterator();
         it.increment(ec)) {
        if (ec || !it->is_regular_file(ec)) continue;
        fs::copy(it->path(), root / "Assets" / "Scripts" / it->path().filename(),
                 fs::copy_options::overwrite_existing, ec);
        if (ec) {
            LEMON_WARN("UiKit 控制器拷贝失败：%s（%s）",
                       it->path().filename().string().c_str(), ec.message().c_str());
            continue;
        }
        ++copied;
    }
    // M10 批④（ADR-023 D6）：kit locale 表随装（Assets/tables/locale.tab——kit
    // 文档 {{tr:kit.*}} 的数据源；小写 = vs 既有 tracked 约定；缺表 = token 原样
    // 保留，此处随 kit 保证零表态不出现）
    const fs::path tables = kit / "Tables";
    if (fs::is_directory(tables, ec)) {
        fs::create_directories(root / "Assets" / "tables", ec);
        for (auto it = fs::directory_iterator(tables, ec); it != fs::directory_iterator();
             it.increment(ec)) {
            if (ec || !it->is_regular_file(ec)) continue;
            fs::copy(it->path(), root / "Assets" / "tables" / it->path().filename(),
                     fs::copy_options::overwrite_existing, ec);
            if (ec) {
                LEMON_WARN("UiKit locale 表拷贝失败：%s（%s）",
                           it->path().filename().string().c_str(), ec.message().c_str());
                continue;
            }
            ++copied;
        }
    }
    LEMON_LOG("UiKit 组件库已安装：%d 文件（Assets/UI + Assets/Scripts + Assets/tables）",
              copied);
}

// Main.scene 种子实体（M10 批③）：UiKit = Meta+Transform2D+ScriptBox 三槽
// （Menu/Pause/Hud——零手写闭环的最小挂载面；Dialog/Items 按需在 Inspector 手挂）。
// scriptGuid=0（模板 GameFlow 同款——className 是持久键，.meta 挂链由首扫自动补）。
void AddUiKitSeedEntity(ecs::Scene& scene) {
    auto e = scene.Create();
    scene.Emplace<ecs::Transform2D>(e);
    ecs::Meta& m = scene.Emplace<ecs::Meta>(e);
    m.guid = GenerateGuid();
    ecs::CopyTag24(m.tag, "UiKit");
    auto& sb = scene.Emplace<scripting::ScriptBox>(e);
    scripting::AppendSlot(sb, 0, "UiKitMenu");
    scripting::AppendSlot(sb, 0, "UiKitPause");
    scripting::AppendSlot(sb, 0, "UiKitHud");
}

// Game/*.csproj 的 Lemon.SDK HintPath 重锚（M5 批④ 模板分支）：正则不动，
// 逐 .csproj 找 <HintPath>...</HintPath>（Lemon.SDK.dll 结尾）整行替换。
// 无 csproj/无锚点 = 告警一次不阻断（模板仍可手改）。
void ReanchorSdkHintPath(const fs::path& gameDir, const std::string& sdkDir) {
    std::error_code ec;
    if (!fs::is_directory(gameDir, ec)) return;
    const std::string want = "<HintPath>" + (fs::path(sdkDir) / "Lemon.SDK.dll").generic_string() +
                             "</HintPath>";
    for (auto it = fs::directory_iterator(gameDir, ec); it != fs::directory_iterator();
         it.increment(ec)) {
        if (ec || !it->is_regular_file(ec) || it->path().extension() != ".csproj") continue;
        const fs::path csproj = it->path();
        std::ifstream in(csproj, std::ios::binary);
        std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        const size_t at = src.find("<HintPath>");
        if (at == std::string::npos) continue;
        const size_t end = src.find("</HintPath>", at);
        if (end == std::string::npos) continue;
        const size_t after = end + std::strlen("</HintPath>");
        if (src.compare(at, after - at, want) != 0) {
            src.replace(at, after - at, want);
            std::ofstream out(csproj, std::ios::trunc);
            out << src;
            LEMON_LOG("模板 csproj SDK 已重锚：%s", csproj.filename().string().c_str());
        }
        return; // 单脚本工程：首个 csproj 即工程文件（已锚定 = 本机生成路径一致）
    }
    LEMON_WARN("模板 Game/ 无 .csproj 或无 HintPath 锚点（SDK 引用需手改）");
}

} // namespace

/// 项目名 = 单段目录名（2026-09-24 审查 F-02）：拒绝绝对路径、路径分隔符与
/// "."/".." 逃逸段——名字直接拼进父目录，"../x" 会使创建根越出父目录。
/// review 2026-10-02 #32：名字还拼进 popen 双引号命令串（POSIX sh 在 "..."
/// 内仍展开 $(...) 与反引号 = 命令注入）与手写 project.lemon JSON——改白名单：
/// 放行 ASCII 字母数字/-/_/./空格 + 全部 ≥0x80 字节（中文项目名不受限），
/// 其余 ASCII 一律拒（shell/JSON 元字符恰好全在 ASCII）。
bool IsValidProjectName(const std::string& n) {
    if (n.empty() || n.size() > 63) return false;
    if (n == "." || n == "..") return false;
    for (char c : n) {
        const unsigned char u = (unsigned char)c;
        if (u >= 0x80) continue; // UTF-8 多字节（中文等项目名）
        if (std::isalnum(u) || c == '-' || c == '_' || c == '.' || c == ' ') continue;
        return false;
    }
    return fs::path(n).parent_path().empty();
}

std::string ProjectWizard::Create(const ProjectDesc& d, uint64_t* outSpawnGuid) {
    if (d.name.empty() || d.parentDir.empty()) return {};
    if (!IsValidProjectName(d.name)) {
        LEMON_WARN("新建项目失败：项目名只允许字母数字/中文/-/_/./空格（名字会拼进"
                   "编译命令与 project.lemon，shell/JSON 元字符一律拒绝）：%s",
                   d.name.c_str());
        return {};
    }
    std::error_code ec;
    // 父目录绝对化（手敲 ./x 等相对路径）：返回 root 与全链路径保持绝对——
    // LoadFromAssemblyPath 只收绝对路径（M4.6 实测闪退根因之一）
    fs::path root = fs::absolute(d.parentDir, ec) / d.name;
    if (fs::exists(root, ec)) {
        LEMON_WARN("新建项目失败：目录已存在 %s", root.string().c_str());
        return {};
    }

    // ---- M5 批④：vs-survivor 模板分支（06 §1 "选模板 → 复制模板"流程）----
    // 拷贝整棵模板项目（资产 .meta 随行 = GUID/切片稳定）→ 重写 project.lemon
    // （新项目 GUID = 存档隔离键；模板资产 GUID 不重生成——引用锚点）→ 重锚
    // Game/*.csproj HintPath（创建期固化，blank 同款纪律）。
    const bool isTemplate = d.templateName != "blank" && !d.templateName.empty();
    if (isTemplate) {
        fs::path src = d.templateDir.empty() ? fs::path("Templates") / d.templateName
                                             : fs::path(d.templateDir);
        if (src.is_relative()) src = fs::absolute(src, ec);
        if (!fs::is_directory(src / "Assets") || !fs::is_regular_file(src / "project.lemon")) {
            LEMON_WARN("模板缺失或不完整：%s", src.string().c_str());
            return {};
        }
        fs::create_directories(root.parent_path(), ec); // 中间目录（父目录可能未建）
        fs::copy(src, root, fs::copy_options::recursive, ec);
        if (ec) {
            LEMON_WARN("模板拷贝失败：%s", ec.message().c_str());
            fs::remove_all(root, ec);
            return {};
        }
        // project.lemon 重写：名字/引擎版本/新项目 GUID（模板占位档替换）。
        // entryScene 随行（M7a 批⓪，ADR-016 M8/D6）：重写只换 name/engineVersion/
        // guid 三项，模板声明的入口场景必须带到新项目——丢了 = 运行时入口回退链
        // 裸奔（多场景模板直接踩多场景缺字段红字）。
        std::string tplEntryScene;
        renderer::ViewportSettings tplViewport;
        {
            std::ifstream tf(src / "project.lemon", std::ios::binary);
            std::string ttext((std::istreambuf_iterator<char>(tf)),
                              std::istreambuf_iterator<char>());
            try {
                const nlohmann::json tj = nlohmann::json::parse(ttext);
                if (tj.contains("entryScene") && tj.at("entryScene").is_string())
                    tplEntryScene = tj.at("entryScene").get<std::string>();
            } catch (const std::exception&) {
            }
            // M13 批③（ADR-028 D8）：viewport 与 entryScene 同列携带；合法块才带
            //（ParseProjectFile 已含 64–16384 / stretch 三档校验，非法 = 整块回落）
            tplViewport = assets::ParseProjectFile(ttext).viewport;
        }
        const uint64_t projectGuid = GenerateGuid();
        {
            std::ofstream f(root / "project.lemon", std::ios::trunc);
            f << "{\n  \"schemaVersion\": 1,\n  \"name\": \"" << d.name << "\",\n"
              << "  \"engineVersion\": \"" << d.engineVersion << "\",\n"
              << "  \"guid\": \"" << AssetDatabase::GuidToHex(projectGuid) << "\"";
            if (!tplEntryScene.empty())
                f << ",\n  \"entryScene\": \"" << tplEntryScene << "\"";
            if (tplViewport.hasViewport) {
                const char* mode =
                    tplViewport.stretch == renderer::StretchMode::Expand  ? "expand"
                    : tplViewport.stretch == renderer::StretchMode::Fill ? "fill"
                                                                         : "keep";
                f << ",\n  \"viewport\": { \"width\": " << tplViewport.width
                  << ", \"height\": " << tplViewport.height << ", \"stretch\": \"" << mode
                  << "\" }";
            }
            f << "\n}\n";
        }
        // Game/*.csproj HintPath 重锚（找到 Reference Include="Lemon.SDK" 段替换）
        if (!d.sdkDir.empty()) ReanchorSdkHintPath(root / "Assets" / "Scripts", d.sdkDir);
        LEMON_LOG("项目已创建（%s 模板）：%s（project guid %016llx）",
                  d.templateName.c_str(), root.string().c_str(),
                  (unsigned long long)projectGuid);
        return root.string();
    }

    // 目录骨架（06 §1）。T3b-9：Assets/anims、Assets/sprites = 推荐分类落点
    //（约定不强制——用户可自由重组/删除；guid 随 .meta 走，引用不受目录影响）
    for (const char* dir : {"Assets", "Assets/anims", "Assets/sprites", "Assets/Scripts",
                            "Scenes", "Prefabs", "Data", ".lemon/editor", "Builds"})
        fs::create_directories(root / dir, ec);

    // project.lemon：引擎版本锚点（06 §1：启动校验/迁移提示的依据）。
    // entryScene（M7a 批⓪ D6）：blank 项目唯一场景就是下方创建的 Scenes/Main.scene
    // ——显式声明（而非靠"唯一 .scene"回退链），新项目从第一天就带上入口字段。
    // viewport（M13 批③ D8）：blank 从第一天写入默认设计分辨率 1280×720 keep
    //（16:9 = 旧行为同值；手改 project.lemon 可换宽高/适配模式，D9 无设置 UI）。
    const uint64_t projectGuid = GenerateGuid();
    {
        std::ofstream f(root / "project.lemon", std::ios::trunc);
        f << "{\n  \"schemaVersion\": 1,\n  \"name\": \"" << d.name << "\",\n"
          << "  \"engineVersion\": \"" << d.engineVersion << "\",\n"
          << "  \"guid\": \"" << AssetDatabase::GuidToHex(projectGuid) << "\",\n"
          << "  \"entryScene\": \"Scenes/Main.scene\",\n"
          << "  \"viewport\": { \"width\": 1280, \"height\": 720, \"stretch\": \"keep\" }\n}\n";
    }
    // 项目 .gitignore（bin/obj = dotnet 噪声；.lemon/Builds = 状态与出包）
    {
        std::ofstream f(root / ".gitignore", std::ios::trunc);
        f << "bin/\nobj/\n.lemon/\nBuilds/\n.DS_Store\n";
    }

    // 种子资产：Assets/spawn.png（32×32 柠檬黄圆形 + 深色描边）+ 固定 guid .meta
    const uint64_t spawnGuid = GenerateGuid();
    {
        std::vector<uint8_t> px(32 * 32 * 4);
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x) {
                const float dx = x - 15.5f, dy = y - 15.5f;
                const float r = dx * dx + dy * dy;
                uint8_t* q = &px[((size_t)y * 32 + x) * 4];
                if (r > 15.0f * 15.0f) {
                    q[0] = 0; q[1] = 0; q[2] = 0; q[3] = 0; // 圆外透明
                } else if (r > 13.0f * 13.0f) {
                    q[0] = 90; q[1] = 74; q[2] = 12; q[3] = 255; // 描边
                } else {
                    q[0] = 250; q[1] = 212; q[2] = 30; q[3] = 255; // 柠檬黄
                }
            }
        stbi_write_png((root / "Assets" / "spawn.png").string().c_str(), 32, 32, 4, px.data(),
                       32 * 4);
        std::ofstream m(root / "Assets" / "spawn.png.meta", std::ios::trunc);
        m << "{\n  \"guid\": \"" << AssetDatabase::GuidToHex(spawnGuid)
          << "\",\n  \"type\": \"sprite\",\n  \"hash\": 0,\n  \"importedAt\": 0\n}\n";
    }

    if (!WriteGameProject(d, spawnGuid)) return {};
    if (d.uikit) InstallUiKit(root); // M10 批③：勾选 = 拷 kit +（WriteGameProject 内）注册

    // Scenes/Main.scene：空场景起步（EditorContext::OpenScene 同一解码器）。
    // M10 批③：勾选 UiKit 时预置种子实体（挂 Menu/Pause/Hud 三控制器——
    // 零手写闭环的挂载面；场景实体 guid 生成期固定）
    {
        ecs::Scene scene("Main");
        if (d.uikit) AddUiKitSeedEntity(scene);
        std::ofstream f(root / "Scenes" / "Main.scene", std::ios::trunc);
        f << SceneArchive::Save(scene);
    }
    if (outSpawnGuid) *outSpawnGuid = spawnGuid;
    LEMON_LOG("项目已创建（blank 模板）：%s（spawn guid %016llx）", root.string().c_str(),
              (unsigned long long)spawnGuid);
    return root.string();
}

bool ProjectWizard::WriteGameProject(const ProjectDesc& d, uint64_t spawnGuid) {
    if (d.sdkDir.empty()) return false;
    fs::path game = fs::path(d.parentDir) / d.name / "Assets" / "Scripts";
    // HintPath 绝对锚定（创建期固化；06 §1 安装模型 M5 随安装器迁相对锚）
    fs::path sdk(d.sdkDir);
    {
        std::ofstream f(game / (d.name + ".csproj"), std::ios::trunc);
        f << "<Project Sdk=\"Microsoft.NET.Sdk\">\n"
          << "  <!-- Lemon blank 模板脚本工程：引用随引擎分发的 Lemon.SDK -->\n"
          << "  <PropertyGroup>\n"
          << "    <TargetFramework>net10.0</TargetFramework>\n"
          << "    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>\n"
          << "    <Nullable>enable</Nullable>\n"
          << "    <AssemblyName>" << d.name << "</AssemblyName>\n"
          << "    <RootNamespace>" << d.name << "</RootNamespace>\n"
          << "    <GenerateRuntimeConfigurationFiles>false</GenerateRuntimeConfigurationFiles>\n"
          << "  </PropertyGroup>\n"
          << "  <ItemGroup>\n"
          << "    <Reference Include=\"Lemon.SDK\">\n"
          << "      <HintPath>" << (sdk / "Lemon.SDK.dll").generic_string() << "</HintPath>\n"
          << "    </Reference>\n"
          << "  </ItemGroup>\n"
          << "</Project>\n";
    }
    {
        std::ofstream f(game / "GameMain.cs", std::ios::trunc);
        f << "using Lemon;\n\n"
          << "public static class GameMain\n"
          << "{\n"
          << "    public static void Configure()\n"
          << "    {\n"
          << "        Lemon.Behaviours.Register<InputMoverBehaviour>();\n"
          << "        Lemon.Behaviours.Register<SpawnerBehaviour>();\n";
        // M10 批③：UiKit 控制器注册（勾选安装时随 kit 控制器 .cs 同批落位）——
        // 尾插语义 = typeId 注册序稳定契约（AddBehaviourScript 同款；用户后建
        // 脚本继续尾插在 kit 行之后，序不漂移）
        if (d.uikit) {
            f << "        Lemon.Behaviours.Register<UiKitMenu>();\n"
              << "        Lemon.Behaviours.Register<UiKitPause>();\n"
              << "        Lemon.Behaviours.Register<UiKitHud>();\n"
              << "        Lemon.Behaviours.Register<UiKitDialog>();\n"
              << "        Lemon.Behaviours.Register<UiKitItems>();\n";
        }
        f << "    }\n"
          << "}\n";
    }
    {
        std::ofstream f(game / "InputMoverBehaviour.cs", std::ios::trunc);
        f << "using Lemon;\n\n"
          << "/// <summary>方向键/WASD 移动（GameView 聚焦时输入进游戏）。</summary>\n"
          << "public sealed class InputMoverBehaviour : LemonBehaviour\n"
          << "{\n"
          << "    public const float Speed = 240f;\n\n"
          << "    protected override void Update()\n"
          << "    {\n"
          << "        var t = gameObject.GetComponent<Lemon.Interop.Transform2D>();\n"
          << "        t.Pos = t.Pos + Lemon.Input.Axis * (Speed / 60f);\n"
          << "        gameObject.SetComponent(t);\n"
          << "    }\n"
          << "}\n";
    }
    {
        std::ofstream f(game / "SpawnerBehaviour.cs", std::ios::trunc);
        f << "using Lemon;\n\n"
          << "/// <summary>在自身位置周期刷怪（spawn.png 种子资产；StateBag 热重载示例）。</summary>\n"
          << "public sealed class SpawnerBehaviour : LemonBehaviour\n"
          << "{\n"
          << "    private const string kSpriteGuid = \"" << AssetDatabase::GuidToHex(spawnGuid)
          << "\";\n"
          << "    private int _tick;\n"
          << "    private uint _spriteId;\n\n"
          << "    protected override void Start()\n"
          << "        => _spriteId = Lemon.Assets.SpriteOf(kSpriteGuid);\n\n"
          << "    protected override void Update()\n"
          << "    {\n"
          << "        if (++_tick < 5 || _tick > 40) return;\n"
          << "        var t = gameObject.GetComponent<Lemon.Interop.Transform2D>();\n"
          << "        Lemon.Instantiate.Spawn(_spriteId,\n"
          << "            new Lemon.Vec2(t.Pos.X + 40 + _tick * 2, t.Pos.Y - 20));\n"
          << "    }\n\n"
          << "    protected override void OnHotReloadOut(StateBag bag)\n"
          << "    {\n"
          << "        bag.Set(\"tick\", _tick);\n"
          << "        bag.Set(\"spriteId\", _spriteId);\n"
          << "    }\n\n"
          << "    protected override void OnHotReloadIn(StateBag bag)\n"
          << "    {\n"
          << "        if (bag.TryGet(\"tick\", out int t)) _tick = t;\n"
          << "        if (bag.TryGet(\"spriteId\", out uint s)) _spriteId = s;\n"
          << "    }\n"
          << "}\n";
    }
    return true;
}

std::string ProjectWizard::BuildDotnetCommand(const std::string& csprojAbs,
                                              const std::string& outDir) {
    // 批⑭ #34（review 2026-11-03）：BuildGameProject 原把未转义路径直接拼进
    // popen 双引号命令串——项目名有白名单（IsValidProjectName），但父目录/派生
    // 路径零校验，`"`/`$`/反引号可击穿双引号 = 命令注入或编译命令静默失败。
    // 本函数 = 拼串唯一入口：
    //   * POSIX：sh 双引号内的展开面只有 `\ " $ ``（; & | 等在 "..." 内是字面量）
    //     → 逐字符反斜杠转义；
    //   * Windows：_popen 走 cmd /c，双引号内仍有 `"` 翻转引用态与 %VAR% 展开、
    //     且无字符级转义口 → 含 `"`/`%` 拒收（红字，红字发在 BuildGameProject）；
    //   * 换行两平台一律拒（路径含换行即非正常输入）。
    // 根治 = 进程抽象（POSIX posix_spawn/execvp 走 argv 不经 shell / Windows
    // CreateProcessW，本文件下方既有计划注释），落地后本函数与 popen 分支整体退役。
    for (const std::string* p : {&csprojAbs, &outDir}) {
        if (p->find_first_of("\r\n") != std::string::npos) return {};
#if defined(_MSC_VER)
        if (p->find_first_of("\"%") != std::string::npos) return {};
#endif
    }
    const auto shEscape = [](const std::string& s) {
        std::string o;
        o.reserve(s.size() + 8);
        for (char c : s) {
            if (c == '\\' || c == '"' || c == '$' || c == '`') o += '\\';
            o += c;
        }
        return o;
    };
#if defined(_MSC_VER)
    const std::string& qCsproj = csprojAbs; // 已过拒收门
    const std::string& qOutDir = outDir;
#else
    const std::string qCsproj = shEscape(csprojAbs);
    const std::string qOutDir = shEscape(outDir);
#endif
    return "dotnet build \"" + qCsproj + "\" -c Release --nologo -v q -o \"" + qOutDir +
           "\" 2>&1";
}

int ProjectWizard::BuildGameProject(const std::string& csprojAbs, const std::string& outDir,
                                    double* outSeconds, std::string* outOutput) {
    const auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    fs::create_directories(outDir, ec);
    // 外置 dotnet CLI（04 §6：M4 用外置；内嵌 Roslyn 后置）。M4.6 起捕获合并输出
    // （编译错误行是 Console 解析原料；-v q 只剩错误/警告，量小）。
    // 批⑭ #34：拼串走 BuildDotnetCommand 单源（元字符转义/拒收）。
    // Windows 阻断项④（07 §3.6）过渡口径：MSVC CRT 的 _popen 编译等价（cmd.exe 同样
    // 支持 "..." 引用与 2>&1 重定向）。中文路径的 codepage 行为归 Windows 真机首调
    // 验证；根治 = posix_spawn/CreateProcessW 进程抽象（M8.5 批⑭ 登记，落地后
    // BuildDotnetCommand 与本 popen 分支整体退役——argv 直传不经 shell，注入面归零）
    const std::string cmd = BuildDotnetCommand(csprojAbs, outDir);
    if (cmd.empty()) {
        LEMON_ERROR("脚本工程编译拒绝：路径含 shell 元字符（POSIX 已转义面之外或 cmd "
                    "无转义口，见 BuildDotnetCommand 注释）——csproj=%s outDir=%s",
                    csprojAbs.c_str(), outDir.c_str());
        if (outSeconds)
            *outSeconds = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - t0)
                              .count();
        return -1;
    }
#if defined(_MSC_VER)
    #define LEMON_POPEN _popen
    #define LEMON_PCLOSE _pclose
#else
    #define LEMON_POPEN popen
    #define LEMON_PCLOSE pclose
#endif
    int rc = -1;
    if (FILE* pipe = LEMON_POPEN(cmd.c_str(), "r")) {
        std::string out;
        char buf[4096];
        size_t n = 0;
        while ((n = fread(buf, 1, sizeof(buf), pipe)) > 0) {
            if (out.size() < 64 * 1024) out.append(buf, n); // 上限保护（错误洪泛不进环）
        }
        const int status = LEMON_PCLOSE(pipe);
        rc = status >= 0 ? status : -1;
        if (outOutput) *outOutput = std::move(out);
    }
#if defined(_MSC_VER)
    #undef LEMON_POPEN
    #undef LEMON_PCLOSE
#endif
    if (outSeconds)
        *outSeconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                                t0)
                          .count();
    return rc == 0 ? 0 : (rc == -1 ? -1 : 1);
}

std::vector<std::string> ProjectWizard::ExtractCompileErrors(const std::string& dotnetOutput) {
    // dotnet/MSBuild 错误行形如：
    //   /abs/path/Game/A.cs(13,31): error CS1002: ; expected [/abs/path/Game/x.csproj]
    // 提取含 ": error CS" 的行、去 " [....csproj]" 尾巴；上限 50 行（Console 环容量考虑）
    std::vector<std::string> out;
    size_t at = 0;
    while (out.size() < 50) {
        const size_t eol = dotnetOutput.find('\n', at);
        std::string line = dotnetOutput.substr(
            at, (eol == std::string::npos ? dotnetOutput.size() : eol) - at);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.find(": error CS") != std::string::npos) {
            if (const size_t br = line.rfind(" ["); br != std::string::npos &&
                                                  line.back() == ']' &&
                                                  line.find(".csproj]", br) != std::string::npos)
                line.resize(br);
            // dotnet 失败时把每条错误打两遍（编译段 + 失败摘要段）——同文去重，
            // 否则 Console 红字整段翻倍（2026-09-22 测试报告观察 3 实测定位）
            if (std::find(out.begin(), out.end(), line) == out.end())
                out.push_back(std::move(line));
        }
        if (eol == std::string::npos) break;
        at = eol + 1;
    }
    return out;
}

bool IsCSharpKeyword(std::string_view name) {
    static const std::unordered_set<std::string_view> kKeywords = {
        // 保留字
        "abstract", "as", "base", "bool", "break", "byte", "case", "catch", "char",
        "checked", "class", "const", "continue", "decimal", "default", "delegate",
        "do", "double", "else", "enum", "event", "explicit", "extern", "false",
        "finally", "fixed", "float", "for", "foreach", "goto", "if", "implicit",
        "in", "int", "interface", "internal", "is", "lock", "long", "namespace",
        "new", "null", "object", "operator", "out", "override", "params",
        "private", "protected", "public", "readonly", "ref", "return", "sbyte",
        "sealed", "short", "sizeof", "stackalloc", "static", "string", "struct",
        "switch", "this", "throw", "true", "try", "typeof", "uint", "ulong",
        "unchecked", "unsafe", "ushort", "using", "virtual", "void", "volatile",
        "while",
        // 上下文关键字（类名位置合法但必致混淆，fail-safe 一并拒）
        "async", "await", "and", "dynamic", "file", "get", "global", "init",
        "nint", "nuint", "not", "or", "partial", "record", "required", "scoped",
        "set", "value", "var", "when", "where", "with", "yield",
    };
    return kKeywords.count(name) != 0;
}

bool ProjectWizard::AddBehaviourScript(const std::string& gameDirAbs,
                                       const std::string& className,
                                       const std::vector<std::string>& knownTypeNames) {
    // 类名 = C# 标识符（首字符字母/下划线；限长防 tag 类缓冲溢出类问题）
    if (className.empty() || className.size() > 48) return false;
    if (!std::isalpha((unsigned char)className[0]) && className[0] != '_') return false;
    for (char c : className)
        if (!std::isalnum((unsigned char)c) && c != '_') return false;
    // review 2026-11-02 F29：C# 关键字拒（否则模板炸编译 → 伪装挂载超时）
    if (IsCSharpKeyword(className)) {
        LEMON_WARN("新建脚本失败：类名 %s 是 C# 关键字", className.c_str());
        return false;
    }
    // review 2026-11-02 F14：短名查重（注册表身份 = 类型短名——不同命名空间
    // 同名短名同样歧义；Inspector 新流同款判。菜单旧通道缺此判时可造
    // 「脚本建了、编译过了、挂不上且仅一行 error」的困惑路径）
    for (const std::string& n : knownTypeNames)
        if (n == className) {
            LEMON_WARN("新建脚本失败：已存在同名类型 %s（含跨命名空间短名）",
                       className.c_str());
            return false;
        }

    fs::path game(gameDirAbs);
    std::error_code ec;
    const fs::path cs = game / (className + ".cs");
    if (fs::exists(cs, ec)) {
        LEMON_WARN("新建脚本失败：已存在 %s", cs.string().c_str());
        return false;
    }
    {
        std::ofstream f(cs, std::ios::trunc);
        f << "using Lemon;\n\n"
          << "/// <summary>编辑器新建脚本（M4.6 模板）。</summary>\n"
          << "public sealed class " << className << " : LemonBehaviour\n"
          << "{\n"
          << "    protected override void Start() { }\n\n"
          << "    protected override void Update() { }\n"
          << "}\n";
        f.close();
        if (!f) { // review F29：模板写失败点名文件（否则伪装挂载超时）
            LEMON_ERROR("新建脚本失败：无法写入 %s", cs.string().c_str());
            return false;
        }
    }
    // 注册行（类型可挂的前提）。review 2026-11-02 F14：尾插（最后一个
    // Register< 行之后）——typeId = 注册序（跨帧稳定契约），前插会平移既有
    // typeId（Inspector 新流 CreateNewScript 同款尾插语义，两通道行为收敛）。
    // 无锚点（用户改过 GameMain）= 告警手注册。
    const fs::path main = game / "GameMain.cs";
    std::ifstream in(main, std::ios::binary);
    std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string regLine = "Lemon.Behaviours.Register<" + className + ">();";
    if (src.find(regLine) == std::string::npos) {
        const size_t last = src.rfind("Behaviours.Register<");
        if (last != std::string::npos) {
            const size_t lineStart = src.rfind('\n', last) + 1;
            const size_t lineEnd = src.find('\n', last);
            const size_t nb = src.find_first_not_of(" \t", lineStart);
            const std::string indent =
                nb == std::string::npos ? std::string(8, ' ')
                                        : src.substr(lineStart, nb - lineStart);
            if (lineEnd == std::string::npos) src += "\n" + indent + regLine + "\n";
            else src.insert(lineEnd + 1, indent + regLine + "\n");
            std::ofstream out(main, std::ios::trunc);
            out << src;
            out.close();
            if (!out) { // review F29：写回失败点名 GameMain.cs（否则伪装挂载超时）
                LEMON_ERROR("GameMain.cs 写回失败——%s 未落盘，请手动注册（磁盘满/权限）",
                            regLine.c_str());
                return false;
            }
            return true;
        }
        LEMON_WARN("脚本已建但未能自动注册（GameMain.cs 无注册锚点，请手加 %s）",
                   regLine.c_str());
    }
    return true;
}

bool ProjectWizard::MigrateLegacyGameDir(const std::string& projectRoot) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path legacy = fs::path(projectRoot) / "Game";
    if (!fs::is_directory(legacy, ec)) return false;
    // 有 .csproj 才认脚本工程；散目录（用户手建同名文件夹）不动，交人裁决
    bool hasCsproj = false;
    for (auto it = fs::directory_iterator(legacy, ec); it != fs::directory_iterator();
         it.increment(ec)) {
        if (ec) break;
        if (it->is_regular_file(ec) && it->path().extension() == ".csproj") {
            hasCsproj = true;
            break;
        }
    }
    if (!hasCsproj) {
        LEMON_WARN("发现顶层 Game/ 但无 .csproj（非脚本工程），不自动迁移：%s",
                   legacy.string().c_str());
        return false;
    }
    const fs::path dst = fs::path(projectRoot) / "Assets" / "Scripts";
    if (fs::exists(dst, ec)) {
        LEMON_WARN("迁移跳过：Assets/Scripts 已存在（与顶层 Game/ 并存，请手动合并）：%s",
                   dst.string().c_str());
        return false;
    }
    // obj/bin 是 restore 产物，内含旧绝对路径——迁移后必失配 → 先清（build 重生成）
    for (const char* d : {"obj", "bin"}) {
        std::error_code ecr;
        fs::remove_all(legacy / d, ecr);
    }
    fs::create_directories(dst.parent_path(), ec);
    fs::rename(legacy, dst, ec);
    if (ec) {
        LEMON_WARN("Game/ → Assets/Scripts 迁移失败（%s）——脚本工程保持原位",
                   ec.message().c_str());
        return false;
    }
    LEMON_LOG("旧布局已迁移：Game/ → Assets/Scripts/（脚本并入资产树；挂载身份按类名"
              "不受影响，.cs 首扫将获 guid/.meta）");
    return true;
}

} // namespace lemon::editor
