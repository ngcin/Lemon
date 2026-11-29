// fontprobe —— M15 批③a 字体度量探针（不进 CMake，按批文件 §4 单文件手工编译）
//
// 用途：实测系统 UI 字体的纵向度量，给批③ 的字号 token 定换算系数。
// 公式必须与编辑器同源——ImGui 1.92 `imgui_draw.cpp:4731`：
//     ScaleFactor = stbtt_ScaleForPixelHeight(info, 1.0f) = 1 / (ascent - descent)
//     lineGap 不参与（同文件 4765–4766 有 FIXME）。
// 故 factor = (ascent - descent) / upem，字面 N px 的 FontSize = N × factor。

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

constexpr int kNameIdFamily = 16;
constexpr int kNameIdFamilyFallback = 1;
constexpr int kNameIdStyle = 17;
constexpr int kNameIdStyleFallback = 2;

struct Target {
    std::string path;
    int face = -1;  // -1 = 枚举文件内全部 face
};

struct FaceMetrics {
    std::string family;
    std::string style;
    int upem = 0;
    int ascent = 0;
    int descent = 0;
    int lineGap = 0;
};

void reportError(const std::string& path, const std::string& what)
{
    std::fprintf(stderr, "fontprobe: %s: %s\n", path.c_str(), what.c_str());
}

// `<字体文件>[:<face>]`：`:` 后是全数字才当 face 索引，否则整串当路径（路径本身可含 `:`）。
Target parseTarget(const std::string& arg)
{
    Target t;
    const std::size_t colon = arg.rfind(':');
    if (colon != std::string::npos && colon + 1 < arg.size()) {
        const std::string tail = arg.substr(colon + 1);
        bool digits = true;
        for (char c : tail)
            digits = digits && c >= '0' && c <= '9';
        if (digits) {
            const long face = std::strtol(tail.c_str(), nullptr, 10);
            if (face >= 0 && face <= 100000) {
                t.path = arg.substr(0, colon);
                t.face = static_cast<int>(face);
                return t;
            }
        }
    }
    t.path = arg;
    return t;
}

bool readWholeFile(const std::string& path, std::vector<unsigned char>& out)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        reportError(path, std::strerror(errno));
        return false;
    }
    in.seekg(0, std::ios::end);
    const std::streamoff size = static_cast<std::streamoff>(in.tellg());
    if (size <= 0) {
        reportError(path, "empty file or cannot determine size");
        return false;
    }
    in.seekg(0, std::ios::beg);
    out.resize(static_cast<std::size_t>(size));
    if (!in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()))) {
        reportError(path, "short read");
        return false;
    }
    // stb_truetype 不检查文件越界；低于 TTC 头长度的一律先挡掉。
    if (out.size() < 12) {
        reportError(path, "file too small to be a font");
        return false;
    }
    return true;
}

