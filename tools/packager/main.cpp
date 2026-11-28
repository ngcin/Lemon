// Lemon 引擎 — lemon-packager 目录拷贝式出包 v1（M7a 批⑤；ADR-016 M6/D2/D7）
// 形态：独立工具目标链 lemon-engine（复用 AssetIndex/BakeAudioFile 单源——
// "打包消费层与运行时读取层同源"的行业不变量，D2 拍板纪要）。
//
//   pkg/lemon-game        二进制 + dylib 闭包（@rpath/@loader_path 重锚 + ad-hoc 签名）
//   pkg/libMoltenVK.dylib + MoltenVK_icd.json   ICD 自举（GameEntry 按在场自设
//                          VK_ICD_FILENAMES；library_path 相对清单解析，随包可搬迁）
//   pkg/runtime/          dotnet publish self-contained（合成宿主工程引用 Game.csproj
//                          + Lemon.Entry——类库不能自含 publish，SDK 会拒；宿主产物剪除）
//   pkg/data/             = 项目数据根：直拷（排除 .lemon 生成物）+ .lemon/bin/Game.dll
//                          + .lemon/baked/audio/（现烤）+ .lemon/manifest.pkg.json
//                          （AssetIndex 导出，运行时快路径首查）+ Fonts/（Noto 随包）
//
// CLI：lemon-packager --project <dir> --runtime <engine-build-dir> --out <pkg> [--zip] [--app] [--force]
//   --project  游戏项目根（含 project.lemon 与 Assets/Scripts/Game.csproj；顶层
//              Game/Game.csproj 旧布局兜底，2026-10-14 布局归一）
//   --runtime  引擎构建目录（build/mac——取 Engine/Entry/lemon-game 与 Scripting 托管件）
//   --out      出包根（须不存在或空；--force = 先清）
//   --zip      自检通过后压 <out>.zip（分发层压缩，M7b 批③ ADR-022 D4-A：mac =
//              /usr/bin/zip / win = bsdtar 外呼本机工具，零新依赖；引擎读侧零
//              改动——zip 只是分发容器，解压即还原目录包；内容根 = out 目录名单顶层）
//   --app      自检通过后组装 <净名>.app（mac 分发形态，M7b 批④ ADR-022 D6：
//              Info.plist + MacOS/{lemon-game,data,runtime,ICD} + Frameworks/
//              dylib——GameEntry exe 旁三约束在 Contents/MacOS 内满足，引擎零
//              改动；内签名 ad-hoc（bundle seal 与 MacOS 内 data/ 树不兼容，
//              批④ 实抓——seal/公证归 P2 账号窗口）。win 侧拒收——win 安装面
//              = --nsi）
//   --nsi <pkgRoot>  独立模式（不与装配参数并用）：对已组装的 win 包根生成
//              <pkgRoot>.nsi（NSIS 模板：MUI2 + Program Files/开始菜单/卸载器，
//              名取 <pkgRoot>/data/project.lemon）→ makensis 外呼编译出
//              <pkgRoot>-setup.exe（M7b 批④ ADR-022 D6；跨宿主可跑——mac 机
//              亦可编译 win 安装器，模板机器证载体）。VM 实装 = M7b 批⑤
//   --force    出包根在场时整删重建（zip/app/nsi 目标同理：在场先删再压/重出）
//
// 自检（RESULT pkg-selfcheck 行，回归口径）：依赖闭环 + 关键件在场 +
// 文件清单对账（组装期记账 ⊆ 实走；runtime/ publish 树外零多出）。
// 依赖本机工具：dotnet（win 侧闭包用内置 PE import 解析——dumpbin 要 vcvars
// 环境，用户裸 shell 会哑火，批⑦ 决策 D-7b 弃外呼）；zip/bsdtar（批③）；NSIS
// makensis（批④ --nsi 安装器编译，THIRD_PARTY 构建期工具行）。
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifndef _WIN32
#include <dlfcn.h> // MoltenVK api_version 实装探测（批⑥；mac 分支专用）
#endif

#include "Core/Process.h" // CurrentProcessId（批⑦ win 清账：unistd/getpid POSIX-only）

#if defined(_MSC_VER) // popen 编译面（07 §3.6 阻断项④ ProjectWizard 同款过渡口径）
    #define LEMON_POPEN _popen
    #define LEMON_PCLOSE _pclose
#else
    #define LEMON_POPEN ::popen
    #define LEMON_PCLOSE ::pclose
#endif

#include <nlohmann/json.hpp>

#include "Assets/AssetIndex.h"
#include "Assets/AtlasBake.h"
#include "Assets/FontBake.h" // M7c 批①：字体烘焙（包形态现烤）
#include "Assets/AssetTypes.h"
#include "Assets/ProjectFile.h"
#include "Audio/BakedClip.h"
#include "PeImports.h"

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {

// 与 GameEntry 装配同口径：程序化页白精灵(0)+位图字体(1)之后首个可用号。
// manifest 记账号低于此 = 坏账丢弃（LoadFromManifest 口径），导出前 Open 用同基。
constexpr uint32_t kSpriteIdBase = 2;
// guid 形引用的下界（组件 id/team 等小整数域与 u64 随机 guid 的分界；GameFlow
// 三同步后的 guid 十进制恒为全幅 u64——M7a 前置修复的实测口径）
constexpr uint64_t kGuidLikeFloor = 1ull << 40;
#if !defined(_WIN32)
// .app 双形态 rpath（M7b 批④）：平铺装配期与 @loader_path 一并挂足（一次签名成
// ——批④ 实抓：对 Contents/MacOS 内路径 codesign 会按 bundle 上下文记资源封印，
// 拷入后 verify 报 resources present——exe 外科手术必须在包外做完）。平铺包内
// 不命中（@loader_path 先中），.app 内命中 Contents/Frameworks。
constexpr const char* kAppBundleRpath = "@executable_path/../Frameworks";
#endif

int g_errors = 0;

void Err(const std::string& msg) {
    ++g_errors;
    std::printf("[lemon-packager] ERROR: %s\n", msg.c_str());
}

std::string Quote(const fs::path& p) {
    // cmd.exe 不认单引号（POSIX sh 语义）——win 侧双引号（批⑦）
#if defined(_WIN32)
    return "\"" + p.string() + "\"";
#else
    return "'" + p.string() + "'";
#endif
}

// ---- 子进程（读输出；其余只看退出码）----
struct CmdResult {
    int rc = -1;
    std::string out;
};

CmdResult Run(const std::string& cmd) {
    CmdResult r;
    FILE* f = LEMON_POPEN(cmd.c_str(), "r"); // NOLINT(cert-env33-c) 工具目标
    if (!f) return r;
    char buf[4096];
    while (size_t n = std::fread(buf, 1, sizeof(buf), f)) r.out.append(buf, n);
    r.rc = LEMON_PCLOSE(f);
    return r;
}

bool RunOk(const std::string& cmd, const std::string& what) {
    const CmdResult r = Run(cmd);
    if (r.rc != 0) {
        Err(what + " 失败（rc=" + std::to_string(r.rc) + "）:\n  " + cmd);
        return false;
    }
    return true;
}

// otool -L 依赖清单（跳过首行 = 本体 install name；逐行取 " (" 前的引用串）
// —— mac 闭包专属（win 走 PeImports 内置解析，批⑦ D-7b）
#if !defined(_WIN32)
std::vector<std::string> OtoolDeps(const fs::path& macho) {
    std::vector<std::string> deps;
    const CmdResult r = Run("otool -L " + Quote(macho));
    if (r.rc != 0) {
        Err("otool -L 不可用：" + macho.string());
        return deps;
    }
    bool first = true;
    size_t pos = 0;
    while (pos < r.out.size()) {
        size_t nl = r.out.find('\n', pos);
        if (nl == std::string::npos) nl = r.out.size();
        std::string line = r.out.substr(pos, nl - pos);
        pos = nl + 1;
        // 去缩进
        const size_t nons = line.find_first_not_of(" \t");
        if (nons == std::string::npos) continue;
        line = line.substr(nons);
        if (first) { // 首行 = macho 头（本体 install name）
            first = false;
            continue;
        }
        const size_t cut = line.find(" (");
        if (cut != std::string::npos) deps.push_back(line.substr(0, cut));
    }
    return deps;
}

// otool -l 解析 LC_RPATH 条目（重锚卫生面：链接期残留的构建机路径——JDK rpath
// 会按序遮蔽 @loader_path，freetype 装错源即此故，DYLD_PRINT_LIBRARIES 实抓）
std::vector<std::string> RpathsOf(const fs::path& macho) {
    std::vector<std::string> rpaths;
    const CmdResult r = Run("otool -l " + Quote(macho));
    if (r.rc != 0) return rpaths;
    bool inRpath = false;
    size_t pos = 0;
    while (pos < r.out.size()) {
        size_t nl = r.out.find('\n', pos);
        if (nl == std::string::npos) nl = r.out.size();
        std::string line = r.out.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t nons = line.find_first_not_of(" \t");
        if (nons == std::string::npos) continue;
        line = line.substr(nons);
        if (line.rfind("cmd ", 0) == 0 && line.find("LC_RPATH") != std::string::npos) {
            inRpath = true;
            continue;
        }
        if (inRpath && line.rfind("path ", 0) == 0) {
            const size_t off = line.find(" (offset");
            rpaths.push_back(off != std::string::npos ? line.substr(5, off - 5) : line.substr(5));
            inRpath = false;
        } else if (line.rfind("cmd ", 0) == 0) {
            inRpath = false;
        }
    }
    return rpaths;
}

bool IsSystemDep(const std::string& ref) {
    return ref.rfind("/usr/lib/", 0) == 0 || ref.rfind("/System/", 0) == 0;
}

std::string BaseName(const std::string& ref) {
    const size_t s = ref.find_last_of('/');
    return s == std::string::npos ? ref : ref.substr(s + 1);
}

// @rpath/@loader_path 引用解析（不含 JDK rpath——链接期残留的假路径，批⑤ 实抓
// 的隐式假设；freetype 落 brew 本体）。搜索序：包根（已收件）→ 构建树 exe 目录
// → /usr/local/lib → /usr/local/opt/*/lib（brew 符号链接族）。
fs::path ResolveRpathRef(const std::string& name, const fs::path& pkgRoot,
                         const fs::path& buildEntryDir) {
    std::error_code ec;
    for (const fs::path& dir : {pkgRoot, buildEntryDir, fs::path("/usr/local/lib")}) {
        const fs::path hit = dir / name;
        if (fs::exists(hit, ec)) return hit;
    }
    const fs::path opt = "/usr/local/opt";
    if (fs::is_directory(opt, ec))
        for (auto& e : fs::directory_iterator(opt, ec)) {
            const fs::path hit = e.path() / "lib" / name;
            if (fs::exists(hit, ec)) return hit;
        }
    return {};
}

// 引用串 → 本体路径（绝对 = 原样；@rpath/@loader_path = 搜索序）。
// （批⑤ review ②：原首条件 "/@" 是 '/' 前缀的子集 = 死代码，已清）
fs::path ResolveRef(const std::string& ref, const fs::path& pkgRoot,
                    const fs::path& buildEntryDir) {
    if (!ref.empty() && ref[0] == '/') {
        std::error_code ec;
        return fs::exists(fs::path(ref), ec) ? fs::path(ref) : fs::path();
    }
    const size_t slash = ref.find('/');
    if (slash == std::string::npos) return {};
    const std::string rest = ref.substr(slash + 1); // 剥 @rpath/ 或 @loader_path/
    return ResolveRpathRef(rest, pkgRoot, buildEntryDir);
}
#endif // !_WIN32（otool/重锚助手族）

// ---- 组装记账（清单对账面：自检步消费）----
std::set<std::string> g_written;
void Record(const fs::path& p) { g_written.insert(fs::absolute(p).generic_string()); }

bool CopyFileTo(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    if (!fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec)) {
        Err("拷贝失败：" + src.string() + " -> " + dst.string() + "（" + ec.message() + "）");
        return false;
    }
    Record(dst);
    return true;
}

