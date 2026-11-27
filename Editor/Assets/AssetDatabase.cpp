// Lemon 编辑器 — 资产数据库实现（GUID/.meta/manifest/体检；06 §2）
// nlohmann/json 只进本 .cpp。FNV-1a 内容哈希（非加密——只做变更检测）。
#include "Assets/AssetDatabase.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <unordered_set>

#include <nlohmann/json.hpp>

#include "Core/FileOps.h"
#include "Core/Guid.h"
#include "Core/Log.h"
#include "Assets/ScanPolicy.h" // 批⑭ #69：扫描排除表单源（FileWatcher 同走本表）
#include "Assets/TableAsset.h" // ParseCsv/TableToJson（CSV 导入转换；M7a 批② 引擎件）
#include "Tooling/ItemModel.h" // M11 批③：文件名校验 / 自动编号（新建文件夹、文件夹改名）

namespace lemon::editor {
namespace fs = std::filesystem;
using Json = nlohmann::json;

std::string AssetEntry::FileName() const {
    size_t s = relPath.find_last_of('/');
    return s == std::string::npos ? relPath : relPath.substr(s + 1);
}

std::string AssetEntry::Dir() const {
    size_t s = relPath.find_last_of('/');
    return s == std::string::npos ? std::string() : relPath.substr(0, s);
}

// ---------------------------------------------------------------- 查询 ----
// 批⑭ #35：两条查询原为 entries_ 线性扫，被 Rescan 逐文件循环调用 = O(n²)
//（watcher 500ms 轮询每次保存都触发，UI 线程）。索引在 Rescan/Rename 变更点
// 维护（增量 + 整体重建），语义与线性扫描逐点同构：
//   * guidIdx_ 不含 missing 过滤——原线性对 missing 态照样命中（调用方自查）；
//   * spriteIdIdx_ 命中后核 missing（原线性跳过 missing 找后继——号只增不减，
//     missing 条目占住的 id 无活条目可复用，行为等价）；
//   * 键重复时首见者胜 = 线性「首个匹配」（RebuildIndexes 按排序后序 emplace）。
const AssetEntry* AssetDatabase::FindByGuid(uint64_t guid) const {
    const auto it = guidIdx_.find(guid);
    return it != guidIdx_.end() ? &entries_[it->second] : nullptr;
}

const AssetEntry* AssetDatabase::FindByPath(const std::string& relPath) const {
    for (const auto& e : entries_)
        if (e.relPath == relPath) return &e;
    return nullptr;
}

const AssetEntry* AssetDatabase::FindByPathFold(const std::string& relPath) const {
    // ASCII 折叠比较（M8 批⑬）：项目既有 tables/ 目录大小写不一（svr-test =
    // "Assets/tables"，注册表契约路径 = "Assets/Tables/…"），macOS/Windows 文件
    // 系统本不敏感——寻址跟随，Linux 移植矩阵项
    const auto fold = [](char c) -> char {
        return (char)(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c);
    };
    const auto eqFold = [&](const std::string& a, const std::string& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (fold(a[i]) != fold(b[i])) return false;
        return true;
    };
    for (const auto& e : entries_)
        if (!e.missing && eqFold(e.relPath, relPath)) return &e;
    return nullptr;
}

const AssetEntry* AssetDatabase::FindBySpriteId(uint32_t spriteId) const {
    if (spriteId == 0) return nullptr;
    const auto it = spriteIdIdx_.find(spriteId);
    if (it == spriteIdIdx_.end()) return nullptr;
    const AssetEntry& e = entries_[it->second];
    if (e.missing) return nullptr; // #89：与 FindClipByLowId/EntriesInDir 同口径——Remove()
                                   // 后到下轮 Rescan 前的同帧窗口不再报"已登记"
    return &e;
}

bool AssetDatabase::SpriteIdRegistered(uint32_t spriteId) const {
    if (spriteId == 0) return false;
    for (const auto& e : entries_) {
        if (e.missing) continue; // #89：同上
        if (e.spriteId == spriteId) return true;
        if (e.sliceCount > 0 && spriteId >= e.sliceBase &&
            spriteId < e.sliceBase + e.sliceCount) // 切片连号区间（模板场景引 cell 号）
            return true;
    }
    return false;
}

const AssetEntry* AssetDatabase::FindClipByLowId(uint32_t lowId) const {
    if (lowId == 0) return nullptr;
    for (const auto& e : entries_) {
        if (e.missing || e.type != AssetType::Clip) continue;
        if ((uint32_t)e.guid == lowId) return &e;
    }
    return nullptr;
}

// 批⑫ #33：两个目录/成员查询按 dataEpoch_ 世代缓存——AssetBrowser 每帧两调
//（OnGui Directories + EntriesInDir），原为全量线性扫 + 每帧 vector 分配；缓存
// 在首个查询帧一次构建，Rescan/Rename/Remove 自增世代后整体重建（成员关系才
// 动世代；meta 参数类字段变更不影响目录/成员关系）
void AssetDatabase::InvalidateQueryCache() const {
    if (queryEpoch_ == dataEpoch_) return;
    queryEpoch_ = dataEpoch_;
    dirsCache_.clear();
    dirEntriesCache_.clear();
}

const std::vector<const AssetEntry*>& AssetDatabase::EntriesInDir(
    const std::string& dirPrefix) const {
    InvalidateQueryCache();
    auto it = dirEntriesCache_.find(dirPrefix);
    if (it != dirEntriesCache_.end()) return it->second;
    std::vector<const AssetEntry*> out;
    const std::string prefix = dirPrefix.empty() ? "" : dirPrefix + "/";
    for (const auto& e : entries_) {
        if (e.missing) continue;
        if (e.relPath.size() <= prefix.size()) continue;
        if (e.relPath.compare(0, prefix.size(), prefix) != 0) continue;
        if (e.relPath.find('/', prefix.size()) != std::string::npos) continue; // 子目录
        out.push_back(&e);
    }
    return dirEntriesCache_.emplace(dirPrefix, std::move(out)).first->second;
}

const std::vector<std::string>& AssetDatabase::Directories() const {
    InvalidateQueryCache();
    if (!dirsCache_.empty()) return dirsCache_;
    std::vector<std::string> dirs{""};
    // M11 批③（ADR-024 D11）：实盘目录在前（含空目录）；条目所在目录并集兜住
    //「文件夹操作后、下轮 Rescan 前」的新目录
    dirs.insert(dirs.end(), scannedDirs_.begin(), scannedDirs_.end());
    for (const auto& e : entries_) {
        if (e.missing) continue;
        std::string d = e.Dir();
        while (!d.empty()) {
            dirs.push_back(d);
            size_t s = d.find_last_of('/');
            d = s == std::string::npos ? "" : d.substr(0, s);
        }
    }
    std::sort(dirs.begin() + 1, dirs.end());
    dirs.erase(std::unique(dirs.begin() + 1, dirs.end()), dirs.end());
    dirsCache_ = std::move(dirs);
    return dirsCache_;
}

uint32_t AssetDatabase::SpriteAssetCount() const {
    uint32_t n = 0;
    for (const auto& e : entries_)
        if (!e.missing && e.type == AssetType::Sprite) ++n;
    return n;
}

std::string AssetDatabase::AssetsRoot() const { return root_ + "/Assets"; }

uint64_t AssetDatabase::HashFile(const std::string& absPath) {
    std::ifstream f(absPath, std::ios::binary);
    if (!f) return 0;
    uint64_t h = 1469598103934665603ull; // FNV-1a 64 offset basis
    char buf[16384];
    while (f.read(buf, sizeof(buf)) || f.gcount() > 0) {
        std::streamsize n = f.gcount();
        for (std::streamsize i = 0; i < n; ++i) {
            h ^= (uint64_t)(uint8_t)buf[i];
            h *= 1099511628211ull;
        }
        if (!f) break;
    }
    return h;
}

// ---------------------------------------------------------------- meta ----
// importer 段（06 §2.1）网格切片声明（M5 批③）：
//   "importer": { "slice": "grid", "cell": [16, 32], "frames": [9, 1] }
// frames 由作者显式声明（yami .anim hframes/vframes 同款）——DB 零解码即可记账
// （Rescan 分配连号块）；像素整除/越界校验归 AssetGpuCache（解码侧）。
// 音频 importer 段（M6c 批①，ADR-015）："loop":[起,止(秒)]（0/0 = 全曲）+
// "preload":bool。与网格切片同款口径：每次重扫重读，热改 meta 即生效（下次烤制消费）。
static void ParseAudioImporter(const Json& doc, AssetEntry& e) {
    e.audioLoopStart = e.audioLoopEnd = 0.0f;
    e.audioPreload = false;
    e.audioRetriggerCd = -1.0f;
    e.audioVoiceCap = 0;
    e.audioPitchJitter = -1.0f;
    auto it = doc.find("importer");
    if (it == doc.end() || !it->is_object()) return;
    const Json& imp = *it;
    if (auto loop = imp.find("loop"); loop != imp.end() && loop->is_array() && loop->size() == 2) {
        const Json& a = (*loop)[0];
        const Json& b = (*loop)[1];
        if (a.is_number() && b.is_number()) {
            const double x = a.get<double>(), y = b.get<double>();
            if (x >= 0 && y >= x) {
                e.audioLoopStart = (float)x;
                e.audioLoopEnd = (float)y;
            }
        }
    }
    if (auto pre = imp.find("preload"); pre != imp.end() && pre->is_boolean())
        e.audioPreload = pre->get<bool>();
    // 听感覆写三件（M7c 批②）：域上界单源（kFxRetriggerMaxSec/kFxPitchJitterMax/
    // kMaxVoices——引擎 SanitizeFx 同引）；坏值 = 继承（宽容，不红字——与 loop 同款）
    if (auto cd = imp.find("retrigger"); cd != imp.end() && cd->is_number()) {
        const double v = cd->get<double>();
        if (v >= 0.0 && v <= audio::kFxRetriggerMaxSec) e.audioRetriggerCd = (float)v;
    }
    if (auto cap = imp.find("voiceCap"); cap != imp.end() && cap->is_number_unsigned()) {
        const uint64_t v = cap->get<uint64_t>();
        if (v >= 1 && v <= audio::kMaxVoices) e.audioVoiceCap = (int32_t)v;
    }
    if (auto pj = imp.find("pitchJitter"); pj != imp.end() && pj->is_number()) {
        const double v = pj->get<double>();
        if (v >= 0.0 && v <= audio::kFxPitchJitterMax) e.audioPitchJitter = (float)v;
    }
}

// 字体 importer 段（M7c 批①）：`"charset":"词表…" + "size":24 + "outline":[1,"ff202020"]`。
// 音频同款口径：每次重扫重读，热改 meta 即生效（BakeStale 头对比抓变更触发重烘）
static void ParseFontImporter(const Json& doc, AssetEntry& e) {
    e.fontCharset.clear();
    e.fontPx = 24;
    e.fontOutlinePx = 0;
    e.fontOutlineColor = 0xFF202020u;
    auto it = doc.find("importer");
    if (it == doc.end() || !it->is_object()) return;
    const Json& imp = *it;
    if (auto cs = imp.find("charset"); cs != imp.end() && cs->is_string())
        e.fontCharset = cs->get<std::string>();
    if (auto sz = imp.find("size"); sz != imp.end() && sz->is_number_unsigned()) {
        const uint64_t v = sz->get<uint64_t>();
        if (v >= 8 && v <= 128) e.fontPx = (uint16_t)v; // 防荒谬声明
    }
    if (auto ol = imp.find("outline"); ol != imp.end() && ol->is_array() && ol->size() == 2) {
        const Json& px = (*ol)[0];
        const Json& col = (*ol)[1];
        if (px.is_number_unsigned()) {
            const uint64_t v = px.get<uint64_t>();
            if (v <= 8) e.fontOutlinePx = (uint8_t)v; // 描边 >8px 无视觉意义还炸页
        }
        if (col.is_string()) {
            const uint64_t c = std::stoull(col.get<std::string>(), nullptr, 16);
            e.fontOutlineColor = (uint32_t)c;
        }
    }
}

static void ParseGridImporter(const Json& doc, AssetEntry& e) {
    e.cellW = e.cellH = e.gridCols = e.gridRows = 0;
    auto it = doc.find("importer");
    if (it == doc.end() || !it->is_object()) return;
    const Json& imp = *it;
    const auto slice = imp.find("slice");
    if (slice == imp.end() || !slice->is_string() || *slice != "grid") return;
    struct V2 {
        uint16_t x, y;
    };
    auto readPair = [&imp](const char* key, V2& out) {
        auto p = imp.find(key);
        if (p == imp.end() || !p->is_array() || p->size() != 2) return false;
        const Json& a = (*p)[0];
        const Json& b = (*p)[1];
        if (!a.is_number() || !b.is_number()) return false;
        const double x = a.get<double>(), y = b.get<double>();
        if (x < 1 || x > 65535 || y < 1 || y > 65535) return false;
        out = {(uint16_t)x, (uint16_t)y};
        return true;
    };
    V2 cell{0, 0}, frames{0, 0};
    if (!readPair("cell", cell) || !readPair("frames", frames)) {
        LEMON_WARN("importer 网格段不完整（需 slice/cell/frames），按全幅处理：%s",
                   e.relPath.c_str());
        return;
    }
    e.cellW = cell.x;
    e.cellH = cell.y;
    e.gridCols = frames.x;
    e.gridRows = frames.y;
    if ((uint32_t)e.gridCols * e.gridRows > 4096) { // 防荒谬声明（16k px 页上限量级）
        LEMON_WARN("importer 网格超限（%u×%u > 4096 切片），按全幅处理：%s",
                   (unsigned)e.gridCols, (unsigned)e.gridRows, e.relPath.c_str());
        e.cellW = e.cellH = e.gridCols = e.gridRows = 0;
    }
}

// 运行时按"资产 GUID 低 32 位"索引的类型域（03 §69 组件 schema 恒 uint32：
// prefabId/clipId/controllerId/表 id；EditorContext BuildPlay*Cache 映射约定）。
// 域内两资产低 32 位同值 = 后登记者静默丢映射（2026-10-01 svr-test Player/Mob
// 手工"前缀+小序号"guid 家族实证，DevLog 同日条目）。
static bool IsLow32Keyed(AssetType t) {
    switch (t) {
    case AssetType::Prefab:
    case AssetType::Clip:
    case AssetType::AnimSet:
    case AssetType::Controller:
    case AssetType::Table: return true;
    default: return false;
    }
}

uint64_t AssetDatabase::GenerateUniqueGuid(AssetType type) const {
    // 批⑭ #35：查重走哈希索引（原 entries_ 线性扫——fresh 项目逐文件发号
    // O(n²)；索引键集在 Rescan 增量段/冲突重发窗口与 entries_ 同步，见下方注释）
    for (;;) {
        const uint64_t g = GenerateGuid();
        if (g == 0) continue; // 0 = "无 guid"哨兵，不发
        if (guidIdx_.count(g) != 0) continue;
        if (low32Idx_.count(((uint64_t)type << 32) | (uint32_t)g) != 0) continue;
        return g;
    }
}

// 批⑭ #35：索引维护（增量段/整体重建；维护点 = Rescan 建表与排序后、Rename
// 排序后）。索引只存 entries_ 下标——push_back 挪动底层存储不换位次；sort 置换
// 元素后才需整体重建。
void AssetDatabase::IndexEntry(size_t idx) {
    const AssetEntry& e = entries_[idx];
    if (e.guid != 0) {
        guidIdx_.emplace(e.guid, idx);
        low32Idx_.emplace(((uint64_t)e.type << 32) | (uint32_t)e.guid, idx);
    }
    if (e.spriteId != 0) spriteIdIdx_.emplace(e.spriteId, idx);
}

void AssetDatabase::RebuildIndexes() {
    guidIdx_.clear();
    spriteIdIdx_.clear();
    low32Idx_.clear();
    for (size_t i = 0; i < entries_.size(); ++i) IndexEntry(i);
}

void AssetDatabase::SyncMeta(AssetEntry& e) const {
    const std::string abs = AbsolutePath(e);
    const std::string metaPath = abs + ".meta";

    // 读：guid 优先取档（.meta 随文件走 = 外部移动也能找回）
    bool metaExists = false;
    bool metaHasGuid = false; // 批⑭ #68：档内 guid 可解析（补写门——仅在缺 guid 时补一次）
    Json existing = Json::object(); // 解析成功的原档（补写时整档保留，importer 段不丢）
    if (std::ifstream mf(metaPath, std::ios::binary); mf) {
        metaExists = true;
        std::string text((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
        Json doc = Json::parse(text, nullptr, false);
        if (!doc.is_discarded()) {
            if (doc.is_object()) existing = std::move(doc);
            if (existing.contains("guid")) {
                const Json& g = existing.at("guid");
                uint64_t got = 0;
                if (g.is_string()) got = HexToGuid(g.get<std::string>().c_str());
                else if (g.is_number_unsigned()) got = g.get<uint64_t>();
                if (got != 0) {
                    metaHasGuid = true;
                    if (e.guid == 0) e.guid = got;
                }
            }
            ParseGridImporter(existing, e); // 每次重扫重读（热改 meta 即生效）
            if (e.type == AssetType::Audio) ParseAudioImporter(existing, e);
            if (e.type == AssetType::Font) ParseFontImporter(existing, e);
        }
    }
    if (e.guid == 0) e.guid = GenerateUniqueGuid(e.type);
    if (metaExists && metaHasGuid) return; // 已在档：不重写（500ms 轮询重扫不做写放大）

    // 批⑭ #68：.meta 在但 guid 解不出（坏档/无键/guid=0）——新 guid 原子补写回档。
    // 原实现 metaExists 即提前返回，guid 只落 manifest：按 06 §2.2 医嘱「删 manifest
    // 重开自愈」后无 meta guid 的资产重发新号，旧引用静默断链且孤儿清扫/红字体检
    // 全抓不到——补写让 .meta 重新成为 guid 权威源（解析成功的原档整档保留，只补
    // guid/type/hash；坏档按新建模板重写）。写失败红字可见（与新建路径同款）。
    Json doc = std::move(existing);
    doc["guid"] = GuidToHex(e.guid);
    doc["type"] = AssetTypeName(e.type);
    if (!doc.contains("hash")) doc["hash"] = e.hash;
    if (!doc.contains("importedAt")) doc["importedAt"] = (uint64_t)std::time(nullptr);
    if (!doc.contains("importer")) {
        // 原档已带 importer 段 = 整档保留；新建（或坏档无段）按类型落默认段
        if (e.type == AssetType::Audio) { // 批①：音频默认 importer 段（全曲循环 + 非预载）
            Json imp;
            imp["loop"] = {0.0, 0.0};
            imp["preload"] = false;
            doc["importer"] = imp;
        }
        if (e.type == AssetType::Font) { // M7c 批①：字体默认 importer 段（ASCII 95 无描边）
            Json imp;
            imp["charset"] = "";
            imp["size"] = 24;
            imp["outline"] = {0, "ff202020"};
            doc["importer"] = imp;
        }
    }
    // #33：新建/补写 .meta 走原子替换（同文件 SetGridSlice 的既定纪律）——裸 ofstream
    // trunc 直写在崩溃时留半截 JSON → 解析 discarded → 下一轮重发 guid → 场景
    // spriteGuid/clip 引用静默断链且永不自愈；写失败（磁盘满/权限）红字可见
    const std::string text = doc.dump(2) + "\n";
    if (!WriteFileAtomic(metaPath, text.data(), text.size()))
        LEMON_ERROR(".meta 写入失败（guid %016llx 将于下轮重扫重发）：%s",
                    (unsigned long long)e.guid, metaPath.c_str());
}

// ------------------------------------------------------------ Open/Scan ----
// 扫描排除表已单源 ScanPolicy.h（批⑭ #69——FileWatcher 轮询同走本表，监控范围 =
// 索引范围；原文注释：点开头（.lemon/.git 等）与 obj/bin 任何层级（2026-10-14
// 布局归一后 obj/bin 深藏 Assets/Scripts/ 下，任意层排除仍是主防线）；顶层
// Scenes/Data/Builds 整树排除（场景/数据/出包目录不是资产源）；Game/ 保留为旧
// 布局兜底排除（MigrateLegacyGameDir 迁移失败/未开过的极旧项目））

bool AssetDatabase::OpenProject(const std::string& projectRoot, uint32_t spriteIdBase) {
    // 相对路径入（向导手敲 ./x 等）→ 入库即绝对化：LoadFromAssemblyPath 只收绝对路径，
    // 且 meta/manifest/autosave 全链混用相对路径会随 cwd 漂移（M4.6 实测闪退根因之一）
    std::error_code eca;
    root_ = fs::absolute(projectRoot, eca).generic_string();
    spriteIdBase_ = spriteIdBase;
    nextSpriteId_ = spriteIdBase;
    entries_.clear();
    refCorpusTried_ = false;
    refFiles_.clear(); // 切项目 = 语料全失效（旧项目文件不得复用，#24 缓存随项目走）
    hashCache_.clear(); // #31：哈希缓存同随项目走（防跨项目同路径误命中）
    opened_ = true;

    std::error_code ec;
    fs::create_directories(AssetsRoot(), ec);
    fs::create_directories(root_ + "/Prefabs", ec); // 06 §1 根级 Prefabs/（M4.5 向导统一落位）
    if (!fs::is_directory(AssetsRoot())) {
        LEMON_ERROR("项目目录不可用：%s", root_.c_str());
        return false;
    }

    // manifest 先载（spriteId 记账 + guid/path 对齐）；损坏 = 先试 .bak（M7a 批①
    // M21：上一代拷贝）再弃档重建（红字）。只在启动这一次携带：后续 Rescan 的
    // 稳定性由 entries_ 自身维持。
    // 类型安全读取（2026-09-24 审查 P-13）：语法合法但字段类型不符（"guid": "abc"）
    // 会抛 json::type_error 且调用链无兜底 = std::terminate——逐字段验型，坏条目
    // 跳过（该资产按新号重排，红字可见）而非整进程崩溃。
    const std::string manifestPath = root_ + "/.lemon/manifest.json";
    const auto readAll = [](const std::string& p) {
        std::string t;
        if (std::ifstream f(p, std::ios::binary); f)
            t.assign((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return t;
    };
    const auto loadManifestText = [this](const std::string& text) {
        Json doc = Json::parse(text, nullptr, false);
        if (doc.is_discarded() || !doc.contains("assets") || !doc.at("assets").is_array())
            return false;
        uint32_t badEntries = 0;
        uint64_t v = 0;
        // 读无符号整数字段；键缺失 = 0 通过，类型不符 = false（条目跳过）
        auto readU64 = [&v](const Json& a, const char* key) {
            if (!a.contains(key)) {
                v = 0;
                return true;
            }
            const Json& jv = a.at(key);
            if (!jv.is_number_unsigned()) return false;
            v = jv.get<uint64_t>();
            return true;
        };
        for (const Json& a : doc.at("assets")) {
            if (!a.is_object() || !a.contains("path") || !a.at("path").is_string()) {
                ++badEntries;
                continue;
            }
            CarryInfo info;
            const Json emptySlice = Json::object();
            const Json& sl = a.contains("slice") && a.at("slice").is_object()
                                 ? a.at("slice")
                                 : emptySlice;
            bool ok = readU64(a, "guid");
            info.guid = v;
            ok = ok && readU64(a, "spriteId");
            info.spriteId = (uint32_t)v;
            v = 0; // 守卫读取（键可缺）前清零：短路跳过 readU64 时不得残留上次的值
            ok = ok && (!sl.contains("base") || readU64(sl, "base"));
            info.sliceBase = (uint32_t)v;
            v = 0;
            ok = ok && (!sl.contains("count") || readU64(sl, "count"));
            info.sliceCount = (uint32_t)v;
            if (!ok) {
                ++badEntries;
                continue;
            }
            manifestCarry_[a.at("path").get<std::string>()] = info;
        }
        if (badEntries)
            LEMON_ERROR("manifest.json 有 %u 条字段类型异常（跳过，相关资产号将重排）",
                        badEntries);
        if (doc.contains("nextSpriteId") && doc.at("nextSpriteId").is_number_unsigned()) {
            uint32_t n = doc.at("nextSpriteId").get<uint32_t>();
            if (n > nextSpriteId_) nextSpriteId_ = n;
        } else if (doc.contains("nextSpriteId")) {
            LEMON_ERROR("manifest.json nextSpriteId 类型异常（按新号继续）");
        }
        return true;
    };
    const std::string manifestText = readAll(manifestPath);
    std::error_code mec;
    if (!manifestText.empty() || fs::exists(manifestPath, mec)) {
        if (!loadManifestText(manifestText)) {
            // 主档坏/空 → .bak 兜底（重建 = spriteId 重排 + 场景引用悬空，代价最高）
            const std::string bakText = readAll(manifestPath + ".bak");
            if (!bakText.empty() && loadManifestText(bakText)) {
                LEMON_WARN("manifest.json 损坏/空——已从 .bak 恢复上一代记账"
                           "（spriteId 不重排）；本次保存会刷新主档，无需手动处置");
            } else if (manifestText.empty()) {
                LEMON_ERROR("manifest.json 为空文件——资产记账重建（spriteId 将重排；"
                            "原子写后不应出现，请检查磁盘/外部改动）");
            } else {
                LEMON_ERROR("manifest.json 损坏（.bak 缺席或同样损坏）——资产记账重建"
                            "（spriteId 将重排，已存场景引用可能失效）");
            }
        }
    }

    MigrateLegacyAnimExtensions(); // 资产族复名（2026-10-13）：旧扩展名保 GUID 迁移后再扫

    Rescan();
    manifestCarry_.clear();
    SaveManifest();
    LEMON_LOG("项目资产：%u 条（sprite %u，next id %u，体检红字 %u 条）",
              (uint32_t)entries_.size(), SpriteAssetCount(), nextSpriteId_, healthIssues_);
    return true;
}

// ------------------------------------------------------------ 孤儿清扫 ----
void AssetDatabase::MigrateLegacyAnimExtensions() {
    // 2026-10-13 资产族复名（ADR-013 D2 修订）：.anim→.clip、.override→.ani。
    // 扫描口径与 Rescan 同款（项目根 + SkipDir 排除）。保 GUID：文件与 .meta 同行
    // 改名（.meta 随文件走；"clip"/"animset" type 字符串不变零迁移）——集段引用/
    // prefab/场景 GUID 引用全不断链（CommitSegRename 同款机制）。manifestCarry_
    // 按路径记账 → 键随行重映射（spriteId 不漂移）。目标名已存在（新旧混态项目）
    // = 跳过 + 红字，绝不覆盖。旧扩展名在 TypeOf 已除名——会话中途外部放入的
    // .anim/.override 按通用档处理，重开项目时经本迁移归位。
    if (!opened_) return;
    std::error_code ec;
    std::vector<std::pair<std::string, std::string>> renames; // {旧 rel, 新 rel}
    for (auto it = fs::recursive_directory_iterator(
             root_, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const fs::directory_entry& de = *it;
        if (de.is_directory(ec)) {
            const std::string name = de.path().filename().string();
            std::string relDir = fs::relative(de.path(), root_, ec).generic_string();
            const bool top = !ec && relDir.find('/') == std::string::npos;
            if (ec || (top ? SkipDirTop(name) : SkipDirAny(name)))
                it.disable_recursion_pending();
            continue;
        }
        const std::string name = de.path().filename().string();
        if (name.size() > 5 && name.compare(name.size() - 5, 5, ".meta") == 0) continue;
        const std::string ext = de.path().extension().string();
        std::string to;
        if (ext == ".anim") to = ".clip";
        else if (ext == ".override") to = ".ani";
        else continue;
        const std::string rel = fs::relative(de.path(), root_, ec).generic_string();
        if (ec || rel.empty()) continue;
        renames.push_back({rel, rel.substr(0, rel.size() - ext.size()) + to});
    }
    uint32_t done = 0;
    for (const auto& [oldRel, newRel] : renames) {
        if (fs::exists(root_ + "/" + newRel, ec)) {
            LEMON_ERROR("资产族迁移跳过（目标已存在，防覆盖——请手动处理）：%s → %s",
                        oldRel.c_str(), newRel.c_str());
            continue;
        }
        fs::rename(root_ + "/" + oldRel, root_ + "/" + newRel, ec);
        if (ec) {
            LEMON_ERROR("资产族迁移改名失败（%s）：%s", ec.message().c_str(), oldRel.c_str());
            continue;
        }
        std::error_code mec;
        fs::rename(root_ + "/" + oldRel + ".meta", root_ + "/" + newRel + ".meta", mec);
        if (mec && fs::exists(root_ + "/" + oldRel + ".meta", mec)) {
            // .meta 在却没跟上（权限/被占用）：文件已走、guid 将重排 = 引用断链，
            // 必须红字可见（缺席改名失败 = 正常容忍，不发）
            LEMON_ERROR("资产族迁移 .meta 改名失败（%s → %s）——guid 将重排，"
                        "引用可能断链，请手动改名 .meta",
                        (root_ + "/" + oldRel + ".meta").c_str(),
                        (root_ + "/" + newRel + ".meta").c_str());
        }
        if (auto carry = manifestCarry_.find(oldRel);
            carry != manifestCarry_.end() && manifestCarry_.find(newRel) == manifestCarry_.end()) {
            manifestCarry_[newRel] = carry->second;
            manifestCarry_.erase(carry);
        }
        hashCache_.erase(oldRel); // 旧路径缓存失效（新路径 miss 即重算，无跨路径误命中）
        ++done;
    }
    if (done > 0)
        LEMON_LOG("资产族复名迁移（.anim→.clip / .override→.ani，保 GUID）：本批 %u 项",
                  done);
}

AssetDatabase::OrphanSweepResult AssetDatabase::SweepOrphanMetas() {
    OrphanSweepResult r = SweepOrphanMetasInternal();
    for (const std::string& p : r.cleaned)
        LEMON_LOG("清理孤儿 .meta（源已删且零引用）：%s", p.c_str());
    for (const std::string& p : r.keptReferenced)
        LEMON_ERROR("孤儿 .meta 保留（guid 仍被引用——恢复源文件即可复链，"
                    "确弃请先清引用）：%s", p.c_str());
    return r;
}

AssetDatabase::OrphanSweepResult AssetDatabase::SweepOrphanMetasInternal() {
    if (!opened_) return {}; // 无项目态（菜单恒可用——空报告，与 Rescan/SaveManifest 守卫同款）
    OrphanSweepResult r;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(
             root_, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const fs::directory_entry& de = *it;
        if (de.is_directory(ec)) {
            const std::string name = de.path().filename().string();
            std::string relDir = fs::relative(de.path(), root_, ec).generic_string();
            const bool top = !ec && relDir.find('/') == std::string::npos;
            const bool skip = ec || (top ? SkipDirTop(name) : SkipDirAny(name));
            if (skip) it.disable_recursion_pending();
            continue;
        }
        const std::string name = de.path().filename().string();
        if (name.size() <= 5 || name.compare(name.size() - 5, 5, ".meta") != 0) continue;
        const fs::path base = de.path().parent_path() / name.substr(0, name.size() - 5);
        std::error_code ec2;
        if (fs::exists(base, ec2)) continue; // 正常伴生
        // 源缺失 → 孤儿。guid 解不出（坏档/无 guid）= 无从被引用，判垃圾一并清
        uint64_t guid = 0;
        if (std::ifstream mf(de.path(), std::ios::binary); mf) {
            std::string text((std::istreambuf_iterator<char>(mf)),
                             std::istreambuf_iterator<char>());
            const Json doc = Json::parse(text, nullptr, false);
            if (!doc.is_discarded() && doc.contains("guid")) {
                const Json& g = doc.at("guid");
                if (g.is_string()) guid = HexToGuid(g.get<std::string>().c_str());
                else if (g.is_number_unsigned()) guid = g.get<uint64_t>();
            }
        }
        const std::string rel = fs::relative(de.path(), root_, ec2).generic_string();
        if (guid != 0 && GuidReferenced(guid)) {
            r.keptReferenced.push_back(rel);
        } else if (fs::remove(de.path(), ec2)) {
            r.cleaned.push_back(rel);
        } else {
            LEMON_WARN("孤儿 .meta 清理失败（权限/IO？）：%s", rel.c_str());
        }
    }
    return r;
}

bool AssetDatabase::GuidReferenced(uint64_t guid) {
    if (!opened_ || guid == 0) return false;
    if (!refCorpusTried_) {
        refCorpusTried_ = true;
        // 引用面 = 项目数据文本（含资产扫描排除的 Game/Scenes/Data——引用常驻处）。
        // 不含 .meta（自引用假阳性）；单文件 16 MiB 上限防怪物档撑爆语料。
        // review 2026-10-02 #24：逐文件 mtime+size 增量装配——未变更文件复用缓存
        // 内容、消失文件出缓存，只重读变更/新增（此前每次 Rescan 失效全项目全量
        // 重读并拼大串，保存/删除触发的重扫在 UI 线程同步卡顿）；查找逐文件进行，
        // 免整体拼接的瞬态大分配
        static const char* kRefExt[] = {".scene", ".prefab", ".clip",   ".ani",
                                        ".controller", ".tab", ".rml",  ".rcss",
                                        ".cs",     ".asset"};
        std::error_code ec;
        std::unordered_map<std::string, RefFile> next;
        for (auto it = fs::recursive_directory_iterator(
                 root_, fs::directory_options::skip_permission_denied, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            const fs::directory_entry& de = *it;
            if (de.is_directory(ec)) {
                const std::string name = de.path().filename().string();
                const bool skip = name.empty() || name[0] == '.' || name == "obj" ||
                                  name == "bin" || name == "Builds";
                if (skip) it.disable_recursion_pending();
                continue;
            }
            std::string ext = de.path().extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            bool isRef = false;
            for (const char* re : kRefExt)
                if (ext == re) { isRef = true; break; }
            std::error_code ec2;
            if (!isRef || !fs::is_regular_file(de.path(), ec2)) continue;
            const uintmax_t size = fs::file_size(de.path(), ec2);
            if (ec2 || size > (uintmax_t)16 << 20) continue;
            const auto mtime = fs::last_write_time(de.path(), ec2);
            if (ec2) continue;
            const std::string rel =
                fs::relative(de.path(), root_, ec2).generic_string();
            if (ec2 || rel.empty()) continue;
            const auto old = refFiles_.find(rel);
            if (old != refFiles_.end() && old->second.size == size &&
                old->second.mtime == uint64_t(mtime.time_since_epoch().count())) {
                next.emplace(rel, std::move(old->second)); // 未变更：复用
                continue;
            }
            std::ifstream f(de.path(), std::ios::binary);
            if (!f) continue; // 读失败不入缓存 = 下轮重试（不误判"零引用"）
            RefFile rf;
            rf.mtime = uint64_t(mtime.time_since_epoch().count());
            rf.size = size;
            rf.text.assign((std::istreambuf_iterator<char>(f)),
                           std::istreambuf_iterator<char>());
            next.emplace(rel, std::move(rf));
        }
        refFiles_ = std::move(next); // 消失文件随旧 map 丢弃
    }
    if (refFiles_.empty()) return false;
    // guid 在数据文本的三种形态：引擎写出的 hex 小写串 / 十进制数（.scene 组件字段）、
    // 用户代码常量可能的大小写 hex。十进制全串（19-20 位）子串命中 ≠ 巧合数字。
    const std::string hex = GuidToHex(guid);
    std::string hexUp = hex;
    for (char& c : hexUp) c = (char)std::toupper((unsigned char)c);
    const std::string dec = std::to_string(guid);
    for (const auto& [path, rf] : refFiles_) {
        if (rf.text.find(hex) != std::string::npos) return true;
        if (rf.text.find(hexUp) != std::string::npos) return true;
        if (rf.text.find(dec) != std::string::npos) return true;
    }
    return false;
}

void AssetDatabase::Rescan() {
    if (!opened_) return;
    ++dataEpoch_; // 批⑫ #33：成员关系世代（目录/成员查询缓存重建）
    // review 2026-10-02 #7：Remove() 预入队的 removed 事件须穿越本次重扫——此前
    // 首行整体清空使唯一消费者（RescanAssets 先 Rescan 再读）永远读不到，GPU
    // 幽灵页回收「即时触达」承诺不成立；出表路径对 missing 态不重推，不会双发
    std::vector<uint64_t> stagedRemoved = std::move(lastChange_.removed);
    lastChange_ = {};
    lastChange_.removed = std::move(stagedRemoved);
    healthIssues_ = 0;
    refCorpusTried_ = false; // 引用语料随磁盘态失效（SweepOrphanMetas/删除引用检查
                             // 共用）；refFiles_ 保留供增量复用（#24——只重读变更文件）

    // 旧表按路径索引（保 guid/spriteId）
    std::unordered_map<std::string, AssetEntry> old;
    for (auto& e : entries_) old.emplace(e.relPath, e);
    entries_.clear();
    guidIdx_.clear(); // 批⑭ #35：索引随表重建（增量段见下方 push_back）
    spriteIdIdx_.clear();
    low32Idx_.clear();

    std::error_code ec;
    if (!fs::is_directory(root_)) {
        LEMON_ERROR("项目目录消失：%s", root_.c_str());
        return;
    }

    // 扫描项目根（M4.5 起 06 §1 布局：Assets/** + 根级 Prefabs/** 均入索引；
    // Game/Scenes/Data/Builds/obj/bin/点目录排除）。
    // [M5 批④] 两段式：先收集全部文件**按路径排序**再入账——fresh 项目的
    // spriteId/切片块分配序确定（recursive_directory_iterator 的目录序是 FS
    // 实现细节，模板分发的场景引用可复现的前提；既有项目 id 走 manifest/
    // entries 记账不受影响）。
    std::vector<fs::path> files;
    std::vector<std::string> scanned; // M11 批③：实盘目录（未被排除表跳过的都记，含空目录）
    for (auto it = fs::recursive_directory_iterator(
             root_, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        const fs::directory_entry& de = *it;
        if (de.is_directory(ec)) {
            const std::string name = de.path().filename().string();
            std::string relDir = fs::relative(de.path(), root_, ec).generic_string();
            const bool top = !ec && relDir.find('/') == std::string::npos;
            const bool skip = ec || (top ? SkipDirTop(name) : SkipDirAny(name));
            if (skip)
                it.disable_recursion_pending();
            else
                scanned.push_back(std::move(relDir));
            continue;
        }
        files.push_back(de.path());
    }
    std::sort(files.begin(), files.end());
    std::sort(scanned.begin(), scanned.end());
    scannedDirs_ = std::move(scanned); // Directories() 的实盘来源（06 §2.1 修订注记）
    std::unordered_set<std::string> seenPaths; // 批⑭ #35：消失判定 O(1)（原 vector +
                                               // std::find 逐轮 O(n²) 全串比较）
    for (const fs::path& file : files) {
        const std::string name = file.filename().string();
        if (name.empty() || name[0] == '.') continue;
        if (name.size() > 5 && name.compare(name.size() - 5, 5, ".meta") == 0) continue;
        // 脚本工程构建系统文件（Assets/Scripts/*.csproj，2026-10-14 布局归一后入
        // 资产树范围）：非内容资产，不进库不给 guid（Unity 的 csproj 也不在 Assets）
        {
            const std::string e = file.extension().string();
            if (e == ".csproj" || e == ".sln") continue;
        }
        if (!fs::is_regular_file(file, ec)) continue;

        std::string rel = fs::relative(file, root_, ec).generic_string();
        if (ec) continue;
        seenPaths.insert(rel);

        AssetEntry e;
        e.relPath = rel;
        e.type = assets::TypeOf(rel);
        auto oldIt = old.find(rel);
        if (oldIt != old.end()) e.guid = oldIt->second.guid; // 路径命中：guid 先继承

        // #31：mtime+size 未变 → 复用上轮内容哈希（refFiles_ 同款增量门控；原每轮
        // 全项目全文件重读，watcher 500ms 轮询任一改动 = 全量同步 IO 卡 UI 线程）
        {
            std::error_code ec2;
            const auto mt = fs::last_write_time(file, ec2);
            const uintmax_t fsize = ec2 ? 0 : fs::file_size(file, ec2);
            const uint64_t fmtime =
                ec2 ? 0 : uint64_t(mt.time_since_epoch().count());
            const auto hc = hashCache_.find(rel);
            if (!ec2 && hc != hashCache_.end() && hc->second.mtime == fmtime &&
                hc->second.size == fsize) {
                e.hash = hc->second.hash;
            } else {
                e.hash = HashFile(AbsolutePath(e));
                if (e.hash != 0) hashCache_[rel] = {fmtime, fsize, e.hash};
            }
        }
        // .meta（可能带外部迁入的 guid；新建时 hash 已算好）
        SyncMeta(e);
        if (oldIt != old.end()) {
            const AssetEntry& prev = oldIt->second;
            e.spriteId = prev.spriteId;
            e.sliceBase = prev.sliceBase; // 切片块跨扫描稳定（grid 参数由 meta 每次重读）
            e.sliceCount = prev.sliceCount;
            if (prev.missing) {
                lastChange_.added.push_back(e.guid); // 本会话已删条目同名复活（路径命中）
            } else if (prev.hash != e.hash) {
                lastChange_.modified.push_back(e.guid);
            } else if (e.type == AssetType::Audio &&
                       (prev.audioLoopStart != e.audioLoopStart ||
                        prev.audioLoopEnd != e.audioLoopEnd ||
                        prev.audioPreload != e.audioPreload ||
                        prev.audioRetriggerCd != e.audioRetriggerCd ||
                        prev.audioVoiceCap != e.audioVoiceCap ||
                        prev.audioPitchJitter != e.audioPitchJitter)) {
                // review 2026-10-02 #8：音频 .meta importer 段热改也算 modified——
                // loop 冻结在 .baked 头里，源 hash 不变时此前不触发重烤，热改
                // 永不生效（与 06 §2.1「热改 meta 即生效（下次烤制消费）」对齐）；
                // M7c 批②：fx 三件同分支（注册期消费，重进 Play 生效）
                lastChange_.modified.push_back(e.guid);
            } else if (e.type == AssetType::Font &&
                       (prev.fontPx != e.fontPx || prev.fontOutlinePx != e.fontOutlinePx ||
                        prev.fontOutlineColor != e.fontOutlineColor ||
                        prev.fontCharset != e.fontCharset)) {
                // M7c 批①：字体 importer 段热改同款（字符集/字号/描边全在
                // paramsHash 头里，源不变时不触发重烘 = 热改永不生效）
                lastChange_.modified.push_back(e.guid);
            }
        } else {
            // 新资产：manifest 记账优先（跨会话稳定），否则新号。
            // M4.4 旧 manifest 键相对 Assets/（无前缀）——同键迁移保 spriteId 不漂。
            auto mit = manifestCarry_.find(rel);
            if (mit == manifestCarry_.end() && rel.rfind("Assets/", 0) == 0)
                mit = manifestCarry_.find(rel.substr(7));
            if (mit != manifestCarry_.end()) {
                if (mit->second.guid != 0 && !FindByGuid(mit->second.guid)) e.guid = mit->second.guid;
                if (e.type == AssetType::Sprite) {
                    uint32_t id = mit->second.spriteId;
                    if (id >= spriteIdBase_ && id < nextSpriteId_ && !FindBySpriteId(id))
                        e.spriteId = id;
                    const uint32_t b = mit->second.sliceBase, c = mit->second.sliceCount;
                    if (b >= spriteIdBase_ && c > 0 && b + c <= nextSpriteId_) {
                        e.sliceBase = b;
                        e.sliceCount = c;
                    }
                }
            }
            if (e.type == AssetType::Sprite && e.spriteId == 0) e.spriteId = nextSpriteId_++;
            lastChange_.added.push_back(e.guid);
        }
        // 路径命中但类型变成 Sprite 而旧条目无号（如 .txt → .png 改扩展名）：
        // 补新号——spriteId=0 直达导入侧 AddSpriteAt(0) 必失败并走回滚
        //（2026-09-24 审查：旧代码只在新资产分支补号，此分支漏配）
        if (e.type == AssetType::Sprite && e.spriteId == 0) e.spriteId = nextSpriteId_++;
        // 网格切片块记账（M5 批③ D3）：声明了网格但无块 → 分配连号块；
        // frames 增大 → 新块（旧块烧号，"只增不减"）；缩小 → 基不变、余号留空洞。
        if (e.type == AssetType::Sprite && e.gridCols > 0) {
            const uint32_t count = (uint32_t)e.gridCols * e.gridRows;
            if (e.sliceBase == 0 || count > e.sliceCount) {
                const bool regrow = e.sliceBase != 0;
                e.sliceBase = nextSpriteId_;
                nextSpriteId_ += count;
                if (regrow)
                    LEMON_WARN("切片 frames 增大：新块 %u..%u（旧块烧号）：%s", e.sliceBase,
                               e.sliceBase + count - 1, e.relPath.c_str());
            }
            e.sliceCount = count;
        } else if (e.sliceBase != 0 && e.gridCols == 0) {
            // meta 撤掉了网格声明：块留账（引用防悬空），按全幅导入
            e.sliceCount = 0;
        }
        entries_.push_back(std::move(e));
        IndexEntry(entries_.size() - 1); // 批⑭ #35：增量入索引（扫描序 = 线性扫语义，
                                         // 循环内 FindByGuid/FindBySpriteId 查「已扫到的」）
    }

    // 消失文件 → 条目出表（墓碑 2026-10-01 退役，06 §2.2 修订：误删恢复由 .meta
    // 随文件走 + 版本管理承担）。源+meta 双亡但仍被引用 → 红字一次（悬空可见性；
    // meta 独存的情形归下方孤儿清扫 pass 报，不双报）。
    for (auto& [path, prev] : old) {
        if (seenPaths.count(path) != 0) continue;
        hashCache_.erase(path); // #31：缓存随文件消失出表（防换项目前残值误命中）
        if (!prev.missing) lastChange_.removed.push_back(prev.guid);
        std::error_code ec2;
        if (prev.guid != 0 && !fs::exists(AbsolutePath(prev) + ".meta", ec2) &&
            GuidReferenced(prev.guid)) {
            LEMON_ERROR("资产已删除但仍被引用（guid %016llx）：%s——恢复源文件或清理引用",
                        (unsigned long long)prev.guid, path.c_str());
            ++healthIssues_;
        }
    }

    std::sort(entries_.begin(), entries_.end(),
              [](const AssetEntry& a, const AssetEntry& b) { return a.relPath < b.relPath; });

    // GUID 冲突体检（重复 = 后者重发号 + 红字）
    for (size_t i = 0; i < entries_.size(); ++i) {
        for (size_t j = i + 1; j < entries_.size(); ++j) {
            if (entries_[j].guid != entries_[i].guid) continue;
            LEMON_ERROR("GUID 冲突：%s 与 %s 同为 %016llx（后者重发号）",
                        entries_[i].relPath.c_str(), entries_[j].relPath.c_str(),
                        (unsigned long long)entries_[i].guid);
            entries_[j].guid = GenerateUniqueGuid(entries_[j].type);
            ++healthIssues_;
        }
    }

    // 低 32 位碰撞体检（运行时映射域，见 IsLow32Keyed）。只红字不重发：碰撞对两
    // guid 全宽互异、全宽引用（场景/脚本）完好，重发反而断引用——修复动作 = 对其中
    // 之一重新生成 GUID（分配期防线见 GenerateUniqueGuid；本体检兜手工改 .meta 与
    // 模板拼装两条不经发号函数的路径）。（M7a 批② 审计：此处无 missing 检查——
    // entries_ 在上方刚重建，同帧隐藏位只在查询/装配路径可达）
    {
        std::unordered_map<uint64_t, size_t> seen; // key = type<<32 | 低 32 位
        for (size_t i = 0; i < entries_.size(); ++i) {
            const AssetEntry& e = entries_[i];
            if (!IsLow32Keyed(e.type)) continue;
            const uint64_t key = ((uint64_t)e.type << 32) | (uint32_t)e.guid;
            const auto [it, first] = seen.emplace(key, i);
            if (!first) {
                LEMON_ERROR("GUID 低 32 位碰撞（%s）：%s 与 %s 同为 %08x"
                            "——运行时按低 32 位索引将取先登记者，请重新生成其一 GUID",
                            AssetTypeName(e.type), entries_[it->second].relPath.c_str(),
                            e.relPath.c_str(), (uint32_t)e.guid);
                ++healthIssues_;
            }
        }
    }

    // 批⑭ #35：排序 + 冲突重发（上两轮体检会置换元素/改 guid）后索引整体重建，
    // 此后查询面回到 O(1)
    RebuildIndexes();

    // 孤儿 .meta 清扫（源缺失）：零引用 = 垃圾自动清（Unity/Cocos 同款，2026-10-01
    // 拍板）；仍被引用 = 保留 + 红字（"只恢复源文件"场景的复链钩子，盲删永久断引用
    // ——Godot 社区插件只能盲清，引擎本体有引用视图可保守）。手动入口同判定出报告。
    {
        const OrphanSweepResult sweep = SweepOrphanMetasInternal();
        for (const std::string& p : sweep.cleaned)
            LEMON_LOG("清理孤儿 .meta（源已删且零引用）：%s", p.c_str());
        for (const std::string& p : sweep.keptReferenced) {
            LEMON_ERROR("孤儿 .meta 保留（guid 仍被引用——恢复源文件即可复链，"
                        "确弃请先清引用）：%s", p.c_str());
            ++healthIssues_;
        }
    }
}

// ------------------------------------------------- SpriteRefSource 面 ----
// M7a 批②：引擎 assets::ResolveSpriteRefs 的编辑器查询面。查询现算（entries_
// 即事实——Remove() 的 missing 同帧位即刻可见，与原 EditorContext::ResolveSpriteRefs
// 直查 FindByGuid/FindBySpriteId 的语义逐行同源）；scratch 单槽返回，调用方
//（归一循环）即刻消费不持有。
const assets::SpriteEntryView* AssetDatabase::SpriteByGuid(uint64_t guid) const {
    for (const AssetEntry& e : entries_) {
        if (e.type != AssetType::Sprite || e.guid != guid) continue;
        refScratch_ = {e.guid, e.spriteId, e.sliceBase, e.sliceCount, !e.missing};
        return &refScratch_;
    }
    return nullptr;
}

const assets::SpriteEntryView* AssetDatabase::SpriteByWholeId(uint32_t spriteId) const {
    if (spriteId == 0) return nullptr;
    for (const AssetEntry& e : entries_) {
        if (e.missing || e.type != AssetType::Sprite) continue;
        if (e.spriteId == spriteId) {
            refScratch_ = {e.guid, e.spriteId, e.sliceBase, e.sliceCount, true};
            return &refScratch_;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------- 操作 ----
/// 相对路径 containment（2026-09-24 审查 F-02）：拒绝绝对路径与 ".." 段——
/// 重命名/导入落点必须留在项目根内，杜绝 "../" 越出资产目录写/覆盖。
static bool IsContainedRelPath(const std::string& rel) {
    if (rel.empty()) return false;
    const fs::path p(rel);
    if (p.is_absolute()) return false;
    for (const auto& seg : p)
        if (seg == ".." || seg == ".") return false;
    return true;
}

bool AssetDatabase::Rename(AssetEntry& e, const std::string& newRelPath) {
    if (newRelPath.empty() || newRelPath == e.relPath) return true;
    if (!IsContainedRelPath(newRelPath)) {
        LEMON_WARN("重命名失败：目标路径越出项目根（拒绝）：%s", newRelPath.c_str());
        return false;
    }
    if (FindByPath(newRelPath)) {
        LEMON_WARN("重命名失败：目标已存在 %s", newRelPath.c_str());
        return false;
    }
    const std::string oldAbs = AbsolutePath(e);
    const std::string newAbs = root_ + "/" + newRelPath;
    std::error_code ec1, ec2;
    fs::create_directories(fs::path(newAbs).parent_path(), ec2);
    fs::rename(oldAbs, newAbs, ec1);           // 源文件
    fs::rename(oldAbs + ".meta", newAbs + ".meta", ec2); // meta 随行 = 引用不断的机制
    if (ec1) {
        LEMON_WARN("重命名失败（IO）：%s → %s", e.relPath.c_str(), newRelPath.c_str());
        return false;
    }
    if (ec2) {
        // #86：.meta 随行改名失败此前被静默忽略——meta 留旧路径时下轮 SyncMeta 视
        // 新路径为无档 → guid 重发 → 场景引用全部断链且零红字；响亮报错让用户
        // 知道要手动搬 .meta（源文件已改成功，不回滚）
        LEMON_ERROR("重命名：源文件已改但 .meta 随行失败（请手动搬移）：%s.meta → %s.meta",
                    oldAbs.c_str(), newAbs.c_str());
    }
    hashCache_.erase(e.relPath); // #31：旧路径缓存键作废（改名后按新路径重记）
    ++dataEpoch_;                // 批⑫ #33：成员关系变更（目录/成员查询缓存重建）
    e.relPath = newRelPath;
    e.type = assets::TypeOf(newRelPath);
    e.hash = HashFile(AbsolutePath(e));
    const uint64_t guid = e.guid; // 批⑭ #70：sort 置换 entries_ 后 &e 可能已是别人
                                  //——日志取局部副本（非 UAF，防错值）
    std::sort(entries_.begin(), entries_.end(),
              [](const AssetEntry& a, const AssetEntry& b) { return a.relPath < b.relPath; });
    RebuildIndexes(); // 批⑭ #35：sort 置换下标 → 索引重建
    SaveManifest();
    LEMON_LOG("资产重命名：%s（guid %016llx 引用不断）", newRelPath.c_str(),
              (unsigned long long)guid);
    return true;
}

bool AssetDatabase::SetGridSlice(AssetEntry& e, uint32_t cellW, uint32_t cellH,
                                 uint32_t cols, uint32_t rows) {
    // M6a 批② T3b-3：切片配置进 .meta importer 段（读改写原子——guid/type/hash/
    // importedAt 保原值，只动 importer 键）。全零 = 撤销切片（整图导入）。生效 =
    // 调用方随后 Rescan()：网格重读 → 连号块分配（frames 增大烧号 / 缩小基不变
    // 余号空洞，既有语义）；内存 entry 同步刷新供 UI 即时反馈。
    if (e.type != AssetType::Sprite || e.missing) return false;
    const std::string metaPath = AbsolutePath(e) + ".meta";
    Json doc = Json::object();
    if (std::ifstream mf(metaPath, std::ios::binary); mf) {
        std::string text((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
        const Json r = Json::parse(text, nullptr, false);
        if (!r.is_discarded()) doc = r;
    }
    doc["guid"] = GuidToHex(e.guid);
    doc["type"] = AssetTypeName(e.type);
    if (!doc.contains("hash")) doc["hash"] = e.hash;
    if (!doc.contains("importedAt")) doc["importedAt"] = (uint64_t)std::time(nullptr);
    const bool grid = cellW && cellH && cols && rows;
    if (grid) {
        Json imp = Json::object();
        imp["slice"] = "grid";
        imp["cell"] = Json::array({cellW, cellH});
        imp["frames"] = Json::array({cols, rows});
        doc["importer"] = std::move(imp);
    } else {
        doc.erase("importer");
    }
    if (!WriteFileAtomic(metaPath, doc.dump(2) + "\n")) return false;
    e.cellW = (uint16_t)cellW;
    e.cellH = (uint16_t)cellH;
    e.gridCols = (uint16_t)cols;
    e.gridRows = (uint16_t)rows;
    return true;
}

bool AssetDatabase::SetAudioImporter(AssetEntry& e, float loopStart, float loopEnd,
                                     bool preload, const audio::ClipFx& fx) {
    // M7c 批②：音频 importer 段写入（SetGridSlice 同款读改写原子——guid/type/
    // hash/importedAt 保原值，只动 importer 键）。fx 哨兵值 = 键不写（继承全局，
    // 老项目零迁移）；生效 = 调用方随后 Rescan()（#8 同款 modified 语义）+ 下次
    // 进 Play（clip 注册期消费）。内存 entry 同步刷新供 UI 即时反馈。
    if (e.type != AssetType::Audio || e.missing) return false;
    const std::string metaPath = AbsolutePath(e) + ".meta";
    Json doc = Json::object();
    if (std::ifstream mf(metaPath, std::ios::binary); mf) {
        std::string text((std::istreambuf_iterator<char>(mf)), std::istreambuf_iterator<char>());
        const Json r = Json::parse(text, nullptr, false);
        if (!r.is_discarded()) doc = r;
    }
    doc["guid"] = GuidToHex(e.guid);
    doc["type"] = AssetTypeName(e.type);
    if (!doc.contains("hash")) doc["hash"] = e.hash;
    if (!doc.contains("importedAt")) doc["importedAt"] = (uint64_t)std::time(nullptr);
    Json imp = Json::object();
    imp["loop"] = Json::array({loopStart, loopEnd});
    imp["preload"] = preload;
    if (fx.retriggerCdSec >= 0.0f) imp["retrigger"] = fx.retriggerCdSec;
    if (fx.voiceCap > 0) imp["voiceCap"] = fx.voiceCap;
    if (fx.pitchJitter >= 0.0f) imp["pitchJitter"] = fx.pitchJitter;
    doc["importer"] = std::move(imp);
    if (!WriteFileAtomic(metaPath, doc.dump(2) + "\n")) return false;
    e.audioLoopStart = loopStart;
    e.audioLoopEnd = loopEnd;
    e.audioPreload = preload;
    e.audioRetriggerCd = fx.retriggerCdSec >= 0.0f ? fx.retriggerCdSec : -1.0f;
    e.audioVoiceCap = fx.voiceCap > 0 ? fx.voiceCap : 0;
    e.audioPitchJitter = fx.pitchJitter >= 0.0f ? fx.pitchJitter : -1.0f;
    return true;
}

bool AssetDatabase::Remove(AssetEntry& e) {
    std::error_code ec;
    fs::remove(AbsolutePath(e), ec);
    fs::remove(AbsolutePath(e) + ".meta", ec);
    // 条目本轮隐藏（missing 位立即失效化浏览器/查询），下轮 Rescan 出表——不就地
    // erase：调用方（浏览器瓦片循环）持有 entries_ 引用，就地删除 = 迭代器失效。
    // removed 变更在此推送（Rescan 保留预入队、出表路径对 missing 态不重推——
    // review 2026-10-02 #7 勘误：此前被 Rescan 首行清空，事件永不可达）→ GPU
    // 幽灵页回收（RescanAssets Evict）即时触达。
    e.missing = true;
    ++dataEpoch_; // 批⑫ #33：同帧隐藏 = 成员关系变更（查询缓存重建，不待下轮 Rescan）
    lastChange_.removed.push_back(e.guid);
    SaveManifest();
    LEMON_WARN("资产已删除：%s（guid %016llx；条目下轮扫描出表，引用悬空装载期告警）",
               e.relPath.c_str(), (unsigned long long)e.guid);
    return true;
}

const AssetEntry* AssetDatabase::ImportFile(const std::string& absSrc, const std::string& relDest) {
    if (!opened_) { // 无项目时 AssetsRoot()="/Assets"（根_)——拷贝必失败且报错误导
        LEMON_ERROR("导入失败：未打开项目（AssetDatabase 未 OpenProject）");
        return nullptr;
    }
    if (!IsContainedRelPath(relDest)) { // F-02：落点越出资产目录 = 拒绝
        LEMON_WARN("导入失败：目标路径越出资产目录（拒绝）：%s", relDest.c_str());
        return nullptr;
    }
#if defined(_WIN32)
    // W6 2026-10-06 真机实抓：win 窄链（fs 走 ACP / 引擎串按 UTF-8）下非 ASCII
    // 资产名会以 GBK 字节入库——SaveManifest 序列化 type_error.316（已另拦不致
    // 崩，但资产即脏数据）。入口拒绝 + 红字指路；CJK 资产名全链支持归 M8
    //（07 §3.6 伴生项）
    for (unsigned char c : relDest)
        if (c >= 0x80) {
            LEMON_ERROR("导入拒绝：Windows 版暂不支持非 ASCII 资产名（%s）——"
                        "请改用英文名（中文文件名支持归 M8）", relDest.c_str());
            return nullptr;
        }
#endif
    // .csv → .tab 转换导入（M6a 批② T1 / ADR-012 D1）：解析后同名 .tab 落库，
    // csv 源不拷入（.tab 为唯一权威，避免双源漂移；批量再编辑 = Excel 改完重拖，
    // 同名覆盖再导入）。解析失败（坏编码/超限）红字拒入，不留半档。
    std::string srcExt = fs::path(absSrc).extension().string();
    for (char& c : srcExt) c = (char)std::tolower((unsigned char)c);
    if (srcExt == ".csv") {
        std::ifstream f(absSrc, std::ios::binary);
        if (!f) {
            LEMON_WARN("CSV 导入失败（读不了源文件）：%s", absSrc.c_str());
            return nullptr;
        }
        std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const assets::TableData t = assets::ParseCsv(text);
        if (!t.ok) {
            LEMON_ERROR("CSV 导入失败（%s）：%s", t.error.c_str(), absSrc.c_str());
            return nullptr;
        }
        const fs::path dest(relDest); // 落点跟随 relDest 词干（调用方 = 源文件名）
        const std::string stem = dest.stem().string();
        const std::string tabRel =
            (dest.parent_path() / (stem + ".tab")).generic_string();
        const std::string tabAbs = AssetsRoot() + "/" + tabRel;
        std::error_code ecDir;
        fs::create_directories(fs::path(tabAbs).parent_path(), ecDir);
        const std::string json = assets::TableToJson(stem, t.rows);
        if (json.empty() || !WriteFileAtomic(tabAbs, json + "\n")) {
            LEMON_ERROR("CSV 导入失败（.tab 写盘，磁盘满/权限？）：%s", tabAbs.c_str());
            return nullptr;
        }
        Rescan();
        SaveManifest();
        LEMON_LOG("CSV 已转换导入：%s（%zu 行 × %u 列，csv 源不拷入）", tabRel.c_str(),
                  t.rows.size(), t.Cols());
        return FindByPath("Assets/" + tabRel);
    }

    // relDest 语义 = Assets/ 下的相对路径（导入落点恒在资产目录）
    std::error_code ec;
    fs::create_directories(fs::path(AssetsRoot() + "/" + relDest).parent_path(), ec);
    fs::copy_file(absSrc, AssetsRoot() + "/" + relDest, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        LEMON_WARN("导入失败（IO）：%s", absSrc.c_str());
        return nullptr;
    }
    Rescan();
    SaveManifest();
    return FindByPath("Assets/" + relDest);
}

// ------------------------------------------- 文件夹一等公民（M11 批③，D11）----
// 目录此前只是「含资产的目录」的派生物：不能新建、空目录不可见、监视器只采样常规
// 文件（空目录的增删改名不触发重扫）。本节三个接口 + Rescan 的实盘目录记录收口。

bool AssetDatabase::IsLayoutRoot(const std::string& relDir) {
    return relDir == "Assets" || relDir == "Prefabs"; // 06 §1 布局根
}

size_t AssetDatabase::CountUnder(const std::string& relDir) const {
    if (relDir.empty()) return entries_.size();
    const std::string prefix = relDir + "/";
    size_t n = 0;
    for (const AssetEntry& e : entries_)
        if (!e.missing && e.relPath.compare(0, prefix.size(), prefix) == 0) ++n;
    return n;
}

std::string AssetDatabase::NewFolder(const std::string& parentDir, const std::string& baseName) {
    if (!opened_) return {};
    std::string parent = parentDir;
    while (!parent.empty() && parent.back() == '/') parent.pop_back();
    if (!parent.empty() && !IsContainedRelPath(parentDir)) {
        LEMON_WARN("新建文件夹失败：父目录越出项目根（拒绝）：%s", parent.c_str());
        return {};
    }
    const std::string want = baseName.empty() ? "New Folder" : baseName;
    if (av::CheckFileName(want) != av::FileNameIssue::Ok) {
        LEMON_WARN("新建文件夹失败：名字非法（空名 / 路径分隔符 / Windows 非法字符）：%s",
                   want.c_str());
        return {};
    }
    const std::string absParent = root_ + (parent.empty() ? "" : "/" + parent);
    std::error_code ec;
    if (!fs::is_directory(absParent, ec)) {
        LEMON_WARN("新建文件夹失败：父目录不存在：%s", parent.c_str());
        return {};
    }
    std::vector<std::string> existing; // 同级现有名（文件与目录）
    for (fs::directory_iterator it(absParent, fs::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec))
        existing.push_back(it->path().filename().string());
    const std::string name = av::UniqueName(want, existing, /*splitExtension=*/false);
    const std::string rel = parent.empty() ? name : parent + "/" + name;
    if (!IsContainedRelPath(rel) || !fs::create_directory(root_ + "/" + rel, ec)) {
        LEMON_WARN("新建文件夹失败（IO）：%s", rel.c_str());
        return {};
    }
    // 目录表即时更新（不待下轮 Rescan / 监视器置脏）
    scannedDirs_.push_back(rel);
    std::sort(scannedDirs_.begin(), scannedDirs_.end());
    ++dataEpoch_;
    return rel;
}

bool AssetDatabase::RelocateFolder(const std::string& relDir, const std::string& newRelDir,
                                   std::string* outNewDir) {
    // 整目录搬迁：.meta 在目录内，随文件一起走 → GUID 不变（06 §2.1 机制不变）
    std::error_code ec;
    fs::rename(root_ + "/" + relDir, root_ + "/" + newRelDir, ec);
    if (ec) {
        LEMON_WARN("文件夹移动失败（IO）：%s → %s（%s）", relDir.c_str(), newRelDir.c_str(),
                   ec.message().c_str());
        return false;
    }

    const std::string oldPrefix = relDir + "/", newPrefix = newRelDir + "/";
    size_t moved = 0;
    for (AssetEntry& e : entries_) {
        if (e.relPath.compare(0, oldPrefix.size(), oldPrefix) != 0) continue;
        e.relPath = newPrefix + e.relPath.substr(oldPrefix.size());
        ++moved;
    }
    { // 内容哈希缓存键随行（否则整目录下次全量重读算哈希）
        std::unordered_map<std::string, HashStat> rekeyed;
        rekeyed.reserve(hashCache_.size());
        for (auto& [path, stat] : hashCache_) {
            std::string key = path.compare(0, oldPrefix.size(), oldPrefix) == 0
                                  ? newPrefix + path.substr(oldPrefix.size())
                                  : path;
            rekeyed.emplace(std::move(key), stat);
        }
        hashCache_ = std::move(rekeyed);
    }
    for (std::string& d : scannedDirs_)
        if (d == relDir || d.compare(0, oldPrefix.size(), oldPrefix) == 0)
            d = newRelDir + d.substr(relDir.size());
    std::sort(scannedDirs_.begin(), scannedDirs_.end());
    if (moved > 0) { // 前缀变了 → 表序与索引整体重建（一次；不逐条走 Rename）
        std::sort(entries_.begin(), entries_.end(),
                  [](const AssetEntry& a, const AssetEntry& b) { return a.relPath < b.relPath; });
        RebuildIndexes();
    }
    ++dataEpoch_;
    SaveManifest();
    LEMON_LOG("文件夹移动：%s → %s（%zu 个资产路径随行，GUID 不变）", relDir.c_str(),
              newRelDir.c_str(), moved);
    if (outNewDir) *outNewDir = newRelDir;
    return true;
}

namespace {
std::string_view LastSeg(std::string_view path) {
    const size_t s = path.find_last_of('/');
    return s == std::string_view::npos ? path : path.substr(s + 1);
}
bool EqualCI(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i]))
            return false;
    return true;
}
} // namespace

bool AssetDatabase::RenameFolder(const std::string& relDir, const std::string& newName,
                                 std::string* outNewDir) {
    if (outNewDir) outNewDir->clear();
    if (!opened_ || relDir.empty() || !IsContainedRelPath(relDir)) return false;
    if (IsLayoutRoot(relDir)) {
        LEMON_WARN("文件夹改名拒绝：布局根不可改名（%s）", relDir.c_str());
        return false;
    }
    if (av::CheckFileName(newName) != av::FileNameIssue::Ok) {
        LEMON_WARN("文件夹改名拒绝：名字非法（%s）", newName.c_str());
        return false;
    }
    std::error_code ec;
    if (!fs::is_directory(root_ + "/" + relDir, ec)) return false;
    const size_t slash = relDir.find_last_of('/');
    const std::string parent = slash == std::string::npos ? "" : relDir.substr(0, slash);
    const std::string newRel = parent.empty() ? newName : parent + "/" + newName;
    if (!EqualCI(relDir, newRel) && fs::exists(root_ + "/" + newRel, ec)) {
        LEMON_WARN("文件夹改名失败：目标已存在 %s", newRel.c_str()); // 仅改大小写 = 同一目录，不算
        return false;
    }
    return RelocateFolder(relDir, newRel, outNewDir);
}

bool AssetDatabase::MoveFolder(const std::string& relDir, const std::string& newParentDir,
                               std::string* outNewDir) {
    if (outNewDir) outNewDir->clear();
    if (!opened_ || relDir.empty() || !IsContainedRelPath(relDir)) return false;
    if (IsLayoutRoot(relDir)) {
        LEMON_WARN("文件夹移动拒绝：布局根不可移动（%s）", relDir.c_str());
        return false;
    }
    std::string parent = newParentDir;
    while (!parent.empty() && parent.back() == '/') parent.pop_back();
    std::error_code ec;
    if (!parent.empty() && !IsContainedRelPath(parent)) return false;
    const std::string name(LastSeg(relDir));
    const std::string newRel = parent.empty() ? name : parent + "/" + name;
    if (!fs::is_directory(root_ + "/" + relDir, ec) ||
        (parent.empty() ? false : !fs::is_directory(root_ + "/" + parent, ec))) {
        LEMON_WARN("文件夹移动失败：源或目标目录不存在（%s → %s）", relDir.c_str(),
                   parent.c_str());
        return false;
    }
    const std::string oldPrefix = relDir + "/";
    if (newRel.compare(0, oldPrefix.size(), oldPrefix) == 0) {
        LEMON_WARN("文件夹移动拒绝：不能移进自己或自己的子目录（%s → %s）", relDir.c_str(),
                   parent.c_str());
        return false;
    }
    if (newRel == relDir) {
        if (outNewDir) *outNewDir = relDir;
        return true; // 原地 = 无操作
    }
    if (fs::exists(root_ + "/" + newRel, ec)) {
        LEMON_WARN("文件夹移动失败：目标已有同名 %s", newRel.c_str());
        return false;
    }
    return RelocateFolder(relDir, newRel, outNewDir);
}

size_t AssetDatabase::RemoveFolder(const std::string& relDir) {
    if (!opened_ || relDir.empty() || !IsContainedRelPath(relDir)) return 0;
    if (IsLayoutRoot(relDir)) {
        LEMON_WARN("文件夹删除拒绝：布局根不可删除（%s）", relDir.c_str());
        return 0;
    }
    std::error_code ec;
    const std::string absDir = root_ + "/" + relDir;
    if (!fs::is_directory(absDir, ec)) return 0;
    fs::remove_all(absDir, ec);
    if (ec) {
        LEMON_WARN("文件夹删除失败（IO）：%s（%s）", relDir.c_str(), ec.message().c_str());
        Rescan(); // 半途失败：表与磁盘对账
        return 0;
    }
    // 条目同帧隐藏 + removed 事件即刻推送（Remove 同款：GPU 幽灵页回收即时触达）；
    // 下轮 Rescan 出表
    const std::string prefix = relDir + "/";
    size_t n = 0;
    for (AssetEntry& e : entries_) {
        if (e.missing || e.relPath.compare(0, prefix.size(), prefix) != 0) continue;
        e.missing = true;
        hashCache_.erase(e.relPath);
        lastChange_.removed.push_back(e.guid);
        ++n;
    }
    std::erase_if(scannedDirs_, [&](const std::string& d) {
        return d == relDir || d.compare(0, prefix.size(), prefix) == 0;
    });
    ++dataEpoch_;
    SaveManifest();
    LEMON_WARN("文件夹已删除：%s（%zu 个资产；引用悬空装载期告警，无法撤销）",
               relDir.c_str(), n);
    return n;
}

void AssetDatabase::SaveManifest() const {
    if (!opened_) return;
    std::error_code ec;
    fs::create_directories(root_ + "/.lemon", ec);
    Json doc;
    doc["version"] = 1;
    doc["nextSpriteId"] = nextSpriteId_;
    Json arr = Json::array();
    for (const auto& e : entries_) {
        if (e.missing) continue; // 同帧隐藏位不落盘（Remove() 内即调本函数——此刻
                                  // missing=true；号已烧毁在 nextSpriteId 单调性里）
        Json item{{"guid", e.guid},
                  {"path", e.relPath},
                  {"type", AssetTypeName(e.type)},
                  {"spriteId", e.spriteId}};
        if (e.sliceCount > 0) // 切片连号块（M5 批③；旧档缺键 = 全幅兼容）
            item["slice"] = Json{{"base", e.sliceBase}, {"count", e.sliceCount}};
        arr.push_back(std::move(item));
    }
    doc["assets"] = std::move(arr);
    // dump 拦截（W6 2026-10-06 真机实抓）：nlohmann dump() 对字符串做严格 UTF-8
    // 校验——win 窄链下 GBK 资产路径抛 type_error.316，未捕获 = terminate 闪退。
    // 数据不允许杀死编辑器：跳过落盘 + 红字指路（全链 UTF-8 归 M8）
    std::string jsonText;
    try {
        jsonText = doc.dump(2);
    } catch (const std::exception& e) {
        LEMON_ERROR("manifest 序列化失败（%s）——记账未落盘；多因资产路径含非 UTF-8 "
                    "字节（win 侧中文文件名资产，M8 前不支持），请改名或移除",
                    e.what());
        return;
    }
    // 原子写（2026-09-24 审查 P-13）：manifest 是高频落盘点（每次 Rescan 后必写），
    // 旧实现 trunc 直写——写中崩溃/磁盘满 = 半截 JSON，下次启动走"弃档重建"
    // （spriteId 重排、已存场景引用悬空），空文件还会静默跳过损坏告警。
    // M7a 批① M21：①写前备份上一代 → 主档坏时启动从 .bak 恢复（不重排）；
    // ②durable 写（fsync 在 rename 前落内容）——掉电后 rename 半途也至多回到
    // 旧档/.bak，不会出现长度 0 的新档
    const std::string manifestPath = root_ + "/.lemon/manifest.json";
    {
        std::error_code bec;
        if (fs::exists(manifestPath, bec)) {
            // .bak 只收"可解析的上一代"——坏主档（恢复现场：主档刚被判定损坏，
            // 即将重写）转存 .bak 会把唯一好备份毒化成同款坏档
            std::string prev;
            if (std::ifstream pf(manifestPath, std::ios::binary); pf)
                prev.assign((std::istreambuf_iterator<char>(pf)),
                            std::istreambuf_iterator<char>());
            if (Json::parse(prev, nullptr, false).is_discarded()) {
                LEMON_WARN("manifest.json 当前为坏档——跳过 .bak 转存（保住既有好备份）");
            } else {
                fs::copy_file(manifestPath, manifestPath + ".bak",
                              fs::copy_options::overwrite_existing, bec);
            }
            // 备份失败不阻断主写（.bak 是降级路径，主档照走原子写）
        }
    }
    if (!WriteFileAtomic(manifestPath, jsonText + "\n", /*durable=*/true))
        LEMON_ERROR("manifest.json 写入失败（磁盘满/权限？）——记账未落盘，"
                    "下次启动 spriteId 可能重排");
}

} // namespace lemon::editor
