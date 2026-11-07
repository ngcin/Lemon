// Lemon 引擎 — 资产类型域单源实现（M7a 批②；见 AssetTypes.h）
#include "Assets/AssetTypes.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>

namespace lemon::assets {

const char* AssetTypeName(AssetType t) {
    switch (t) {
        case AssetType::Sprite: return "sprite";
        case AssetType::Prefab: return "prefab";
        case AssetType::Script: return "script";
        case AssetType::Clip: return "clip"; // M5 批③：06 §2.2 clip2d（.clip JSON，2026-10-13 定名）
        case AssetType::Table: return "table"; // M6a 批②：.tab 配置表（ADR-012）
        case AssetType::AnimSet: return "animset"; // M6a 批② T3c：.ani 动画集容器（2026-10-13 定名）
        case AssetType::Controller: return "controller"; // T3d：.controller 状态机
        case AssetType::Rml: return "rml";   // M6b 批③b：UI 文档（ADR-014 一屏一文档）
        case AssetType::Rcss: return "rcss"; // M6b 批③b：UI 样式表（<link> 引用）
        case AssetType::Font: return "font"; // M7c 批①：字体源（.ttf/.otf → LBF1 图集）
        case AssetType::Tileset: return "tileset"; // M9 批①：瓦片集（ADR-021 S1）
        case AssetType::Audio:
            return "audio"; // M6c 竖切批。M7a 批④ 勘误：M6c 起本函数漏 Audio 分支
                            //（default → "generic"），.meta/manifest 类型串失真；编辑器
                            // 读侧靠扩展名重派无感，AssetIndex 快路径信 manifest 串则漏装
                            // 音频——既有 "generic" 记账由 AssetIndex 扩展名自愈兜底
        default: return "generic";
    }
}

AssetType TypeOf(const std::string& relPath) {
    std::string ext = std::filesystem::path(relPath).extension().string();
    for (char& c : ext) c = (char)std::tolower((unsigned char)c);
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp") return AssetType::Sprite;
    if (ext == ".prefab") return AssetType::Prefab;
    if (ext == ".cs") return AssetType::Script;
    if (ext == ".clip") return AssetType::Clip; // 帧动画资产（06 §2.2；2026-10-13 复名 .clip，存量 .anim 开项目自动迁移）
    if (ext == ".tab") return AssetType::Table; // M6a 批②配置表资产（ADR-012）
    if (ext == ".ani") return AssetType::AnimSet; // 动画集容器（2026-10-13 复名 .ani，存量 .override 开项目自动迁移）
    if (ext == ".controller") return AssetType::Controller; // T3d 动画状态机
    if (ext == ".rml") return AssetType::Rml;     // M6b 批③b UI 文档（ADR-014）
    if (ext == ".rcss") return AssetType::Rcss;   // M6b 批③b UI 样式表
    if (ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac")
        return AssetType::Audio; // M6c 竖切批：音频源（ADR-015 D1 四格式）
    if (ext == ".ttf" || ext == ".otf")
        return AssetType::Font; // M7c 批①：字体源（导入期烘焙位图图集）
    if (ext == ".tileset") return AssetType::Tileset; // M9 批①：瓦片集（ADR-021 S1）
    return AssetType::Generic;
}

std::string GuidToHex(uint64_t guid) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)guid);
    return buf;
}

uint64_t HexToGuid(const char* hex) {
    if (!hex) return 0;
    uint64_t v = 0;
    int n = 0;
    for (const char* p = hex; *p && p - hex < 16; ++p) {
        v <<= 4;
        ++n;
        char c = *p;
        if (c >= '0' && c <= '9') v |= (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (uint64_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (uint64_t)(c - 'A' + 10);
        else return 0; // 非 hex 字符
    }
    if (n != 16) return 0; // #88：短 hex 串按截断值放行会静默错绑资产——恰 16 位才合法
    if (hex[16]) return 0; // review 2026-11-02 F19：超 16 位同款拒——前缀截断值放
                           // 行会让告警误指「悬空/缺失」（恰 16 字符时此处是 NUL）
    return v;
}

} // namespace lemon::assets