// 递归拷贝目录（跳过 skipTop 顶层生成物；skipRel = 相对路径排除集——批⑥ sprite
// 源+.meta 不入包，链路全走 LAT1；.meta 其余随文件走）
bool CopyTree(const fs::path& src, const fs::path& dst,
              const std::unordered_set<std::string>& skipTop,
              const std::unordered_set<std::string>& skipRel) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(src, ec); it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (ec) {
            Err("目录遍历失败：" + src.string() + "（" + ec.message() + "）");
            return false;
        }
        const std::string name = it->path().filename().string();
        // 顶层跳过集（.lemon 等生成物）只对第一层生效
        if (it.depth() == 0 && skipTop.count(name)) it.disable_recursion_pending();
        else if (it->is_regular_file(ec)) {
            std::error_code rec;
            const fs::path rel = fs::relative(it->path(), src, rec);
            if (rec) {
                Err("相对路径失败：" + it->path().string() + "（" + rec.message() + "）");
                return false;
            }
            if (!skipRel.count(rel.generic_string()) && !CopyFileTo(it->path(), dst / rel))
                return false;
        }
    }
    return true;
}

// ---- 分发形态层（M7b 批④；ADR-022 D6）——目录包之上的容器，不触装配/自检对账域 ----

// XML 元字符转义（Info.plist 值面单点——项目名含 &<>"' 时 plist 保真）
std::string XMLEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default: out.push_back(c);
        }
    }
    return out;
}

// 文件系统安全净名（.app 目录名 / NSIS 安装目录与注册键段）：保留 [A-Za-z0-9-_]，
// 余字符折叠 '_'，首尾 '_' 剥除，空 = LemonGame。显示名不受限（CFBundleName /
// NSIS Name 走转义/Unicode 原值——中文名只净文件系统落位面）。
std::string SanitizeName(const std::string& name) {
    std::string s;
    for (char c : name) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '-' || c == '_';
        s.push_back(ok ? c : '_');
    }
    const size_t b = s.find_first_not_of('_'), e = s.find_last_not_of('_');
    if (b == std::string::npos) return "LemonGame";
    return s.substr(b, e - b + 1);
}

// NSIS 串字面量转义（Name/快捷键等值面——引号是 NSIS 串定界符）
std::string NsiEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"') out += "$\\\""; // NSIS 转义形 $"
        else out.push_back(c);
    }
    return out;
}

// ---- --nsi 独立模式（M7b 批④；ADR-022 D6；批⑤ VM 同链实装）----
// 模板口径：MUI2 向导（目录/安装页）+ $PROGRAMFILES64\<净名> + admin 提权 +
// SOLID lzma（分发压缩——批③ 实测口径同源）+ File 逐顶层收件 + 开始菜单快捷键
// + 卸载器（ARP 登记六件）。**存档零接触**：批① 存档在 %APPDATA%\<name>\saves，
// 卸载节只清 $INSTDIR + 快捷键 + ARP 键——用户数据保留（行业常态；⑨ 走查对表）。
// 未签名 SmartScreen 警告 = ADR-022 已登记不阻塞；版本资源（VIProductVersion）=
// 登记不阻塞（project.lemon 无 version 字段，v1 固定注释）。.nsi 编码 = UTF-8 +
// BOM（makensis 按 BOM 识别 UTF-8——项目名/资产名含中文时 Unicode NSIS 保真，
// 无 BOM 按 ANSI 解析会烂）。
bool WriteWinNsi(const fs::path& pkgRoot, const std::string& name, const fs::path& nsiPath,
                 const fs::path& setupPath) {
    const std::string san = SanitizeName(name);
    std::string files;
    std::error_code ec;
    for (fs::directory_iterator it(pkgRoot, ec), end; it != end; it.increment(ec)) {
        if (ec) {
            Err("包根遍历失败：" + pkgRoot.string() + "（" + ec.message() + "）");
            return false;
        }
        // .nsi 内路径按 makensis 宿主平台格式化（.string() = win 反斜杠 / POSIX 斜杠
        // ——File 指令引用编译机本地件，跨宿主编译 = makensis 自身能力）
        const std::string p = it->path().string();
        files += it->is_directory(ec) ? "  File /r \"" + p + "\"\n" : "  File \"" + p + "\"\n";
    }
    std::ofstream f(nsiPath, std::ios::binary | std::ios::trunc);
    if (!f) {
        Err(".nsi 写入失败：" + nsiPath.string());
        return false;
    }
    const char bom[3] = {'\xEF', '\xBB', '\xBF'};
    f.write(bom, 3);
    const std::string arpKey =
        "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" + san;
    f << "; lemon-packager 生成（M7b 批④；ADR-022 D6）——项目 " << name << "\n"
      << "; 重生成勿手改；存档零接触（%APPDATA%\\" << name << " 不动——卸载只清安装目录与快捷键）\n"
      << "Unicode true\n!include \"MUI2.nsh\"\n\n"
      << "Name \"" << NsiEscape(name) << "\"\n"
      << "OutFile \"" << setupPath.string() << "\"\n"
      << "InstallDir \"$PROGRAMFILES64\\" << san << "\"\n"
      << "RequestExecutionLevel admin\nSetCompressor /SOLID lzma\n\n"
      << "!define MUI_ABORTWARNING\n"
      << "!insertmacro MUI_PAGE_DIRECTORY\n!insertmacro MUI_PAGE_INSTFILES\n"
      << "!insertmacro MUI_UNPAGE_CONFIRM\n!insertmacro MUI_UNPAGE_INSTFILES\n"
      << "!insertmacro MUI_LANGUAGE \"English\"\n"
      << "!insertmacro MUI_LANGUAGE \"SimpChinese\"\n\n"
      << "Section \"Install\"\n"
      << "  ; 批⑤ win VM 实装修订：NSIS x86 stub 在 WOW64 下注册表写 HKLM\\SOFTWARE\n"
      << "  ; 会被重定向到 WOW6432Node（ARP 键原生视图查询 MISS）→ 固定 64 视图；\n"
      << "  ; 快捷键落全用户 Start Menu（SYSTEM/提权上下文 $SMPROGRAMS 默认指当前\n"
      << "  ; 用户 profile——机器级安装按行业口径落 ProgramData）\n"
      << "  SetRegView 64\n"
      << "  SetShellVarContext all\n"
      << "  SetOutPath \"$INSTDIR\"\n" << files
      << "  CreateDirectory \"$SMPROGRAMS\\" << NsiEscape(name) << "\"\n"
      << "  CreateShortCut \"$SMPROGRAMS\\" << NsiEscape(name) << "\\" << NsiEscape(name)
      << ".lnk\" \"$INSTDIR\\lemon-game.exe\"\n"
      << "  WriteUninstaller \"$INSTDIR\\Uninstall.exe\"\n"
      << "  WriteRegStr HKLM \"" << arpKey << "\" \"DisplayName\" \"" << NsiEscape(name)
      << "\"\n"
      << "  WriteRegStr HKLM \"" << arpKey << "\" \"UninstallString\" \"$INSTDIR\\Uninstall.exe\"\n"
      << "  WriteRegStr HKLM \"" << arpKey << "\" \"DisplayIcon\" \"$INSTDIR\\lemon-game.exe\"\n"
      << "  WriteRegDWORD HKLM \"" << arpKey << "\" \"NoModify\" 1\n"
      << "  WriteRegDWORD HKLM \"" << arpKey << "\" \"NoRepair\" 1\n"
      << "SectionEnd\n\n"
      << "Section \"Uninstall\"\n"
      << "  SetRegView 64\n"
      << "  SetShellVarContext all\n"
      << "  RMDir /r \"$INSTDIR\"\n"
      << "  RMDir /r \"$SMPROGRAMS\\" << NsiEscape(name) << "\"\n"
      << "  DeleteRegKey HKLM \"" << arpKey << "\"\n"
      << "SectionEnd\n";
    if (!f) {
        Err(".nsi 写入不完整：" + nsiPath.string());
        return false;
    }
    return true;
}

