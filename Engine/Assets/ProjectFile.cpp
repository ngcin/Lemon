// Lemon 引擎 — ProjectFile 实现（M7a 批②；见 ProjectFile.h 契约注记）
#include "Assets/ProjectFile.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <vector>

#include <nlohmann/json.hpp>

#include "Assets/AssetTypes.h"
#include "Core/Log.h"

namespace lemon::assets {
namespace fs = std::filesystem;

ProjectFile ParseProjectFile(std::string_view text) {
    ProjectFile pf;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return pf;
    if (!j.contains("name") || !j.at("name").is_string()) return pf;
    pf.name = j.at("name").get<std::string>();
    if (j.contains("guid")) {
        const nlohmann::json& g = j.at("guid");
        if (g.is_string()) pf.guid = HexToGuid(g.get<std::string>().c_str());
        else if (g.is_number_unsigned()) pf.guid = g.get<uint64_t>();
    }
    if (j.contains("engineVersion") && j.at("engineVersion").is_string())
        pf.engineVersion = j.at("engineVersion").get<std::string>();
    if (j.contains("entryScene") && j.at("entryScene").is_string())
        pf.entryScene = j.at("entryScene").get<std::string>();
    if (j.contains("fxFont")) { // M7c 批①：Fx 飘字字体资产（16 位 hex）
        const nlohmann::json& f = j.at("fxFont");
        if (f.is_string()) pf.fxFont = HexToGuid(f.get<std::string>().c_str());
        else if (f.is_number_unsigned()) pf.fxFont = f.get<uint64_t>();
    }
    // M13 批①（ADR-028 D2/S1）：viewport{width,height,stretch}——块存在但任一字段
    // 非法 = 整块忽略 + 单次 WARN，回落旧行为（与 fxFont 坏值宽松口径一致，不阻断）
    if (j.contains("viewport")) {
        const nlohmann::json& v = j.at("viewport");
        bool valid = v.is_object();
        int64_t w = 0, h = 0;
        renderer::StretchMode mode = renderer::StretchMode::Keep;
        if (valid) {
            const bool wOk = v.contains("width") && v.at("width").is_number_integer();
            const bool hOk = v.contains("height") && v.at("height").is_number_integer();
            if (wOk) w = v.at("width").get<int64_t>();
            if (hOk) h = v.at("height").get<int64_t>();
            valid = wOk && hOk && w >= 64 && w <= 16384 && h >= 64 && h <= 16384;
            if (v.contains("stretch")) {
                const nlohmann::json& s = v.at("stretch");
                if (!s.is_string()) valid = false;
                else {
                    const std::string str = s.get<std::string>();
                    if (str == "keep") mode = renderer::StretchMode::Keep;
                    else if (str == "expand") mode = renderer::StretchMode::Expand;
                    else if (str == "fill") mode = renderer::StretchMode::Fill;
                    else valid = false;
                }
            }
        }
        if (valid) {
            pf.viewport = {true, (uint32_t)w, (uint32_t)h, mode};
        } else {
            LEMON_WARN("project.lemon：viewport 块非法（width/height 需 64–16384 正整数，"
                       "stretch ∈ keep|expand|fill）——整块忽略，回落旧行为");
        }
    }
    pf.ok = true;
    return pf;
}

ProjectFile LoadProjectFile(const std::string& projectRoot) {
    std::ifstream f(fs::path(projectRoot) / "project.lemon", std::ios::binary);
    if (!f) {
        LEMON_ERROR("project.lemon 缺失/不可读：%s", projectRoot.c_str());
        return {};
    }
    const std::string text((std::istreambuf_iterator<char>(f)),
                           std::istreambuf_iterator<char>());
    return ParseProjectFile(text);
}

namespace {

/// 项目相对寻址红线单源（M8.5 #14）：绝对路径 / 词法归一后含 ".." = 拒绝（空串）；
/// 通过则返回归一后的项目相对串（generic 分隔符）。ResolveScene 与
/// ResolveEntryScene 共用——entryScene 声明分支原缺此闸：POSIX 下
/// fs::path(root) / "/etc/x.scene" 按 operator/= 规则整体替换为绝对右操作数，
/// "../../x.scene" 亦逃逸（与 L19 同款「C# 可越项目根读任意文件」面）
std::string NormalizeInProject(std::string_view rel) {
    const fs::path p(rel);
    if (p.is_absolute()) return std::string();
    const fs::path norm = p.lexically_normal();
    for (const auto& part : norm)
        if (part == "..") return std::string();
    return norm.generic_string();
}

/// 项目内 .scene 全量收集（Scenes/ 惯例落位 + Assets/ 内嵌合法；ResolveEntryScene
/// 唯一性回退与 ResolveScene stem 寻址共用）
void CollectSceneFiles(const std::string& projectRoot, std::vector<std::string>& out) {
    std::error_code ec;
    for (const char* tree : {"Scenes", "Assets"}) {
        const fs::path top = fs::path(projectRoot) / tree;
        if (!fs::is_directory(top, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(
                 top, fs::directory_options::skip_permission_denied, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            const fs::directory_entry& de = *it;
            if (de.is_directory(ec)) {
                const std::string n = de.path().filename().string();
                if (n.empty() || n[0] == '.') it.disable_recursion_pending();
                continue;
            }
            std::string ext = de.path().extension().string();
            for (char& c : ext) c = (char)std::tolower((unsigned char)c);
            if (ext != ".scene") continue;
            std::error_code ec2;
            const std::string rel = fs::relative(de.path(), projectRoot, ec2).generic_string();
            if (!ec2) out.push_back(rel);
        }
    }
    std::sort(out.begin(), out.end());
}

} // namespace

std::string ResolveEntryScene(const std::string& projectRoot, const ProjectFile& pf) {
    std::error_code ec;
    if (!pf.entryScene.empty()) {
        // #14：声明路径同受项目相对寻址红线（越根/绝对路径 = 拒绝，与
        // ResolveScene 单源）；越根拒绝与悬空同语义——返回空由调用方红字
        const std::string rel = NormalizeInProject(pf.entryScene);
        if (!rel.empty() && fs::is_regular_file(fs::path(projectRoot) / rel, ec))
            return rel;
        // 声明悬空不静默回退（声明 = 作者意图，错路径要响亮可见）；
        // 继续唯一 .scene 探测并在悬空时双报由调用方红字，此处返回空
        return std::string();
    }
    // 未声明 → 唯一 .scene 回退
    std::vector<std::string> scenes;
    CollectSceneFiles(projectRoot, scenes);
    if (scenes.size() == 1) return scenes[0];
    return std::string(); // 零/多场景且未声明 = 调用方红字（无法猜入口）
}

std::string ResolveScene(const std::string& projectRoot, const ProjectFile& pf,
                         const std::string& nameOrPath) {
    if (nameOrPath.empty()) return ResolveEntryScene(projectRoot, pf);
    // L19（review 2026-10-09）：".." 越根——头注承诺只兑现了一半（"../x.scene"
    // 拼根后 stat 照常命中）；#14 起与 ResolveEntryScene 共用 NormalizeInProject
    // 单源（绝对路径拒 + 归一后拒 ".."，顺带消 ① 返回未归一 p 的小不一致）
    const std::string norm = NormalizeInProject(nameOrPath);
    if (norm.empty()) return std::string(); // 项目相对寻址红线（越根 = 拒绝）
    const fs::path p(norm);
    std::error_code ec;
    // ① 路径精确命中（"Scenes/Forest.scene" / "Assets/UI/Main.scene"）
    if (fs::is_regular_file(fs::path(projectRoot) / p, ec)) return p.generic_string();
    // ② 唯一 stem 命中（"Forest"——全库唯一者；零/多 = 响亮失败）
    std::vector<std::string> scenes;
    CollectSceneFiles(projectRoot, scenes);
    std::vector<std::string> hits;
    for (const std::string& rel : scenes)
        if (fs::path(rel).stem() == p) hits.push_back(rel);
    return hits.size() == 1 ? hits[0] : std::string();
}

} // namespace lemon::assets
