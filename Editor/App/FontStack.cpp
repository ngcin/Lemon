// Lemon 编辑器 — 系统字体文件解析（M15 批③，ADR-030 K2）
// stb_truetype 与 ImGui 自带 vendored 源同源（imstb_truetype.h，非新增第三方库）；
// STBTT_STATIC 让本 TU 的实现为内部链接，与 imgui_draw.cpp 的实例互不冲突。
//
// 度量公式必须与 ImGui 1.92 一致（imgui_draw.cpp stbtt 后端）：
//   ScaleFactor = stbtt_ScaleForPixelHeight(info, 1.0) = 1 / (ascent − descent)
//   → FontSize（= 行高）per 字面 px 的系数 factor = (ascent − descent) / upem；
//   lineGap 不参与（同 imgui_draw.cpp 的 FIXME）。批③a 探针已实测：
//   PingFang SC Regular 1.400 / SFNS 1.178 / STHeiti 1.000。
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"

#include "App/FontStack.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace lemon::editor::fontstack {
namespace {

constexpr std::streamoff kMaxFileBytes = 128LL * 1024 * 1024; // PingFang.ttc 实 78 MB
constexpr int kMaxFaces = 128;

constexpr int kNameIdFamily = 16;
constexpr int kNameIdFamilyFallback = 1;
constexpr int kNameIdStyle = 17;
constexpr int kNameIdStyleFallback = 2;

bool ReadWholeFile(const std::string& path, std::vector<unsigned char>& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamoff size = (std::streamoff)in.tellg();
    if (size < 12 || size > kMaxFileBytes) return false;
    in.seekg(0, std::ios::beg);
    out.resize((size_t)size);
    in.read((char*)out.data(), (std::streamsize)out.size());
    return in.good() || in.eof();
}

void AppendUtf8(std::string& out, unsigned long cp) {
    if (cp < 0x80) {
        out.push_back((char)cp);
    } else if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

// 平台 3 的 Unicode name 记录（encoding 1/10）是 UTF-16BE。
std::string Utf16beToUtf8(const char* bytes, int lengthInBytes) {
    std::string out;
    const auto* p = (const unsigned char*)bytes;
    const int units = lengthInBytes / 2;
    for (int i = 0; i < units; ++i) {
        unsigned long cp = ((unsigned long)p[2 * i] << 8) | p[2 * i + 1];
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 < units) {
                const unsigned long lo = ((unsigned long)p[2 * (i + 1)] << 8) | p[2 * (i + 1) + 1];
                if (lo >= 0xDC00 && lo <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    ++i;
                } else {
                    cp = 0xFFFD;
                }
            } else {
                cp = 0xFFFD;
            }
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            cp = 0xFFFD;
        }
        AppendUtf8(out, cp);
    }
    return out;
}

// 只查平台 3：英文优先（Reserved / English US），退中文（PRC）。
std::string LookupName(const stbtt_fontinfo& info, int nameId) {
    static const struct {
        int encoding;
        int language;
    } kCandidates[] = {
        {STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH},
        {STBTT_MS_EID_UNICODE_FULL, STBTT_MS_LANG_ENGLISH},
        {STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_CHINESE},
        {STBTT_MS_EID_UNICODE_FULL, STBTT_MS_LANG_CHINESE},
    };
    for (const auto& c : kCandidates) {
        int length = 0;
        const char* raw = stbtt_GetFontNameString(&info, &length, STBTT_PLATFORM_ID_MICROSOFT,
                                                  c.encoding, c.language, nameId);
        if (raw != nullptr && length > 0) return Utf16beToUtf8(raw, length);
    }
    return {};
}

struct FaceProbe {
    std::string family;
    std::string style;
    float lineFactor = 0.0f;
};

bool ProbeFace(const std::vector<unsigned char>& data, int faceIndex, FaceProbe& out) {
    stbtt_fontinfo info;
    std::memset(&info, 0, sizeof(info));
    const int offset = stbtt_GetFontOffsetForIndex(data.data(), faceIndex);
    if (offset < 0 || !stbtt_InitFont(&info, data.data(), offset)) return false;

    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    const float emScale = stbtt_ScaleForMappingEmToPixels(&info, 1.0f);
    if (emScale <= 0.0f) return false;
    const double upem = 1.0 / (double)emScale;
    const double factor = (double)(ascent - descent) / upem;
    if (!(factor > 0.0) || !std::isfinite(factor)) return false;

    out.family = LookupName(info, kNameIdFamily);
    if (out.family.empty()) out.family = LookupName(info, kNameIdFamilyFallback);
    out.style = LookupName(info, kNameIdStyle);
    if (out.style.empty()) out.style = LookupName(info, kNameIdStyleFallback);
    out.lineFactor = (float)factor;
    return true;
}

} // namespace

bool LoadFace(const std::string& path, std::string_view family, std::string_view style,
              bool face0Fallback, Face& out) {
    out = Face{};
    if (!ReadWholeFile(path, out.data)) {
        std::fprintf(stderr, "[fontstack] 读不到字体文件或尺寸超限：%s\n", path.c_str());
        out = Face{};
        return false;
    }
    out.path = path;

    FaceProbe probe;
    if (!family.empty()) {
        for (int i = 0; i < kMaxFaces; ++i) {
            if (stbtt_GetFontOffsetForIndex(out.data.data(), i) < 0) break;
            if (!ProbeFace(out.data, i, probe)) continue;
            if (probe.family != family) continue;
            if (!style.empty() && probe.style != style) continue;
            out.index = i;
            out.lineFactor = probe.lineFactor;
            out.family = probe.family;
            out.style = probe.style;
            return true;
        }
        if (!face0Fallback) {
            std::fprintf(stderr, "[fontstack] %s 缺 family=\"%s\" style=\"%s\" 的 face\n",
                         path.c_str(), std::string(family).c_str(), std::string(style).c_str());
            out = Face{};
            return false;
        }
    }

    if (!ProbeFace(out.data, 0, probe)) {
        std::fprintf(stderr, "[fontstack] %s face 0 无法解析\n", path.c_str());
        out = Face{};
        return false;
    }
    out.index = 0;
    out.lineFactor = probe.lineFactor;
    out.family = probe.family;
    out.style = probe.style;
    return true;
}

} // namespace lemon::editor::fontstack