// makensis 探测（PATH → win 显式安装位；缺席 = 空串，响亮失败归调用方）
std::string MakensisCmd() {
#if defined(_WIN32)
    if (Run("makensis -VERSION").rc == 0) return "makensis";
    const char* pf = std::getenv("ProgramFiles");
    const fs::path cand =
        fs::path(pf && *pf ? pf : "C:\\Program Files") / "NSIS" / "makensis.exe";
    std::error_code ec;
    if (fs::is_regular_file(cand, ec) && Run(Quote(cand) + " -VERSION").rc == 0)
        return Quote(cand);
    return {};
#else
    return Run("makensis -VERSION").rc == 0 ? std::string("makensis") : std::string();
#endif
}

bool BuildInstaller(const fs::path& nsiPath, const fs::path& setupPath, bool force) {
    std::error_code ec;
    if (fs::exists(setupPath, ec)) {
        if (!force) {
            Err("安装器目标已存在（--force 先删再出）：" + setupPath.string());
            return false;
        }
        fs::remove(setupPath, ec);
    }
    const std::string makensis = MakensisCmd();
    if (makensis.empty()) {
        Err("makensis 不可用（PATH 无；win 兜底位 %ProgramFiles%\\NSIS\\makensis.exe 亦无）——"
            "NSIS 安装器编译需本机安装 NSIS（mac = brew install makensis）");
        return false;
    }
    if (!RunOk(makensis + " " + Quote(nsiPath), "makensis 编译 " + nsiPath.filename().string()))
        return false;
    if (!fs::is_regular_file(setupPath, ec)) {
        Err("安装器产物缺失（OutFile 与预期不符）：" + setupPath.string());
        return false;
    }
    return true;
}

// --nsi 独立模式主体（main 早分支调用；契约见头注）
void RunNsiMode(const std::string& pkgRootArg, bool force) {
    std::error_code ec;
    const fs::path pkgRoot = fs::absolute(fs::path(pkgRootArg), ec);
    if (!fs::is_regular_file(pkgRoot / "lemon-game.exe", ec) ||
        !fs::is_regular_file(pkgRoot / "data" / "project.lemon", ec)) {
        Err("--nsi 包根不是 win 包形态（须 lemon-game.exe ∧ data/project.lemon 在场——"
            "先以 win 机 packager 装配出包根）：" + pkgRoot.string());
        return;
    }
    const lemon::assets::ProjectFile pf = lemon::assets::LoadProjectFile((pkgRoot / "data").string());
    if (!pf.ok) {
        Err("包内 project.lemon 不可用：" + (pkgRoot / "data").string());
        return;
    }
    const fs::path nsiPath = pkgRoot.parent_path() / (pkgRoot.filename().string() + ".nsi");
    const fs::path setupPath =
        pkgRoot.parent_path() / (pkgRoot.filename().string() + "-setup.exe");
    if (!WriteWinNsi(pkgRoot, pf.name, nsiPath, setupPath)) return;
    if (!BuildInstaller(nsiPath, setupPath, force)) return;
    std::ifstream f(setupPath, std::ios::binary);
    char mz[2] = {};
    f.read(mz, 2);
    if (!f || mz[0] != 'M' || mz[1] != 'Z') {
        Err("安装器产物非 PE（M.Z 头缺失）：" + setupPath.string());
        return;
    }
    std::printf("[lemon-packager] nsi: %s（PE %lluMiB => OK）\n", setupPath.string().c_str(),
                (unsigned long long)((uint64_t)fs::file_size(setupPath, ec) >> 20));
}

#if !defined(_WIN32)
// ---- mac .app bundle（--app；M7b 批④ ADR-022 D6）----
// GameEntry exe 旁三约束（data/ 批①判定 + runtime/ 解析链 + MoltenVK_icd.json ICD
// 自举——GameEntry.cpp ExeDir 派生三处）全在 Contents/MacOS 内满足——引擎零改动；
// dylib 归 Frameworks/（批⓪ §2.4 规定结构；@rpath 引用经主 exe 的
// kAppBundleRpath 解析——平铺装配期双 rpath 一次挂足，.app 内 exe 零手术）。ICD library_path 重写 ../Frameworks/（清单相对自身
// 解析——ADR-016 口径）。产物 = 包外 sibling，自检对账域已闭（不记账；zip 同款）。
// Resources/ 不建空目录（codesign 不需要；icon = P2 窗口登记项）。双击 = LaunchServices
// 零参启动 → 包形态判定命中（批①）→ OS 用户目录存档。签名 = ad-hoc；Developer ID
// 公证 = P2 账号窗口（ADR-022 前置三态）。
void WriteAppBundle(const fs::path& out, const std::string& name, bool force,
                    const std::unordered_map<std::string, fs::path>& bundle) {
    std::error_code ec;
    const std::string san = SanitizeName(name);
    const fs::path app = out.parent_path() / (san + ".app");
    if (fs::exists(app, ec)) {
        if (!force) {
            Err("--app 目标已存在（--force 整删重建）：" + app.string());
            return;
        }
        fs::remove_all(app, ec);
    }
    const fs::path contents = app / "Contents";
    const fs::path macOs = contents / "MacOS";
    const fs::path fw = contents / "Frameworks";
    fs::create_directories(macOs, ec);
    fs::create_directories(fw, ec);
    // 平面拷贝助手（不记账——.app 为包外容器，自检对账域已闭）
    const auto CopyPlain = [](const fs::path& src, const fs::path& dst) {
        std::error_code cec;
        fs::create_directories(dst.parent_path(), cec);
        if (!fs::copy_file(src, dst, fs::copy_options::overwrite_existing, cec)) {
            Err("拷贝失败：" + src.string() + " -> " + dst.string() + "（" + cec.message() + "）");
            return false;
        }
        return true;
    };
    const auto CopyTreePlain = [&CopyPlain](const fs::path& src, const fs::path& dst) {
        std::error_code cec;
        for (auto it = fs::recursive_directory_iterator(src, cec);
             it != fs::recursive_directory_iterator(); it.increment(cec)) {
            if (cec) {
                Err("目录遍历失败：" + src.string() + "（" + cec.message() + "）");
                return false;
            }
            if (!it->is_regular_file(cec)) continue;
            const fs::path rel = fs::relative(it->path(), src, cec);
            if (!CopyPlain(it->path(), dst / rel)) return false;
        }
        return true;
    };
    // 主执行件：原样拷贝——双形态 rpath 与签名在平铺装配期已挂足（kAppBundleRpath
    // 注；批④ 实抓：对包内路径 codesign 手术会被 bundle 上下文污染，外科手术必须
    // 在包外做完）。签名随拷贝逐位保真（Mach-O LC_CODE_SIGNATURE 在字节内）。
    if (!CopyPlain(out / "lemon-game", macOs / "lemon-game")) return;
    if (!CopyTreePlain(out / "data", macOs / "data")) return;
    if (!CopyTreePlain(out / "runtime", macOs / "runtime")) return;
    for (const auto& [dylib, real] : bundle)
        if (!CopyPlain(out / dylib, fw / dylib)) return;
    // ICD 清单：平铺包版解析后改 library_path 指向 ../Frameworks（结构不变）
    if (fs::is_regular_file(out / "MoltenVK_icd.json", ec)) {
        std::ifstream sj(out / "MoltenVK_icd.json", std::ios::binary);
        std::string t((std::istreambuf_iterator<char>(sj)), std::istreambuf_iterator<char>());
        const Json j = Json::parse(t, nullptr, /*allow_exceptions=*/false);
        if (j.is_discarded() || !j.contains("ICD")) {
            Err("MoltenVK_icd.json 解析失败（.app 形态不入）：" + (out / "MoltenVK_icd.json").string());
            return;
        }
        Json patched = j;
        patched["ICD"]["library_path"] = "../Frameworks/libMoltenVK.dylib";
        std::ofstream dj(macOs / "MoltenVK_icd.json", std::ios::trunc);
        dj << patched.dump(2) << "\n";
    }
    // Info.plist（值面 XML 转义单点；标识符 = io.lemon.<净名小写>；版本固定
    // 0.1.0——project.lemon 无 version 字段，登记项）
    std::string ident = san;
    for (char& c : ident) c = (char)std::tolower((unsigned char)c);
    std::ofstream pl(contents / "Info.plist", std::ios::trunc);
    pl << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
       << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
          "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
       << "<plist version=\"1.0\">\n<dict>\n"
       << "  <key>CFBundleExecutable</key><string>lemon-game</string>\n"
       << "  <key>CFBundleName</key><string>" << XMLEscape(name) << "</string>\n"
       << "  <key>CFBundleIdentifier</key><string>io.lemon." << ident << "</string>\n"
       << "  <key>CFBundleVersion</key><string>0.1.0</string>\n"
       << "  <key>CFBundleShortVersionString</key><string>0.1.0</string>\n"
       << "  <key>CFBundlePackageType</key><string>APPL</string>\n"
       << "  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>\n"
       << "  <key>LSMinimumSystemVersion</key><string>11.0</string>\n"
       << "  <key>NSHighResolutionCapable</key><true/>\n"
       << "</dict>\n</plist>\n";
    // 签名面 = **内签名形态**（批④ 实抓修订 2026-11-18）：exe 已重签（上）+
    // Frameworks dylib 随拷贝携带装配期 ad-hoc 签（平铺包批⑤ 刚签完）。
    // bundle seal 与本形态根本不兼容——Contents/MacOS 内的 data/ 任意树会被
    // codesign 当"未签名子代码"拒（--deep 与非 deep 双实测，见批文件 §6）；
    // seal + Developer ID 公证归 P2 账号窗口（ADR-022 前置三态）。x64 dyld
    // 不硬性要求签名；arm64 干净机要求 = 主执行件已满足（与平铺包同口径）。
    if (g_errors != 0) return;
    std::printf("[lemon-packager] app: %s（双击即跑；内签名 ad-hoc，seal = P2 窗口）\n",
                app.string().c_str());
}
#endif // !_WIN32（.app 组装）