void appendUtf8(std::string& out, unsigned long cp)
{
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// 平台 3 的 Unicode 编码（1 = BMP / 10 = 全量）name 记录是 UTF-16BE。
std::string utf16beToUtf8(const char* bytes, int lengthInBytes)
{
    std::string out;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(bytes);
    const int units = lengthInBytes / 2;
    for (int i = 0; i < units; ++i) {
        unsigned long cp = (static_cast<unsigned long>(p[2 * i]) << 8) | p[2 * i + 1];
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            if (i + 1 < units) {
                const unsigned long lo =
                    (static_cast<unsigned long>(p[2 * (i + 1)]) << 8) | p[2 * (i + 1) + 1];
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
        appendUtf8(out, cp);
    }
    return out;
}

// 只查平台 3：英文优先（Reserved / English US），退中文（PRC）。
std::string lookupName(const stbtt_fontinfo& info, int nameId)
{
    static const struct {
        int encoding;
        int language;
    } kCandidates[] = {
        { STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_ENGLISH },
        { STBTT_MS_EID_UNICODE_FULL, STBTT_MS_LANG_ENGLISH },
        { STBTT_MS_EID_UNICODE_BMP, STBTT_MS_LANG_CHINESE },
        { STBTT_MS_EID_UNICODE_FULL, STBTT_MS_LANG_CHINESE },
    };
    for (const auto& candidate : kCandidates) {
        int length = 0;
        const char* raw = stbtt_GetFontNameString(&info, &length, STBTT_PLATFORM_ID_MICROSOFT,
                                                  candidate.encoding, candidate.language, nameId);
        if (raw != nullptr && length > 0)
            return utf16beToUtf8(raw, length);
    }
    return {};
}

std::string csvField(const std::string& value)
{
    if (value.find_first_of(",\"\r\n") == std::string::npos)
        return value;
    std::string out = "\"";
    for (char c : value) {
        if (c == '"')
            out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

bool measureFace(const std::vector<unsigned char>& data, int offset, const std::string& path,
                 FaceMetrics& m)
{
    stbtt_fontinfo info;
    std::memset(&info, 0, sizeof(info));
    if (!stbtt_InitFont(&info, data.data(), offset)) {
        reportError(path, "stbtt_InitFont failed");
        return false;
    }
    stbtt_GetFontVMetrics(&info, &m.ascent, &m.descent, &m.lineGap);
    const float emScale = stbtt_ScaleForMappingEmToPixels(&info, 1.0f);
    m.upem = emScale > 0.0f ? static_cast<int>(std::lround(1.0f / emScale)) : 0;
    if (m.upem <= 0) {
        reportError(path, "cannot derive unitsPerEm");
        return false;
    }
    m.family = lookupName(info, kNameIdFamily);
    if (m.family.empty())
        m.family = lookupName(info, kNameIdFamilyFallback);
    m.style = lookupName(info, kNameIdStyle);
    if (m.style.empty())
        m.style = lookupName(info, kNameIdStyleFallback);
    return true;
}

void printRow(const std::string& path, int face, const FaceMetrics& m)
{
    const int lineHeight = m.ascent - m.descent;
    const double factor = static_cast<double>(lineHeight) / static_cast<double>(m.upem);
    std::printf("%s,%d,%s,%s,%d,%d,%d,%d,%d,%.3f,%.2f\n", csvField(path).c_str(), face,
                csvField(m.family).c_str(), csvField(m.style).c_str(), m.upem, m.ascent, m.descent,
                m.lineGap, lineHeight, factor, 16.0 / factor);
}

bool probeTarget(const Target& target)
{
    std::vector<unsigned char> data;
    if (!readWholeFile(target.path, data))
        return false;

    if (target.face >= 0) {
        const int offset = stbtt_GetFontOffsetForIndex(data.data(), target.face);
        if (offset < 0) {
            reportError(target.path, "face index " + std::to_string(target.face) + " out of range");
            return false;
        }
        FaceMetrics m;
        if (!measureFace(data, offset, target.path, m))
            return false;
        printRow(target.path, target.face, m);
        return true;
    }

    int measured = 0;
    bool ok = true;
    for (int face = 0;; ++face) {
        const int offset = stbtt_GetFontOffsetForIndex(data.data(), face);
        if (offset < 0)
            break;
        FaceMetrics m;
        if (!measureFace(data, offset, target.path, m)) {
            ok = false;
            continue;
        }
        printRow(target.path, face, m);
        ++measured;
    }
    if (measured == 0) {
        reportError(target.path, "no loadable face found");
        return false;
    }
    return ok;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::fprintf(stderr, "usage: fontprobe <font-file>[:<face>] ...\n");
        return 2;
    }

    std::printf("path,face,family,style,upem,ascent,descent,lineGap,lineHeight,factor,emAtSize16\n");
    bool ok = true;
    for (int i = 1; i < argc; ++i) {
        if (!probeTarget(parseTarget(argv[i])))
            ok = false;
    }
    return ok ? 0 : 1;
}