// ---- guid 形引用悬空扫描（.scene/.prefab/.clip/.ani/.controller 对索引）----
void CheckDanglingRefs(const fs::path& projectRoot, const lemon::assets::AssetIndex& index) {
    std::unordered_set<uint64_t> known;
    for (const lemon::assets::IndexedEntry& e : index.Entries()) known.insert(e.guid);
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(projectRoot, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec || !it->is_regular_file(ec)) continue;
        const std::string ext = it->path().extension().string();
        if (ext != ".scene" && ext != ".prefab" && ext != ".clip" && ext != ".ani" &&
            ext != ".controller" && ext != ".tileset") // M9 批②：+tileset（hex 形）
            continue;
        std::ifstream f(it->path(), std::ios::binary);
        if (!f) continue;
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const Json doc = Json::parse(text, nullptr, /*allow_exceptions=*/false);
        if (doc.is_discarded()) continue; // 坏档归运行时装载红字，packager 不重复裁决
        // 深遍历：引用形键（spriteGuid/sourceAssetGuid 等——后缀 Guid 命名约定）且值
        // 为 u64 全幅号 → 对索引。裸 "guid" 键 = 实体身份号（components/Meta 与场景
        // 自身,非资产引用——实测 Main.scene/Player.prefab 的假阳性口径）不裁决
        std::function<void(const Json&)> walk = [&](const Json& node) {
            if (node.is_object()) {
                for (auto it2 = node.begin(); it2 != node.end(); ++it2) {
                    std::string key = it2.key();
                    for (char& c : key) c = (char)std::tolower((unsigned char)c);
                    if (key != "guid" && key.find("guid") != std::string::npos &&
                        it2.value().is_number_unsigned()) {
                        const uint64_t v = it2.value().get<uint64_t>();
                        if (v >= kGuidLikeFloor && !known.count(v))
                            Err("引用悬空：" +
                                std::filesystem::relative(it->path(), projectRoot, ec).string() +
                                " 字段 '" + it2.key() + "' 值 " + std::to_string(v) +
                                " 不在资产索引");
                    }
                    walk(it2.value());
                }
            } else if (node.is_array()) {
                for (const Json& el : node) walk(el);
            }
        };
        walk(doc);
        // M9 批②（批② D-②i）：hex 串引用形定点查——u64 后缀键约定外的第二形。
        // .scene 的 tilemap.tileset / .tileset 的 tiles[].sprite；HexToGuid 单源
        //（Q1 收口），非恰 16 位 hex = 坏串归运行时装载红字，packager 不重复裁决
        auto checkHex = [&](const Json& v, const char* field) {
            if (!v.is_string()) return;
            const std::string hex = v.get<std::string>();
            const uint64_t g = lemon::assets::HexToGuid(hex);
            if (g != 0 && !known.count(g))
                Err("引用悬空：" +
                    std::filesystem::relative(it->path(), projectRoot, ec).string() +
                    " 字段 '" + field + "' 值 " + hex + " 不在资产索引");
        };
        if (ext == ".scene" && doc.contains("tilemap") && doc.at("tilemap").is_object()) {
            const Json& t = doc.at("tilemap");
            // v2 平铺段（旧工程）/ v3 layers[]（M12 批③）双读——打包器可能先于编辑器
            // 首次保存处理旧档
            if (t.contains("tileset")) checkHex(t.at("tileset"), "tilemap.tileset");
            if (t.contains("layers") && t.at("layers").is_array())
                for (const Json& layer : t.at("layers"))
                    if (layer.is_object() && layer.contains("tileset"))
                        checkHex(layer.at("tileset"), "tilemap.layers[].tileset");
        }
        if (ext == ".tileset" && doc.contains("tiles") && doc.at("tiles").is_array())
            for (const Json& t : doc.at("tiles"))
                if (t.is_object() && t.contains("sprite"))
                    checkHex(t.at("sprite"), "tiles[].sprite");
    }
}

} // namespace

int main(int argc, char** argv) {
    std::string projectArg, runtimeArg, outArg, ridArg, nsiArg;
    bool force = false, zipOut = false, appOut = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--project") && i + 1 < argc) projectArg = argv[++i];
        else if (!std::strcmp(argv[i], "--runtime") && i + 1 < argc) runtimeArg = argv[++i];
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) outArg = argv[++i];
        else if (!std::strcmp(argv[i], "--rid") && i + 1 < argc) ridArg = argv[++i];
        else if (!std::strcmp(argv[i], "--nsi") && i + 1 < argc) nsiArg = argv[++i];
        else if (!std::strcmp(argv[i], "--force")) force = true;
        else if (!std::strcmp(argv[i], "--zip")) zipOut = true;
        else if (!std::strcmp(argv[i], "--app")) appOut = true;
        else {
            std::printf("lemon-packager：未知参数 %s（--project/--runtime/--out/--rid/"
                        "--nsi/--zip/--app/--force）\n",
                        argv[i]);
            return 2;
        }
    }
#if defined(_WIN32)
    if (appOut) { // mac 分发形态 win 机无意义——响亮拒收（win 安装面 = --nsi）
        std::printf("lemon-packager：--app 仅 mac 分发形态（win 安装面 = --nsi <pkgRoot>）\n");
        return 1;
    }
#endif
    // ---- --nsi 独立模式（M7b 批④；ADR-022 D6）----
    // 对已组装的 win 包根二次调用：生成 .nsi + makensis 编译安装器。与装配参数
    // 互斥（装配三件/--zip/--app 皆装配态面）；跨宿主可跑——File 指令路径按
    // makensis 宿主平台格式化，mac 机亦可编译 win 安装器（模板机器证载体，
    // 批⑤ VM 实装走同一条链）。
    if (!nsiArg.empty()) {
        if (!projectArg.empty() || !runtimeArg.empty() || !outArg.empty() || !ridArg.empty() ||
            zipOut || appOut) {
            std::printf("lemon-packager：--nsi 独立模式不与装配参数并用"
                        "（--project/--runtime/--out/--rid/--zip/--app）\n");
            return 2;
        }
        RunNsiMode(nsiArg, force);
        return g_errors == 0 ? 0 : 1;
    }
    if (projectArg.empty() || runtimeArg.empty() || outArg.empty()) {
        std::printf("用法：lemon-packager --project <dir> --runtime <engine-build-dir> "
                    "--out <pkg> [--rid win-x64|osx-x64] [--zip] [--app] [--force]\n"
                    "      lemon-packager --nsi <win-pkg-root> [--force]（独立模式：出 NSIS 安装包）\n");
        return 2;
    }
    // dotnet publish RID（批⑦）：缺省按打包宿主平台（mac 机出 mac 包 / win 机出 win 包）；
    // --rid 显式覆盖。**宿主一致性 guard（review 实锤④）**：交叉出包 v1 不支持——
    // mac 收集的 lemon-game 二进制配 win-x64 runtime = 静默坏包（起不了 CoreCLR/
    // exe 架构不匹配），响亮拒绝；交叉出包需求出现时再立项（runtime 面可行，但
    // 闭包/自检面按平台各有隐式假设，v1 不背）
    const std::string rid = !ridArg.empty() ? ridArg
#if defined(_WIN32)
                              : "win-x64";
#else
                              : "osx-x64";
#endif
#if defined(_WIN32)
    if (rid != "win-x64") {
#else
    if (rid != "osx-x64") {
#endif
        std::printf("lemon-packager：--rid %s 与打包宿主平台不符（v1 仅支持本机出包——"
                    "win 机用 win-x64 / mac 机用 osx-x64）\n",
                    rid.c_str());
        return 1;
    }
    std::error_code ec;
    const fs::path project = fs::absolute(fs::path(projectArg), ec);
    const fs::path buildDir = fs::absolute(fs::path(runtimeArg), ec);
    const fs::path out = fs::absolute(fs::path(outArg), ec);
    // --out 与 --project 互含 guard（批⑤ review ①）：出包根在项目内 = CopyTree
    // 边走边拷自膨胀；项目在出包根内 = --force 整删连项目一起毁——两向皆拒。
    // review 2026-10-05：①相等（rel == "."）同样拒——原实现漏相等 case，
    // --out == --project --force 会 remove_all 项目本体；②weakly_canonical 正规化
    // ——防 symlink 项目根（/tmp/link→proj 形态 lexical relative 判不出来）
    {
        const auto Norm = [](const fs::path& p) {
            std::error_code nec;
            return fs::weakly_canonical(p, nec);
        };
        const fs::path outN = Norm(out), projectN = Norm(project);
        if (outN == projectN) {
            Err("--out 与 --project 相同（--force 会整删项目本体）：" + out.string());
            return 1;
        }
        const auto IsUnder = [](const fs::path& inner, const fs::path& outer) {
            std::error_code rec;
            const std::string rel = fs::relative(inner, outer, rec).generic_string();
            return !rec && !rel.empty() && rel != "." && rel != ".." && rel.rfind("../", 0) != 0;
        };
        if (IsUnder(outN, projectN) || IsUnder(projectN, outN)) {
            Err("--out 与 --project 互含（自拷贝/误删风险）：" + out.string() + " vs " +
                project.string());
            return 1;
        }
    }
#if defined(_WIN32)
    // VS 多配置生成器默认把 exe 落 Entry/<Config>/（CMAKE_RUNTIME_OUTPUT_DIRECTORY
    // 未钉时）——按 Release → Debug → 平铺三候选解析
    fs::path gameExe;
    for (const fs::path& cand :
         {buildDir / "Engine" / "Entry" / "Release" / "lemon-game.exe",
          buildDir / "Engine" / "Entry" / "Debug" / "lemon-game.exe",
          buildDir / "Engine" / "Entry" / "lemon-game.exe"}) {
        if (fs::is_regular_file(cand, ec)) {
            gameExe = cand;
            break;
        }
    }
    if (gameExe.empty()) {
        Err("引擎构建树缺 lemon-game.exe：" + (buildDir / "Engine" / "Entry").string() +
            "（--runtime 指向 build/win，先 cmake --build --preset win）");
        return 1;
    }
#else
    const fs::path gameExe = buildDir / "Engine" / "Entry" / "lemon-game";
#endif
    const fs::path buildEntryDir = gameExe.parent_path();
    const fs::path buildScriptDir = buildDir / "Scripting" / "dotnet";

    // ---- 1. 项目校验（fail-fast 红字；ADR-016 M6"最小面"）----
    const lemon::assets::ProjectFile pf = lemon::assets::LoadProjectFile(project.string());
    if (!pf.ok) {
        Err("project.lemon 不可用：" + project.string());
        return 1;
    }
    const std::string entryScene = lemon::assets::ResolveEntryScene(project.string(), pf);
    if (entryScene.empty() ||
        !fs::is_regular_file(project / entryScene, ec)) {
        Err("入口场景不可用（entryScene 未声明/不唯一/文件缺失）：" + project.string());
        return 1;
    }
    // 脚本工程双布局（2026-10-14 布局归一）：Assets/Scripts 优先，顶层 Game/ 兜底
    //（迁移器 MigrateLegacyGameDir 失败/未开过的旧项目仍可出包）
    const fs::path gameCsproj = fs::is_regular_file(project / "Assets" / "Scripts" / "Game.csproj", ec)
                                    ? project / "Assets" / "Scripts" / "Game.csproj"
                                    : project / "Game" / "Game.csproj";
    if (!fs::is_regular_file(gameCsproj, ec)) {
        Err("项目缺 Assets/Scripts/Game.csproj（packager 经此工程 dotnet publish）：" + project.string());
        return 1;
    }
    if (!fs::is_regular_file(gameExe, ec)) {
        Err("引擎构建树缺 lemon-game：" + gameExe.string() +
            "（--runtime 指向 build/mac（mac）/ build/win（win，Release|Debug 子目录或平铺））");
        return 1;
    }
    if (!fs::is_regular_file(buildScriptDir / "Lemon.Entry.dll", ec)) {
        Err("引擎构建树缺托管件：" + (buildScriptDir / "Lemon.Entry.dll").string());
        return 1;
    }
    lemon::assets::AssetIndex index;
    if (!index.Open(project.string(), kSpriteIdBase)) {
        Err("资产索引不可用（无 Assets/ 目录？）：" + project.string());
        return 1;
    }
    { // guid 冲突（同 guid 双文件 = 运行时 FindByGuid 静默取先者——打包期响亮）
        std::unordered_set<uint64_t> seen;
        for (const lemon::assets::IndexedEntry& e : index.Entries())
            if (!seen.insert(e.guid).second)
                Err("guid 冲突：" + e.relPath + "（" +
                    lemon::assets::GuidToHex(e.guid) + " 已被先前条目占用）");
    }
    CheckDanglingRefs(project, index);
    std::printf("[lemon-packager] 校验过：entryScene=%s 资产 %u 条%s\n", entryScene.c_str(),
                (unsigned)index.Entries().size(), g_errors ? "（含红字，见上）" : "");
    if (g_errors) return 1;

    // ---- 2. 出包根 ----
    if (fs::exists(out, ec)) {
        if (!force) {
            Err("出包根已存在（--force 整删重建）：" + out.string());
            return 1;
        }
        fs::remove_all(out, ec);
    }
    fs::create_directories(out, ec);

    // ---- 3. 二进制 + 依赖闭包（mac：otool 递归收 → 拷贝 → 重锚 → 签名；win：PE
    // import 递归收 → 拷贝——无重锚/签名/ICD，loader 搜索序 exe 目录优先）----
#if defined(_WIN32)
    const fs::path exeOut = out / "lemon-game.exe";
    CopyFileTo(gameExe, exeOut);
    // Windows 系统 DLL 白名单（大小写不敏感；api-ms-*/ext-ms-* API 集通配）：静态
    // CRT（D-7c）+ SDL3/RmlUi 全静态链入 → 非系统 import 预期只剩 vulkan-1.dll 级；
    // 白名单漏名 = 收件红字（按名补即可——响亮失败优于静默漏收）
    const auto IsSystemDllWin = [](const std::string& dll) {
        std::string n = dll;
        for (char& c : n) c = (char)std::tolower((unsigned char)c);
        if (n.rfind("api-ms-", 0) == 0 || n.rfind("ext-ms-", 0) == 0) return true;
        static const std::unordered_set<std::string> kSys = {
            "kernel32.dll", "kernelbase.dll", "ntdll.dll", "user32.dll", "gdi32.dll",
            "shell32.dll", "advapi32.dll", "ole32.dll", "oleaut32.dll", "uuid.dll",
            "ws2_32.dll", "bcrypt.dll", "crypt32.dll", "secur32.dll", "shlwapi.dll",
            "imm32.dll", "setupapi.dll", "winmm.dll", "version.dll", "dbghelp.dll",
            "dwmapi.dll", "comctl32.dll", "comdlg32.dll", "msvcrt.dll", "ucrtbase.dll",
            "avrt.dll", "userenv.dll", "powrprof.dll", "wintrust.dll", "mswsock.dll",
            "cfgmgr32.dll", "hid.dll", "normaliz.dll"};
        return kSys.count(n) > 0;
    };
    // 收件源候选链：构建树 exe 目录 → $VULKAN_SDK/Bin（SDK 机）→ System32
    // （显卡驱动装的系统 loader 件——Vulkan loader 许可允许再分发，ADR-016 口径）
    const auto ResolveDll = [&](const std::string& name) -> fs::path {
        std::vector<fs::path> cands{buildEntryDir / name};
        if (const char* sdk = std::getenv("VULKAN_SDK"); sdk && *sdk)
            cands.push_back(fs::path(sdk) / "Bin" / name);
        const char* sysroot = std::getenv("SystemRoot");
        cands.push_back(fs::path(sysroot && *sysroot ? sysroot : "C:\\Windows") / "System32" /
                        name);
        for (const fs::path& c : cands) {
            std::error_code lec;
            if (fs::is_regular_file(c, lec)) return c;
        }
        return {};
    };
    std::unordered_map<std::string, fs::path> bundle; // dll 名（小写键）→ 本体路径
    std::vector<fs::path> work{exeOut};
    while (!work.empty()) {
        const fs::path pe = work.back();
        work.pop_back();
        std::string perr;
        const std::vector<std::string> deps = lemon::pkg::PeImportDlls(pe, perr);
        if (!perr.empty()) {
            Err("PE 解析失败：" + pe.filename().string() + "（" + perr + "）");
            continue;
        }
        for (const std::string& dep : deps) {
            std::string low = dep;
            for (char& c : low) c = (char)std::tolower((unsigned char)c);
            if (IsSystemDllWin(dep) || bundle.count(low)) continue;
            const fs::path real = ResolveDll(dep);
            if (real.empty()) {
                Err("依赖不可解析：" + dep + "（被 " + pe.filename().string() +
                    " 引用）——构建树 / $VULKAN_SDK/Bin / System32 均无（系统件则白名单补名）");
                continue;
            }
            bundle[low] = real;
            work.push_back(real);
        }
    }
    if (g_errors) return 1;
    for (const auto& [low, real] : bundle) CopyFileTo(real, out / real.filename());
    std::printf("[lemon-packager] 闭包：dll %u 件（静态 CRT 预期主体 = vulkan-1.dll）\n",
                (unsigned)bundle.size());
    if (g_errors) return 1;
#else
    CopyFileTo(gameExe, out / "lemon-game");
    fs::path moltenVk;
    // 探测路径族（批⑥ C1：补 arm64 brew 前缀 /opt/homebrew 两档——Intel 路径照旧
    // 在前，本机 x64 命中序不变；arm64 宿主为顺带补齐非移植矩阵升级）
    for (const fs::path& c : {fs::path("/usr/local/opt/molten-vk/lib/libMoltenVK.dylib"),
                              fs::path("/usr/local/lib/libMoltenVK.dylib"),
                              fs::path("/opt/homebrew/opt/molten-vk/lib/libMoltenVK.dylib"),
                              fs::path("/opt/homebrew/lib/libMoltenVK.dylib")})
        if (fs::is_regular_file(c, ec)) {
            moltenVk = c;
            break;
        }
    // 闭包收件：引用名（包内文件名 = 引用串 basename）→ 本体路径
    std::unordered_map<std::string, fs::path> bundle;
    std::vector<fs::path> work{out / "lemon-game"};
    if (!moltenVk.empty()) bundle["libMoltenVK.dylib"] = moltenVk;
    while (!work.empty()) {
        const fs::path macho = work.back();
        work.pop_back();
        for (const std::string& ref : OtoolDeps(macho)) {
            if (IsSystemDep(ref) || ref.rfind("@executable_path", 0) == 0) continue;
            const std::string name = BaseName(ref);
            if (name.empty() || bundle.count(name)) continue;
            const fs::path real = ResolveRef(ref, out, buildEntryDir);
            if (real.empty()) {
                Err("依赖不可解析：" + ref + "（被 " + macho.filename().string() + " 引用）");
                continue;
            }
            // install-name 自引用跳过（otool -L 第二行是本体 id 非——freetype 的
            // id 名 6.dylib ≠ 引用名，曾致双收;其余库同名被去重掩盖）
            std::error_code cec;
            if (fs::weakly_canonical(real, cec) == fs::weakly_canonical(macho, cec)) continue;
            bundle[name] = real;
            work.push_back(real); // 递归：本体自身的 brew 依赖（freetype→libpng 链）
        }
    }
    if (g_errors) return 1;
    for (const auto& [name, real] : bundle) CopyFileTo(real, out / name);
    // 重锚：本体 id → @rpath/<name>；本体间依赖 → @rpath/<name>；lemon-game 的绝对
    // 引用 → @rpath/<name>（@rpath 引用无需改写——pkg 根 rpath 命中同名件）
    for (const auto& [name, real] : bundle) {
        for (const std::string& dep : OtoolDeps(out / name)) {
            if (IsSystemDep(dep)) continue;
            const std::string depName = BaseName(dep);
            if (bundle.count(depName) && dep != "@rpath/" + depName)
                RunOk("install_name_tool -change " + Quote(dep) + " '@rpath/" + depName + "' " +
                          Quote(out / name),
                      "重锚 " + name + " 依赖 " + depName);
        }
        RunOk("install_name_tool -id '@rpath/" + name + "' " + Quote(out / name),
              "改 id " + name);
    }
    for (const std::string& dep : OtoolDeps(out / "lemon-game")) {
        if (IsSystemDep(dep)) continue;
        const std::string depName = BaseName(dep);
        if (bundle.count(depName) && dep != "@rpath/" + depName)
            RunOk("install_name_tool -change " + Quote(dep) + " '@rpath/" + depName + "' " +
                      Quote(out / "lemon-game"),
                    "重锚 lemon-game 依赖 " + depName);
    }
    Run("install_name_tool -add_rpath '@loader_path' " + Quote(out / "lemon-game")); // 已有则忽略失败
    // rpath 卫生：非 @loader_path 的 rpath 全清（构建机残留路径会按序遮蔽包内件——
    // JDK rpath 遮蔽 freetype 的实抓事故；@rpath 依赖统一经 exe 的 @loader_path 命中）。
    // 豁免面 = kAppBundleRpath（.app 双形态第二合法位，批④）
    for (const std::string& rp : RpathsOf(out / "lemon-game"))
        if (rp != "@loader_path" && rp != kAppBundleRpath)
            RunOk("install_name_tool -delete_rpath " + Quote(rp) + " " + Quote(out / "lemon-game"),
                  "删残留 rpath " + rp);
    for (const auto& [name, real] : bundle)
        for (const std::string& rp : RpathsOf(out / name))
            if (rp != "@loader_path" && rp != kAppBundleRpath)
                RunOk("install_name_tool -delete_rpath " + Quote(rp) + " " + Quote(out / name),
                      "删残留 rpath " + rp + "（" + name + "）");
    // .app 双形态 rpath 一次挂足（见 kAppBundleRpath 注；fresh 包根不可能重复挂）
    RunOk(std::string("install_name_tool -add_rpath '") + kAppBundleRpath + "' " +
              Quote(out / "lemon-game"),
          "补 .app 双形态 rpath");
    // ad-hoc 重签（install_name_tool 改动即失效签名；arm64 干净机 dyld 硬性要求）
    RunOk("codesign -f -s - " + Quote(out / "lemon-game"), "签名 lemon-game");
    for (const auto& [name, real] : bundle)
        RunOk("codesign -f -s - " + Quote(out / name), "签名 " + name);
    // ICD 清单（api_version 三级探测，批⑥ 兜底探测化；相对 library_path 随包可搬迁）：
    // ① 系统注册位 JSON（env VK_DRIVER_FILES/VK_ICD_FILENAMES 指名列优先 → 两个 brew
    //    etc 前缀的 icd.d 扫描、字典序钉死；只收 library_path 含 MoltenVK 的清单）；
    // ② 抄不到 → dlopen 包内 libMoltenVK.dylib，经 vkGetInstanceProcAddr(NULL) 取
    //    vkEnumerateInstanceVersion 探实装版本；③ 再失败 → 红字 + 保守 1.1.0（不阻塞
    //    出包，批文件 D6-2）。旧版单点抄 /usr/local/etc + 抄不到静默写死 1.4.0（路径族
    //    缺 arm64 / 版本可虚高于包内 dylib 实装 → loader 校验拒载面）两坑一并收口。
    if (!moltenVk.empty()) {
        std::string apiVer, apiVerSrc;
        std::vector<fs::path> regCandidates;
        auto splitEnv = [&regCandidates](const char* v) {
            const std::string list(v);
            for (size_t p = 0; p <= list.size();) {
                size_t q = list.find(':', p);
                if (q == std::string::npos) q = list.size();
                if (q > p) regCandidates.push_back(list.substr(p, q - p));
                p = q + 1;
            }
        };
        if (const char* v = std::getenv("VK_DRIVER_FILES"))
            splitEnv(v); // 新名优先（loader 同语义：在场即忽略旧名）
        else if (const char* v = std::getenv("VK_ICD_FILENAMES"))
            splitEnv(v);
        for (const fs::path& dir : {fs::path("/usr/local/etc/vulkan/icd.d"),
                                    fs::path("/opt/homebrew/etc/vulkan/icd.d")}) {
            std::error_code dec;
            if (!fs::is_directory(dir, dec)) continue;
            std::vector<fs::path> jsons;
            for (auto& e : fs::directory_iterator(dir, dec))
                if (e.path().extension() == ".json") jsons.push_back(e.path());
            std::sort(jsons.begin(), jsons.end()); // 目录序不确定 → 字典序钉死（收件序纪律）
            regCandidates.insert(regCandidates.end(), jsons.begin(), jsons.end());
        }
        for (const fs::path& jf : regCandidates) {
            std::ifstream sj(jf);
            if (!sj) continue;
            std::string t((std::istreambuf_iterator<char>(sj)), std::istreambuf_iterator<char>());
            const Json j = Json::parse(t, nullptr, false);
            if (j.is_discarded() || !j.contains("ICD")) continue;
            const Json& icdJ = j["ICD"];
            if (!icdJ.contains("api_version") || !icdJ["api_version"].is_string()) continue;
            const std::string lp =
                icdJ.contains("library_path") && icdJ["library_path"].is_string()
                    ? icdJ["library_path"].get<std::string>()
                    : std::string();
            if (lp.find("MoltenVK") == std::string::npos) continue; // 别家 ICD 清单不收
            apiVer = icdJ["api_version"].get<std::string>();
            apiVerSrc = "注册位 " + jf.string();
            break;
        }
        if (apiVer.empty()) {
            // ② 包内 dylib 实装探测（局部 Vulkan ABI 三件签名跨版本稳定，零
            //    vulkan-headers 新依赖；ad-hoc 签名本机加载合法）
            using VkResult = int32_t;
            using VkInstance = void*;
            using PFN_GetProc = void* (*)(VkInstance, const char*);
            using PFN_EnumVer = VkResult (*)(uint32_t*);
            constexpr VkResult kVkSuccess = 0;
            if (void* h = dlopen((out / "libMoltenVK.dylib").c_str(), RTLD_LAZY | RTLD_LOCAL)) {
                if (PFN_GetProc gp =
                        reinterpret_cast<PFN_GetProc>(dlsym(h, "vkGetInstanceProcAddr"))) {
                    if (PFN_EnumVer ev = reinterpret_cast<PFN_EnumVer>(
                            gp(nullptr, "vkEnumerateInstanceVersion"))) {
                        uint32_t v = 0;
                        if (ev(&v) == kVkSuccess && v != 0) {
                            char buf[32];
                            std::snprintf(buf, sizeof(buf), "%u.%u.%u", v >> 22,
                                          (v >> 12) & 0x3FFu, v & 0xFFFu);
                            apiVer = buf;
                            apiVerSrc = "包内 dylib 实装探测";
                        }
                    }
                }
                dlclose(h);
            }
        }
        if (apiVer.empty()) {
            apiVer = "1.1.0"; // ③ 保守兜底（1.1 = MoltenVK 全系支持基线；虚高值才致拒载）
            apiVerSrc = "保守兜底";
            std::printf("[lemon-packager] WARN ICD api_version 注册位/实装探测两路全空——"
                        "写保守 1.1.0（出包不阻塞，D6-2）\n");
        }
        std::printf("[lemon-packager] ICD api_version = %s（%s）\n", apiVer.c_str(),
                    apiVerSrc.c_str());
        std::ofstream icd(out / "MoltenVK_icd.json", std::ios::trunc);
        icd << "{\n  \"file_format_version\": \"1.0.0\",\n  \"ICD\": {\n"
            << "    \"library_path\": \"libMoltenVK.dylib\",\n"
            << "    \"api_version\": \"" << apiVer << "\",\n"
            << "    \"is_portability_driver\": true\n  }\n}\n";
        Record(out / "MoltenVK_icd.json");
    }
    std::printf("[lemon-packager] 闭包：dylib %u 件%s\n", (unsigned)bundle.size(),
                moltenVk.empty() ? "（MoltenVK 未收——干净机将无 ICD）" : " + MoltenVK ICD");
    if (g_errors) return 1;
#endif

    // ---- 4. runtime/（dotnet publish self-contained；类库拒自含 → 合成宿主工程）----
    const fs::path hostDir = fs::temp_directory_path(ec) /
                             ("lemon-pkg-host-" + std::to_string(lemon::CurrentProcessId()));
    fs::create_directories(hostDir, ec);
    {
        std::ofstream cs(hostDir / "Host.csproj", std::ios::trunc);
        cs << "<Project Sdk=\"Microsoft.NET.Sdk\">\n"
           << "  <!-- lemon-packager 合成宿主（M7a 批⑤）：Game.csproj 是类库，dotnet "
              "publish 的 self-contained 开关拒非 Exe 工程。宿主只为携带 runtime 树与"
              "单源解析（ProjectReference 指 Game、Reference 指 Lemon.Entry 构建树"
              "产物）。宿主产物三件随后剪除，native 侧入口仍是 Lemon.Entry。 -->\n"
           << "  <PropertyGroup>\n"
           << "    <TargetFramework>net10.0</TargetFramework>\n"
           << "    <OutputType>Exe</OutputType>\n"
           << "    <AssemblyName>Host</AssemblyName>\n"
           << "    <Nullable>disable</Nullable>\n"
           << "  </PropertyGroup>\n"
           << "  <ItemGroup>\n"
           << "    <ProjectReference Include=\"" << gameCsproj.string()
           << "\" />\n"
           << "    <Reference Include=\"Lemon.Entry\">\n"
           << "      <HintPath>" << (buildScriptDir / "Lemon.Entry.dll").string()
           << "</HintPath>\n"
           << "    </Reference>\n"
           << "  </ItemGroup>\n"
           << "</Project>\n";
        std::ofstream pm(hostDir / "Program.cs", std::ios::trunc);
        pm << "internal static class Program { static void Main() {} }\n";
    }
    const CmdResult pub = Run("dotnet publish " + Quote(hostDir / "Host.csproj") +
                              " -c Release -r " + rid + " --self-contained -o " +
                              Quote(out / "runtime"));
    if (pub.rc != 0) {
        Err("dotnet publish 失败（输出见上）");
        std::printf("%s", pub.out.c_str());
        return 1;
    }
    fs::remove_all(hostDir, ec);
    const fs::path rt = out / "runtime";
    if (!fs::is_regular_file(rt / "Host.runtimeconfig.json", ec) ||
        !fs::is_regular_file(rt / "Lemon.Entry.dll", ec) ||
        !fs::is_regular_file(rt / "Game.dll", ec)) {
        Err("publish 产物缺关键件（Host.runtimeconfig.json/Lemon.Entry.dll/Game.dll）");
        return 1;
    }
    // 自含式 runtimeconfig 落 GameEntry 消费名（hostfxr 以 config 所在目录为 app
    // base 找 hostpolicy——平铺产物即自含布局；CoreCLRHost 批⑤ 平铺形态命中）
    CopyFileTo(rt / "Host.runtimeconfig.json", rt / "Lemon.Entry.runtimeconfig.json");
    // 批⑮ #100：剪除清单补 Host.runtimeconfig.json（副本已留 Lemon.Entry.*，
    // 原件无消费者；/runtime 全豁免清单对账抓不到 → 死文件留包）
    for (const char* prune : {"Host", "Host.exe", "Host.dll", "Host.pdb", "Host.deps.json",
                              "Host.runtimeconfig.json"})
        fs::remove(rt / prune, ec); // 宿主可执行/产物剪除（native 入口仍是 Lemon.Entry；
                                    // Host.exe = win publish 形态，review 实锤④）
    std::printf("[lemon-packager] runtime/：dotnet publish self-contained（%s）落位\n",
                rid.c_str());

    // ---- 5. data/（项目直拷 + 预生成件）----
    const fs::path data = out / "data";
    // sprite 源排除集（批⑥：链路全走 LAT1——源 PNG/JPG 不入包。**.meta 保留**：
    // 网格切片几何（gridCols/cellW）与 guid 的真源在 .meta，运行时 LoadFromManifest
    // 依赖包内 .meta 读入几何——验收热修 2026-10-05，连 .meta 一起排除会让切片
    // 动画精灵全部不渲染；未索引散件不在集内照拷，死重无害）
    std::unordered_set<std::string> skipSpriteRel;
    for (const lemon::assets::IndexedEntry& e : index.Entries()) {
        if (e.type != lemon::assets::AssetType::Sprite) continue;
        skipSpriteRel.insert(e.relPath);
    }
    CopyTree(project, data, {".lemon", ".git"}, skipSpriteRel);
    if (g_errors) return 1;
    fs::create_directories(data / ".lemon" / "bin", ec);
    // Game.deps.json 宽容拷贝：publish 树里 deps 记账在宿主名下（已剪除）——
    // Game.dll 依赖走 app base 平铺探测（Lemon.SDK 同目录），不消费其 deps.json
    for (const char* f : {"Game.dll", "Game.deps.json", "Lemon.SDK.dll"}) {
        std::error_code lec;
        if (fs::is_regular_file(rt / f, lec)) CopyFileTo(rt / f, data / ".lemon" / "bin" / f);
        else if (std::strcmp(f, "Game.deps.json") != 0) {
            Err(std::string("publish 产物缺 ") + f + "（runtime/ 内应有）");
            return 1;
        }
    }
    // 音频现烤（AudioMount 同路径 <root>/.lemon/baked/audio/<guidhex>.baked——
    // mtime 新鲜则运行时零分支;loop 参数自 .meta importer（AssetIndex 读入面））
    uint32_t baked = 0;
    fs::create_directories(data / ".lemon" / "baked" / "audio", ec);
    for (const lemon::assets::IndexedEntry& e : index.Entries()) {
        if (e.type != lemon::assets::AssetType::Audio) continue;
        char hex[17];
        std::snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)e.guid);
        const fs::path dst = data / ".lemon" / "baked" / "audio" / (std::string(hex) + ".baked");
        if (lemon::audio::BakeAudioFile(index.AbsolutePath(e).c_str(), dst.string().c_str(),
                                        e.audioLoopStart, e.audioLoopEnd)) {
            Record(dst);
            ++baked;
        } else
            Err("音频烤制失败：" + e.relPath);
    }
    // 字体现烤（M7c 批①：FontBakedPath 同路径 <root>/.lemon/baked/fonts/——参数自
    // .meta importer（AssetIndex 读入面），fxFont 页装载在 GameEntry）
    uint32_t fonts = 0;
    fs::create_directories(data / ".lemon" / "baked" / "fonts", ec);
    for (const lemon::assets::IndexedEntry& e : index.Entries()) {
        if (e.type != lemon::assets::AssetType::Font) continue;
        char hex[17];
        std::snprintf(hex, sizeof(hex), "%016llx", (unsigned long long)e.guid);
        const fs::path dst = data / ".lemon" / "baked" / "fonts" / (std::string(hex) + ".baked");
        if (lemon::assets::BakeFontFile(index.AbsolutePath(e).c_str(), dst.string().c_str(),
                                        e.FontBake())) {
            Record(dst);
            ++fonts;
        } else
            Err("字体烤制失败：" + e.relPath);
    }
    // 图集现烤（批⑥ LAT1）：sprite 全量 → 装箱页 → data/.lemon/baked/atlas/
    // atlas.baked（GameEntry 探测在场即走 LAT1 链路；无 sprite 项目合法跳过）
    lemon::assets::AtlasBakeStats atlasStats;
    if (lemon::assets::BakeProjectAtlas(index, (data / lemon::assets::kBakedAtlasRelPath).string(),
                                         atlasStats)) {
        Record(data / lemon::assets::kBakedAtlasRelPath);
    } else if (atlasStats.sprites > 0) {
        Err("图集烤制失败（精灵 " + std::to_string(atlasStats.sprites) + "）");
        return 1;
    }
#ifndef LEMON_ENGINE_FONT_DIR
    Err("lemon-packager 未携带 LEMON_ENGINE_FONT_DIR（构建配置缺失）");
    return 1;
#else
    fs::create_directories(data / "Fonts", ec);
    CopyFileTo(fs::path(LEMON_ENGINE_FONT_DIR) / "NotoSansSC-Regular.otf",
               data / "Fonts" / "NotoSansSC-Regular.otf");
    CopyFileTo(fs::path(LEMON_ENGINE_FONT_DIR) / "OFL.txt", data / "Fonts" / "OFL.txt"); // OFL 随包义务
#endif
    // ---- 5b. 包完整性清单（M7b 批②；ADR-022 D5）----
    // data/ 全收件（g_written 记账，含直拷/.meta/baked/bin/Fonts）逐件 FNV1a64 →
    // manifest.pkg.json files[]，运行时 VerifyPkgIntegrity 启动对账。清单自身不
    // 入列（锚文件不自哈希）；g_written 与包内实件 ⊆/⊇ 由下方自检对账保证——
    // files[] 覆盖 = data/ 全树。exe/dylib/runtime 闭包不进 v1 校验域（批文件 §0：
    // 二进制闭包损坏 = 起不来（响亮自然失败），资产损坏 = 静默坏画面才是本批要抓的）。
    const std::string dataRootStr = fs::absolute(data, ec).generic_string();
    std::vector<lemon::assets::PkgFileHash> pkgFiles;
    for (const std::string& p : g_written) {
        if (p.rfind(dataRootStr + "/", 0) != 0) continue; // 只收 data/ 树
        lemon::assets::PkgFileHash h;
        h.relPath = p.substr(dataRootStr.size() + 1);
        if (h.relPath == ".lemon/manifest.pkg.json") continue; // 锚不自哈希
        if (!lemon::assets::HashFileFnv1a64(p.c_str(), h.fnv1a64, h.bytes)) {
            Err("完整性哈希失败（不可读）：" + p);
            continue;
        }
        pkgFiles.push_back(std::move(h));
    }
    if (!g_errors) {
        const fs::path manifest = data / ".lemon" / "manifest.pkg.json";
        if (!index.ExportManifest(manifest.string(), pkgFiles))
            Err("manifest.pkg.json 导出失败（含完整性清单）");
        else
            Record(manifest); // 自检清单对账面（实走 ⊆ 记账——不记 = extra 假红）
    }
    std::printf("[lemon-packager] data/：直拷 + Game.dll + 烤制 %u + 字体 %u + 图集 %u/%u"
                "（页/精灵）+ manifest.pkg.json（完整性 %u 件）\n",
                baked, fonts, atlasStats.pages, atlasStats.sprites, (unsigned)pkgFiles.size());
    if (g_errors) return 1;

    // ---- 6. 自检（依赖闭环 + 关键件 + 清单对账；mac=otool/rpath，win=PE import）----
    uint32_t closureMiss = 0;
#if defined(_WIN32)
    std::vector<fs::path> pes{out / "lemon-game.exe"};
    for (const auto& [low, real] : bundle) pes.push_back(out / real.filename());
    for (const fs::path& m : pes) {
        std::string perr;
        const std::vector<std::string> deps = lemon::pkg::PeImportDlls(m, perr);
        if (!perr.empty()) {
            Err("PE 解析失败（自检）：" + m.filename().string() + "（" + perr + "）");
            ++closureMiss;
            continue;
        }
        for (const std::string& dep : deps) {
            if (IsSystemDllWin(dep)) continue;
            if (!fs::is_regular_file(out / dep, ec)) {
                Err("闭包缺口：" + m.filename().string() + " -> " + dep);
                ++closureMiss;
            }
        }
    }
#else
    std::vector<fs::path> machos{out / "lemon-game"};
    for (const auto& [name, real] : bundle) machos.push_back(out / name);
    for (const fs::path& m : machos) {
        for (const std::string& dep : OtoolDeps(m)) {
            if (IsSystemDep(dep)) continue;
            if (dep.rfind("@rpath/", 0) != 0 || !fs::is_regular_file(out / BaseName(dep), ec)) {
                Err("闭包缺口：" + m.filename().string() + " -> " + dep);
                ++closureMiss;
            }
        }
        // rpath 卫生自检：非 @loader_path 残留 = 构建机路径泄漏（遮蔽风险）；
        // 豁免 kAppBundleRpath（.app 双形态第二合法位，批④）
        for (const std::string& rp : RpathsOf(m))
            if (rp != "@loader_path" && rp != kAppBundleRpath) {
                Err("rpath 残留：" + m.filename().string() + " -> " + rp);
                ++closureMiss;
            }
    }
#endif
    uint32_t essentialMiss = 0;
#if defined(_WIN32)
    // win 关键件：self-contained publish 平铺 hostfxr/hostpolicy/coreclr；无 MoltenVK
    // （ICD 归显卡驱动注册表发现）；vulkan-1.dll 闭包在场 = 干净机可跑前提
    for (const fs::path& need :
         {rt / "hostfxr.dll", rt / "hostpolicy.dll", rt / "coreclr.dll", rt / "Lemon.Entry.dll",
          rt / "Lemon.Entry.runtimeconfig.json", rt / "Game.dll", rt / "Lemon.SDK.dll",
          data / "project.lemon", data / entryScene, data / ".lemon" / "bin" / "Game.dll",
          data / ".lemon" / "manifest.pkg.json", data / "Fonts" / "NotoSansSC-Regular.otf",
          out / "vulkan-1.dll", out / "lemon-game.exe"})
        if (!fs::is_regular_file(need, ec)) {
            Err("关键件缺失：" + fs::relative(need, out, ec).string());
            ++essentialMiss;
        }
#else
    for (const fs::path& need :
         {rt / "libhostfxr.dylib", rt / "libhostpolicy.dylib", rt / "Lemon.Entry.dll",
          rt / "Lemon.Entry.runtimeconfig.json", rt / "Game.dll", rt / "Lemon.SDK.dll",
          data / "project.lemon", data / entryScene, data / ".lemon" / "bin" / "Game.dll",
          data / ".lemon" / "manifest.pkg.json", data / "Fonts" / "NotoSansSC-Regular.otf",
          out / "MoltenVK_icd.json", out / "libMoltenVK.dylib"})
        if (!fs::is_regular_file(need, ec)) {
            Err("关键件缺失：" + fs::relative(need, out, ec).string());
            ++essentialMiss;
        }
#endif
    if (atlasStats.pages > 0 &&
        !fs::is_regular_file(data / lemon::assets::kBakedAtlasRelPath, ec)) {
        Err("关键件缺失：data/.lemon/baked/atlas/atlas.baked（烤制记账在场但包内缺失）");
        ++essentialMiss;
    }
    // 清单对账：记账 ⊆ 实走；publish 树（runtime/）外零多出
    uint32_t inventoryMiss = 0, extra = 0;
    std::set<std::string> actual;
    uint64_t bytes = 0;
    for (auto it = fs::recursive_directory_iterator(out, ec); it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (ec || !it->is_regular_file(ec)) continue;
        const std::string p = fs::absolute(it->path()).generic_string();
        actual.insert(p);
        bytes += (uint64_t)it->file_size(ec);
    }
    for (const std::string& p : g_written)
        if (!actual.count(p)) {
            Err("记账文件不在包内：" + p);
            ++inventoryMiss;
        }
    for (const std::string& p : actual) {
        const std::string rel = p.substr(out.generic_string().size());
        if (rel.rfind("/runtime", 0) == 0 || rel.find("/runtime/") == 0) continue;
        if (!g_written.count(p)) {
            Err("包内多出未记账文件：" + p);
            ++extra;
        }
    }
    const bool ok = g_errors == 0;
    // ---- 7. zip 分发形态（M7b 批③；ADR-022 D4-A）----
    // 只压过检的包（ok 才进）；失败走 Err 计入 g_errors → 下行 RESULT 同步 FAIL
    // （单一结论行口径不破）。零新依赖：外呼本机工具（mac=zip / win=bsdtar，
    // Win10 1803+ 系统件），缺席 = RunOk 红字 rc=1 响亮失败。zip 内容根 = out
    // 目录名单顶层（解压不散一地）；mac exec 位随外部属性保真（unzip 还原 +x），
    // ad-hoc 签名在 Mach-O 字节内容器不扰。
    if (ok && zipOut) {
        const std::string zipName = out.filename().string() + ".zip";
        const fs::path zipPath = out.parent_path() / zipName;
        std::error_code zec;
        if (fs::exists(zipPath, zec)) {
            if (!force) {
                Err("--zip 目标已存在（zip update 模式会留陈旧条目——--force 先删再压）：" +
                    zipPath.string());
            } else {
                fs::remove(zipPath, zec); // --force = 先删再压（与出包根整删同语义）
            }
        }
        if (g_errors == 0) {
#if defined(_WIN32)
            // bsdtar：-a 按扩展名选容器（.zip → zip 格式）；cd /d = cmd.exe 跨盘符
            const std::string cmd = "cd /d " + Quote(out.parent_path()) + " && tar -a -c -f " +
                                    Quote(zipName) + " " + Quote(out.filename());
#else
            // -X 剥 uid/gid extra 字段（跨机分发卫生）；deflate 缺省级 = 分发常态
            const std::string cmd = "cd " + Quote(out.parent_path()) + " && zip -r -q -X " +
                                    Quote(zipName) + " " + Quote(out.filename());
#endif
            if (RunOk(cmd, "zip 打包") && fs::is_regular_file(zipPath, zec)) {
                const uint64_t zbytes = (uint64_t)fs::file_size(zipPath, zec);
                std::printf("[lemon-packager] zip: %s（%llu 件 %lluMiB 压缩后 => OK）\n",
                            zipPath.string().c_str(), (unsigned long long)actual.size(),
                            (unsigned long long)(zbytes >> 20));
            } else {
                Err("zip 产物缺失/不可读：" + zipPath.string());
            }
        }
    }
    // ---- 8. mac .app bundle（M7b 批④；ADR-022 D6）----
    // 只对过检包组装（zip 同款口径）；失败走 Err 计入 g_errors → RESULT 同步 FAIL
    // （单一结论行口径不破）。win 侧 --app 已在 CLI 段红字拒收（#if 双保险）。
    if (ok && appOut) {
#if !defined(_WIN32)
        WriteAppBundle(out, pf.name, force, bundle);
#endif
    }
    std::printf(
        "[lemon-packager] RESULT pkg-selfcheck: files=%llu bytes=%lluMiB dylibs=%u baked=%u "
        "manifest=%u hashFiles=%u atlasPages=%u atlasSprites=%u closureMiss=%u "
        "essentialMiss=%u inventoryMiss=%u extra=%u => %s\n",
        (unsigned long long)actual.size(), bytes >> 20, (unsigned)bundle.size(), baked,
        (unsigned)index.Entries().size(), (unsigned)pkgFiles.size(), atlasStats.pages,
        atlasStats.sprites, closureMiss, essentialMiss, inventoryMiss, extra,
        g_errors == 0 ? "OK" : "FAIL"); // zip 步失败（Err 计入）也在此现形——单一结论行
    return g_errors == 0 ? 0 : 1;
}
