// spike.cpp —— M15 批④a 图标光栅化 spike 的夹具：
// selftest（§4.4 16 例）/ render（ICONS 全量 + 计时 + 出图出数）/ compare（qlmanage 参考对照）/
// fuzz（§4.5）。 依赖：标准库 + IconRaster.h（Editor/Tooling）+ stb（仅本 TU 读写 PNG）。只读
// <dir>/icons.tsv，不直接读 ui.mjs。

#include "IconRaster.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kPx = 64;
constexpr int kCols = 12;
constexpr int kMargin = 16;
constexpr int kGap = 8;
constexpr int kIntra = 4;
constexpr int kPreviewBg[3] = {0x29, 0x29, 0x2C};
constexpr int kPreviewInk[3] = {0xD7, 0xDA, 0xDD};

struct Icon {
    std::string key;
    std::string markup;
};

std::string Fmt(double v, int prec) {
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(prec);
    o << v;
    return o.str();
}

std::string CsvSafe(const std::string& s) {
    std::string r;
    for (char c : s) r += (c == ',' || c == '\n' || c == '\r') ? ' ' : c;
    return r;
}

bool EnsureDir(const std::string& p, std::string& err) {
    std::error_code ec;
    std::filesystem::create_directories(p, ec);
    if (ec) {
        err = "error: 无法创建目录 " + p + "（" + ec.message() + "）";
        return false;
    }
    return true;
}

bool LoadTsv(const std::string& path, std::vector<Icon>& icons, std::string& err) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        err = "error: 读不到 " + path;
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const std::size_t tab = line.find('\t');
        if (tab == std::string::npos) {
            err = "error: " + path + " 行缺制表符";
            return false;
        }
        icons.push_back({line.substr(0, tab), line.substr(tab + 1)});
    }
    if (icons.empty()) {
        err = "error: " + path + " 为空";
        return false;
    }
    return true;
}

struct Ink {
    double area = 0;
    int x0 = 0;
    int x1 = -1;
    int y0 = 0;
    int y1 = -1;
};

Ink Measure(const iconraster::Mask& m) {
    Ink r;
    r.x0 = m.w;
    r.y0 = m.h;
    for (int y = 0; y < m.h; ++y) {
        for (int x = 0; x < m.w; ++x) {
            const std::uint8_t a = m.a[static_cast<std::size_t>(y) * m.w + x];
            r.area += a / 255.0;
            if (a >= 128) {
                r.x0 = std::min(r.x0, x);
                r.x1 = std::max(r.x1, x);
                r.y0 = std::min(r.y0, y);
                r.y1 = std::max(r.y1, y);
            }
        }
    }
    if (r.x1 < 0) r.x0 = r.y0 = r.x1 = r.y1 = -1;
    return r;
}

std::string BboxStr(int x0, int x1, int y0, int y1) {
    if (x1 < 0) return "empty";
    return std::to_string(x0) + ".." + std::to_string(x1) + "/" + std::to_string(y0) + ".." +
           std::to_string(y1);
}

struct Canvas {
    int w = 0;
    int h = 0;
    std::vector<std::uint8_t> px;

    Canvas(int width, int height, int r, int g, int b, int a)
        : w(width), h(height), px(static_cast<std::size_t>(width) * height * 4) {
        for (int i = 0; i < width * height; ++i) {
            px[static_cast<std::size_t>(i) * 4 + 0] = static_cast<std::uint8_t>(r);
            px[static_cast<std::size_t>(i) * 4 + 1] = static_cast<std::uint8_t>(g);
            px[static_cast<std::size_t>(i) * 4 + 2] = static_cast<std::uint8_t>(b);
            px[static_cast<std::size_t>(i) * 4 + 3] = static_cast<std::uint8_t>(a);
        }
    }

    void Put(int x, int y, int r, int g, int b, int a) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        const std::size_t o = (static_cast<std::size_t>(y) * w + x) * 4;
        px[o + 0] = static_cast<std::uint8_t>(r);
        px[o + 1] = static_cast<std::uint8_t>(g);
        px[o + 2] = static_cast<std::uint8_t>(b);
        px[o + 3] = static_cast<std::uint8_t>(a);
    }

    // 覆盖率压到底色上：lerp(bg, ink, alpha/255)
    void PutLerp(int x, int y, int alpha) {
        if (alpha <= 0) return;
        auto ch = [alpha](int b0, int i0) {
            return static_cast<int>(std::lround(b0 + (i0 - b0) * (alpha / 255.0)));
        };
        Put(x, y, ch(kPreviewBg[0], kPreviewInk[0]), ch(kPreviewBg[1], kPreviewInk[1]),
            ch(kPreviewBg[2], kPreviewInk[2]), 255);
    }
};

bool SavePng(const std::string& path, const Canvas& c) {
    return stbi_write_png(path.c_str(), c.w, c.h, 4, c.px.data(), c.w * 4) != 0;
}

void BlitMask(Canvas& c, int ox, int oy, const iconraster::Mask& m) {
    for (int y = 0; y < m.h; ++y) {
        for (int x = 0; x < m.w; ++x)
            c.PutLerp(ox + x, oy + y, m.a[static_cast<std::size_t>(y) * m.w + x]);
    }
}

void BlitAlpha(Canvas& c, int ox, int oy, const std::vector<std::uint8_t>& a, int w, int h) {
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x)
            c.PutLerp(ox + x, oy + y, a[static_cast<std::size_t>(y) * w + x]);
    }
}

std::string ReplaceAll(std::string s, const std::string& from, const std::string& to) {
    std::size_t at = 0;
    while ((at = s.find(from, at)) != std::string::npos) {
        s.replace(at, from.size(), to);
        at += to.size();
    }
    return s;
}

std::string RefSvg(const std::string& markup) {
    return "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 64 64\"><rect width=\"64\" "
           "height=\"64\" "
           "fill=\"#000000\"/><g transform=\"scale(4)\" fill=\"none\" stroke=\"#ffffff\" "
           "stroke-width=\"1.5\" "
           "stroke-linecap=\"round\" stroke-linejoin=\"round\">" +
           ReplaceAll(markup, "currentColor", "#ffffff") + "</g></svg>";
}

// ---- 普查（与 export-icons.mjs 同法：逐标签取属性、逐 d 取命令字母）----

struct Census {
    int keys = 0;
    int tags = 0;
    std::map<std::string, int> elem;
    std::vector<std::pair<std::string, int>> fill; // 首见顺序
    int strokeNone = 0;
    std::map<char, int> cmd;
};

Census BuildCensus(const std::vector<Icon>& icons) {
    Census c;
    c.keys = static_cast<int>(icons.size());
    for (const Icon& ic : icons) {
        const std::string& s = ic.markup;
        std::size_t i = 0;
        while ((i = s.find('<', i)) != std::string::npos) {
            const std::size_t j = i + 1;
            if (j >= s.size() || !std::isalpha(static_cast<unsigned char>(s[j]))) {
                ++i;
                continue;
            }
            std::size_t k = j;
            while (k < s.size() && (std::isalnum(static_cast<unsigned char>(s[k])) || s[k] == '-'))
                ++k;
            const std::string name = s.substr(j, k - j);
            const std::size_t endTag = s.find("/>", k);
            const std::size_t end = (endTag == std::string::npos) ? s.size() : endTag;
            ++c.tags;
            ++c.elem[name];
            auto attr = [&](const char* key, std::string* val) -> bool {
                const std::string pat = std::string(key) + "=\"";
                const std::size_t at = s.find(pat, k);
                if (at == std::string::npos || at >= end) return false;
                const std::size_t vs = at + pat.size();
                const std::size_t ve = s.find('"', vs);
                if (ve == std::string::npos || ve > end) return false;
                if (val) *val = s.substr(vs, ve - vs);
                return true;
            };
            std::string fv;
            if (attr("fill", &fv)) {
                bool seen = false;
                for (auto& f : c.fill) {
                    if (f.first == fv) {
                        ++f.second;
                        seen = true;
                        break;
                    }
                }
                if (!seen) c.fill.push_back({fv, 1});
            }
            std::string sv;
            if (attr("stroke", &sv) && sv == "none") ++c.strokeNone;
            std::string dv;
            if (attr("d", &dv)) {
                const std::string cmds = "MmLlHhVvCcSsQqTtAaZz";
                for (char ch : dv) {
                    if (cmds.find(ch) != std::string::npos) ++c.cmd[ch];
                }
            }
            i = end + 2;
        }
    }
    return c;
}

std::string CensusLine(const Census& c) {
    std::ostringstream o;
    o << "census keys=" << c.keys << " tags=" << c.tags;
    for (const auto& e : c.elem) o << " " << e.first << "=" << e.second;
    for (const auto& f : c.fill) o << " fill:" << f.first << "=" << f.second;
    o << " stroke:none=" << c.strokeNone;
    for (const auto& x : c.cmd) o << " cmd:" << x.first << "=" << x.second;
    return o.str();
}

// ---- selftest ----

struct Case {
    const char* name;
    const char* markup;
    double area;
    int x0, x1, y0, y1;
};

const Case kCases[] = {
    {"rect8",
     "<rect x=\"4\" y=\"4\" width=\"8\" height=\"8\" fill=\"currentColor\" stroke=\"none\"/>",
     1024.00, 16, 47, 16, 47},
    {"circleR4", "<circle cx=\"8\" cy=\"8\" r=\"4\" fill=\"currentColor\" stroke=\"none\"/>",
     804.25, 16, 47, 16, 47},
    {"roundRect",
     "<rect x=\"2\" y=\"2\" width=\"12\" height=\"12\" rx=\"2\" fill=\"currentColor\" "
     "stroke=\"none\"/>",
     2249.06, 8, 55, 8, 55},
    {"line", "<line x1=\"2\" y1=\"8\" x2=\"14\" y2=\"8\"/>", 316.27, 5, 58, 29, 34},
    {"ring", "<circle cx=\"8\" cy=\"8\" r=\"4\"/>", 603.19, 13, 50, 13, 50},
    {"polyline90", "<polyline points=\"2,8 8,2 14,8\"/>", 433.64, 5, 58, 5, 34},
    {"halfDisc",
     "<path d=\"M2.5 11.5a5.5 5.5 0 1 1 11 0z\" fill=\"currentColor\" stroke=\"none\"/>", 760.27,
     10, 53, 24, 45},
    {"majorSeg", "<path d=\"M12.6 6.2A5 5 0 1 0 13 8.6z\" fill=\"currentColor\" stroke=\"none\"/>",
     1252.73, 12, 52, 12, 52},
    {"cubicLeaf", "<path d=\"M4 12C4 4 12 4 12 12z\" fill=\"currentColor\" stroke=\"none\"/>",
     614.40, 16, 47, 24, 47},
    {"nonzero", "<path d=\"M2 2h8v8h-8zM6 6h8v8h-8z\" fill=\"currentColor\" stroke=\"none\"/>",
     1792.00, 8, 55, 8, 55},
    {"triangle", "<polygon points=\"5,3 13,8 5,13\" fill=\"currentColor\" stroke=\"none\"/>",
     640.00, 20, 51, 12, 51},
    {"polylineSharp", "<polyline points=\"2,14 8,2 14,14\"/>", 664.48, 5, 58, 5, 58},
    {"implicitL", "<path d=\"M2 2 14 2 14 14 2 14z\" fill=\"currentColor\" stroke=\"none\"/>",
     2304.00, 8, 55, 8, 55},
    {"HV", "<path d=\"M2 2H14V14H2z\" fill=\"currentColor\" stroke=\"none\"/>", 2304.00, 8, 55, 8,
     55},
    {"dotDecimal", "<path d=\"M2.5 2.5h11v11h-11z\" fill=\"currentColor\" stroke=\"none\"/>",
     1936.00, 10, 53, 10, 53},
    {"lCompact", "<path d=\"M2 2h12v12h-12l.5-.5z\" fill=\"currentColor\" stroke=\"none\"/>",
     2256.00, 8, 55, 8, 55},
};

// §4.4 的 sampling-bias 行只统计 ss=4 / 8 / 16，三个值都走公开入口 RenderMarkup。

int CmdSelftest(const std::string& dir) {
    std::string err;
    if (!EnsureDir(dir, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const std::string csv = dir + "/selftest.csv";
    std::ofstream out(csv, std::ios::binary);
    if (!out) {
        std::fprintf(stderr, "error: 无法写 %s\n", csv.c_str());
        return 1;
    }
    out << "name,expectedArea,actualArea,relErrPct,bboxExpected,bboxActual,pass\n";
    int pass = 0;
    const int total = static_cast<int>(sizeof(kCases) / sizeof(kCases[0]));
    for (const Case& c : kCases) {
        iconraster::Mask m;
        std::string e;
        const bool ok = iconraster::RenderMarkup(c.markup, 1.5f, kPx, 16, m, e);
        Ink ink;
        if (ok) ink = Measure(m);
        const double rel = ok ? (ink.area - c.area) / c.area * 100.0 : 0.0;
        const bool bboxOk = ok && std::abs(ink.x0 - c.x0) <= 1 && std::abs(ink.x1 - c.x1) <= 1 &&
                            std::abs(ink.y0 - c.y0) <= 1 && std::abs(ink.y1 - c.y1) <= 1;
        const bool caseOk = ok && std::fabs(ink.area - c.area) <= c.area * 0.02 && bboxOk;
        if (caseOk) ++pass;
        const std::string expBox = BboxStr(c.x0, c.x1, c.y0, c.y1);
        const std::string actBox = ok ? BboxStr(ink.x0, ink.x1, ink.y0, ink.y1) : "render-fail";
        out << c.name << "," << Fmt(c.area, 2) << "," << Fmt(ink.area, 2) << "," << Fmt(rel, 3)
            << "," << expBox << "," << actBox << "," << (caseOk ? "PASS" : "FAIL") << "\n";
        std::printf("selftest %-13s area=%-9s exp=%-9s rel=%7s%% bbox=%-14s exp=%-14s %s%s\n",
                    c.name, Fmt(ink.area, 2).c_str(), Fmt(c.area, 2).c_str(), Fmt(rel, 3).c_str(),
                    actBox.c_str(), expBox.c_str(), caseOk ? "PASS" : "FAIL",
                    ok ? "" : (" (" + e + ")").c_str());
    }
    std::printf("selftest: %d/%d PASS\n", pass, total);
    // §4.4：45° 长边在规则网格 ss=4 盒式采样有相干偏差，自检在 ss=16 下判几何；此行数据进 §9。
    double bias[3] = {0, 0, 0};
    const int sss[3] = {4, 8, 16};
    for (int k = 0; k < 3; ++k) {
        iconraster::Mask m;
        std::string e;
        iconraster::RenderMarkup(kCases[5].markup, 1.5f, kPx, sss[k], m, e);
        bias[k] = (Measure(m).area - kCases[5].area) / kCases[5].area * 100.0;
    }
    std::printf("sampling-bias polyline90: ss4=%.2f%% ss8=%.2f%% ss16=%.2f%%\n", bias[0], bias[1],
                bias[2]);
    return pass == total ? 0 : 1;
}

// ---- render ----

double TimeAll(const std::vector<Icon>& icons, int ss, float sw, int repeats) {
    auto run = [&]() {
        iconraster::Mask m;
        std::string e;
        for (const Icon& ic : icons) iconraster::RenderMarkup(ic.markup, sw, kPx, ss, m, e);
    };
    run();
    double best = 1e9;
    for (int r = 0; r < repeats; ++r) {
        const auto t0 = std::chrono::steady_clock::now();
        run();
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
                .count();
        best = std::min(best, ms);
    }
    return best;
}

int CmdRender(const std::string& dir) {
    std::string err;
    if (!EnsureDir(dir, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    std::vector<Icon> icons;
    if (!LoadTsv(dir + "/icons.tsv", icons, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    if (!EnsureDir(dir + "/ref-svg", err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }

    const int n = static_cast<int>(icons.size());
    std::vector<iconraster::Mask> masks(static_cast<std::size_t>(n));
    std::vector<std::string> errs(static_cast<std::size_t>(n));
    int okN = 0, unsN = 0, errN = 0;
    for (int i = 0; i < n; ++i) {
        if (iconraster::RenderMarkup(icons[i].markup, 1.5f, kPx, 4, masks[i], errs[i])) {
            ++okN;
        } else if (errs[i].rfind("unsupported:", 0) == 0) {
            ++unsN;
        } else {
            ++errN;
        }
    }

    // 逐键耗时（单次；P2）
    std::vector<double> ms4(static_cast<std::size_t>(n), 0), ms8(static_cast<std::size_t>(n), 0),
        ms14(static_cast<std::size_t>(n), 0);
    for (int i = 0; i < n; ++i) {
        iconraster::Mask m;
        std::string e;
        auto t0 = std::chrono::steady_clock::now();
        iconraster::RenderMarkup(icons[i].markup, 1.5f, kPx, 4, m, e);
        ms4[static_cast<std::size_t>(i)] =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
                .count();
        t0 = std::chrono::steady_clock::now();
        iconraster::RenderMarkup(icons[i].markup, 1.5f, kPx, 8, m, e);
        ms8[static_cast<std::size_t>(i)] =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
                .count();
        t0 = std::chrono::steady_clock::now();
        iconraster::RenderMarkup(icons[i].markup, 1.4f, kPx, 4, m, e);
        ms14[static_cast<std::size_t>(i)] =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
                .count();
    }

    const double total4 = TimeAll(icons, 4, 1.5f, 5);
    const double total8 = TimeAll(icons, 8, 1.5f, 5);
    const double total14 = TimeAll(icons, 4, 1.4f, 5);

    const int rows = (n + kCols - 1) / kCols;

    // atlas.png：12 列 × rows 行、每格 64px、像素 (255,255,255,alpha)
    {
        Canvas c(kCols * kPx, rows * kPx, 255, 255, 255, 0);
        for (int i = 0; i < n; ++i) {
            if (!errs[static_cast<std::size_t>(i)].empty()) continue; // 失败键掩膜为空，出图跳过
            const int ox = (i % kCols) * kPx, oy = (i / kCols) * kPx;
            for (int y = 0; y < kPx; ++y) {
                for (int x = 0; x < kPx; ++x) {
                    c.Put(ox + x, oy + y, 255, 255, 255,
                          masks[static_cast<std::size_t>(i)]
                              .a[static_cast<std::size_t>(y) * kPx + x]);
                }
            }
        }
        if (!SavePng(dir + "/atlas.png", c)) {
            std::fprintf(stderr, "error: 无法写 %s\n", (dir + "/atlas.png").c_str());
            return 1;
        }
    }
    // preview.png：同布局，压在 #29292C 底上、墨色 #D7DADD，格间距 8、外边距 16
    {
        Canvas c(kMargin * 2 + kCols * kPx + (kCols - 1) * kGap,
                 kMargin * 2 + rows * kPx + (rows - 1) * kGap, kPreviewBg[0], kPreviewBg[1],
                 kPreviewBg[2], 255);
        for (int i = 0; i < n; ++i) {
            if (!errs[static_cast<std::size_t>(i)].empty()) continue;
            BlitMask(c, kMargin + (i % kCols) * (kPx + kGap), kMargin + (i / kCols) * (kPx + kGap),
                     masks[static_cast<std::size_t>(i)]);
        }
        if (!SavePng(dir + "/preview.png", c)) {
            std::fprintf(stderr, "error: 无法写 %s\n", (dir + "/preview.png").c_str());
            return 1;
        }
    }
    // preview16.png：64 盒式下采样到 16（4×4 平均后取整），同底同墨
    {
        const int cell = 16;
        Canvas c(kMargin * 2 + kCols * cell + (kCols - 1) * kGap,
                 kMargin * 2 + rows * cell + (rows - 1) * kGap, kPreviewBg[0], kPreviewBg[1],
                 kPreviewBg[2], 255);
        std::vector<std::uint8_t> small(static_cast<std::size_t>(cell) * cell);
        for (int i = 0; i < n; ++i) {
            if (!errs[static_cast<std::size_t>(i)].empty()) continue;
            const iconraster::Mask& m = masks[static_cast<std::size_t>(i)];
            for (int y = 0; y < cell; ++y) {
                for (int x = 0; x < cell; ++x) {
                    int sum = 0;
                    for (int j = 0; j < 4; ++j) {
                        for (int k = 0; k < 4; ++k) {
                            sum += m.a[static_cast<std::size_t>(y * 4 + j) * kPx + x * 4 + k];
                        }
                    }
                    small[static_cast<std::size_t>(y) * cell + x] =
                        static_cast<std::uint8_t>((sum + 8) / 16);
                }
            }
            BlitAlpha(c, kMargin + (i % kCols) * (cell + kGap),
                      kMargin + (i / kCols) * (cell + kGap), small, cell, cell);
        }
        if (!SavePng(dir + "/preview16.png", c)) {
            std::fprintf(stderr, "error: 无法写 %s\n", (dir + "/preview16.png").c_str());
            return 1;
        }
    }

    // 参考 SVG（qlmanage 用）+ metrics.csv
    const std::string csv = dir + "/metrics.csv";
    std::ofstream out(csv, std::ios::binary);
    if (!out) {
        std::fprintf(stderr, "error: 无法写 %s\n", csv.c_str());
        return 1;
    }
    out << "key,ok,err,inkPx,bbox,msSs4,msSs8,msSw14\n";
    for (int i = 0; i < n; ++i) {
        const std::string svg = dir + "/ref-svg/" + icons[i].key + ".svg";
        std::ofstream f(svg, std::ios::binary);
        if (!f) {
            std::fprintf(stderr, "error: 无法写 %s\n", svg.c_str());
            return 1;
        }
        f << RefSvg(icons[i].markup);
        const Ink ink = Measure(masks[static_cast<std::size_t>(i)]);
        int inkPx = 0;
        for (std::uint8_t a : masks[static_cast<std::size_t>(i)].a) inkPx += (a >= 128) ? 1 : 0;
        const bool ok = errs[static_cast<std::size_t>(i)].empty();
        out << icons[i].key << "," << (ok ? 1 : 0) << ","
            << CsvSafe(errs[static_cast<std::size_t>(i)]) << "," << inkPx << ","
            << BboxStr(ink.x0, ink.x1, ink.y0, ink.y1) << ","
            << Fmt(ms4[static_cast<std::size_t>(i)], 3) << ","
            << Fmt(ms8[static_cast<std::size_t>(i)], 3) << ","
            << Fmt(ms14[static_cast<std::size_t>(i)], 3) << "\n";
    }

    std::printf("%s\n", CensusLine(BuildCensus(icons)).c_str());
    std::printf("icons: ok=%d unsupported=%d error=%d\n", okN, unsN, errN);
    std::printf("timing: ss4/sw1.5=%s ms  ss8/sw1.5=%s ms  ss4/sw1.4=%s ms\n",
                Fmt(total4, 2).c_str(), Fmt(total8, 2).c_str(), Fmt(total14, 2).c_str());
    return (okN == n) ? 0 : 1;
}

// ---- compare ----

struct RefImage {
    std::vector<std::uint8_t> r; // R 通道 = 覆盖率（白线压黑底）
};

int CmdCompare(const std::string& dir) {
    std::vector<Icon> icons;
    std::string err;
    if (!LoadTsv(dir + "/icons.tsv", icons, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    const int n = static_cast<int>(icons.size());
    std::vector<RefImage> refs(static_cast<std::size_t>(n));
    std::vector<std::vector<std::uint8_t>> mine4(static_cast<std::size_t>(n));
    std::vector<std::vector<std::uint8_t>> mine8(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        const std::string path = dir + "/ref/" + icons[i].key + ".svg.png";
        int w = 0, h = 0, comp = 0;
        unsigned char* data = stbi_load(path.c_str(), &w, &h, &comp, 4);
        if (!data) {
            std::fprintf(stderr, "error: 读不到 %s\n", path.c_str());
            return 1;
        }
        if (w != kPx || h != kPx) {
            std::fprintf(stderr, "error: %s 尺寸 %dx%d 非 64x64\n", path.c_str(), w, h);
            stbi_image_free(data);
            return 1;
        }
        RefImage& ref = refs[static_cast<std::size_t>(i)];
        ref.r.resize(static_cast<std::size_t>(kPx) * kPx);
        for (int p = 0; p < kPx * kPx; ++p)
            ref.r[static_cast<std::size_t>(p)] = data[static_cast<std::size_t>(p) * 4];
        stbi_image_free(data);
        iconraster::Mask m;
        std::string e;
        if (!iconraster::RenderMarkup(icons[i].markup, 1.5f, kPx, 4, m, e)) {
            std::fprintf(stderr, "error: %s 重渲染失败 %s\n", icons[i].key.c_str(), e.c_str());
            return 1;
        }
        mine4[static_cast<std::size_t>(i)] = m.a;
        if (!iconraster::RenderMarkup(icons[i].markup, 1.5f, kPx, 8, m, e)) {
            std::fprintf(stderr, "error: %s 重渲染失败 %s\n", icons[i].key.c_str(), e.c_str());
            return 1;
        }
        mine8[static_cast<std::size_t>(i)] = m.a;
    }

    const std::string csv = dir + "/compare.csv";
    std::ofstream out(csv, std::ios::binary);
    if (!out) {
        std::fprintf(stderr, "error: 无法写 %s\n", csv.c_str());
        return 1;
    }
    out << "key,maeSs4,maeSs8,maxAbsSs4\n";
    double sum4 = 0, sum8 = 0, max4 = 0, max8 = 0;
    std::string maxKey4, maxKey8;
    int flagged = 0;
    for (int i = 0; i < n; ++i) {
        const RefImage& ref = refs[static_cast<std::size_t>(i)];
        double s4 = 0, s8 = 0;
        int mx = 0;
        for (std::size_t p = 0; p < ref.r.size(); ++p) {
            const int d4 = std::abs(static_cast<int>(mine4[static_cast<std::size_t>(i)][p]) -
                                    static_cast<int>(ref.r[p]));
            const int d8 = std::abs(static_cast<int>(mine8[static_cast<std::size_t>(i)][p]) -
                                    static_cast<int>(ref.r[p]));
            s4 += d4;
            s8 += d8;
            mx = std::max(mx, d4);
        }
        const double m4 = s4 / (kPx * kPx), m8 = s8 / (kPx * kPx);
        if (m4 > 4.0) ++flagged;
        sum4 += m4;
        sum8 += m8;
        if (m4 > max4) {
            max4 = m4;
            maxKey4 = icons[i].key;
        }
        if (m8 > max8) {
            max8 = m8;
            maxKey8 = icons[i].key;
        }
        out << icons[i].key << "," << Fmt(m4, 3) << "," << Fmt(m8, 3) << "," << mx << "\n";
    }

    // compare.png：每键 [mine | ref | diff]，组内间隔 4、组间 16、每行 6 键、行间 8、外边距 16
    const int groupW = 3 * kPx + 2 * kIntra;
    const int perRow = 6;
    const int rows = (n + perRow - 1) / perRow;
    {
        Canvas c(kMargin * 2 + perRow * groupW + (perRow - 1) * kMargin,
                 kMargin * 2 + rows * kPx + (rows - 1) * kGap, kPreviewBg[0], kPreviewBg[1],
                 kPreviewBg[2], 255);
        for (int i = 0; i < n; ++i) {
            const int gx = kMargin + (i % perRow) * (groupW + kMargin);
            const int gy = kMargin + (i / perRow) * (kPx + kGap);
            const RefImage& ref = refs[static_cast<std::size_t>(i)];
            BlitAlpha(c, gx, gy, mine4[static_cast<std::size_t>(i)], kPx, kPx);
            BlitAlpha(c, gx + kPx + kIntra, gy, ref.r, kPx, kPx);
            for (int y = 0; y < kPx; ++y) {
                for (int x = 0; x < kPx; ++x) {
                    const std::size_t p = static_cast<std::size_t>(y) * kPx + x;
                    int d = std::abs(static_cast<int>(mine4[static_cast<std::size_t>(i)][p]) -
                                     static_cast<int>(ref.r[p])) *
                            4;
                    d = std::min(255, d);
                    c.Put(gx + 2 * (kPx + kIntra) + x, gy + y, d, d, d, 255);
                }
            }
        }
        if (!SavePng(dir + "/compare.png", c)) {
            std::fprintf(stderr, "error: 无法写 %s\n", (dir + "/compare.png").c_str());
            return 1;
        }
    }

    // zoom.png（P2）：12 键 × [mine | ref] 4× 最近邻放大，3 键一行
    {
        const char* keys[] = {"folder", "save", "undo",     "gauge",      "brush",  "prefab",
                              "rotate", "loop", "lockOpen", "transition", "branch", "eyeOff"};
        const int cell = 4 * kPx;
        const int perRowZ = 3;
        const int rowsZ = 4;
        Canvas c(kMargin * 2 + perRowZ * (2 * cell + kIntra) + (perRowZ - 1) * kMargin,
                 kMargin * 2 + rowsZ * cell + (rowsZ - 1) * kGap, kPreviewBg[0], kPreviewBg[1],
                 kPreviewBg[2], 255);
        for (int z = 0; z < 12; ++z) {
            int idx = -1;
            for (int i = 0; i < n; ++i) {
                if (icons[i].key == keys[z]) {
                    idx = i;
                    break;
                }
            }
            if (idx < 0) continue;
            const int gx = kMargin + (z % perRowZ) * (2 * cell + kIntra + kMargin);
            const int gy = kMargin + (z / perRowZ) * (cell + kGap);
            for (int y = 0; y < kPx; ++y) {
                for (int x = 0; x < kPx; ++x) {
                    const int a =
                        mine4[static_cast<std::size_t>(idx)][static_cast<std::size_t>(y) * kPx + x];
                    const int rr = refs[static_cast<std::size_t>(idx)]
                                       .r[static_cast<std::size_t>(y) * kPx + x];
                    for (int j = 0; j < 4; ++j) {
                        for (int k = 0; k < 4; ++k) {
                            c.PutLerp(gx + x * 4 + k, gy + y * 4 + j, a);
                            c.PutLerp(gx + cell + kIntra + x * 4 + k, gy + y * 4 + j, rr);
                        }
                    }
                }
            }
        }
        if (!SavePng(dir + "/zoom.png", c)) {
            std::fprintf(stderr, "error: 无法写 %s\n", (dir + "/zoom.png").c_str());
            return 1;
        }
    }

    std::printf("compare: refs=%d maeSs4 mean=%s max=%s(%s) flagged(>4.0)=%d\n", n,
                Fmt(sum4 / n, 3).c_str(), Fmt(max4, 3).c_str(), maxKey4.c_str(), flagged);
    std::printf("compare: maeSs8 mean=%s max=%s(%s)\n", Fmt(sum8 / n, 3).c_str(),
                Fmt(max8, 3).c_str(), maxKey8.c_str());
    return 0;
}

// ---- fuzz ----

std::string Quote(const std::string& s) {
    std::string r = "\"";
    for (char c : s) {
        if (c == '\n')
            r += "\\n";
        else if (c == '\t')
            r += "\\t";
        else
            r += c;
    }
    return r + "\"";
}

int CmdFuzz() {
    const char* inputs[] = {
        "",
        " ",
        "<",
        "<path",
        "<path d=\"M\"/>",
        "<foo/>",
        "<rect/>",
        "<circle r=\"abc\"/>",
        "<path d=\"M1e30 1e30h1e30\"/>",
        "<path d=\"MNaN NaN\"/>",
        "<path d=\"M2 2a0 0 0 1 1 4 0\"/>",
        "<circle cx=\"8\" cy=\"8\" r=\"-1\"/>",
        "<rect x=\"2\" y=\"2\" width=\"-5\" height=\"0\"/>",
        "<path d=\"M2 2c1 1 1 1 1 1\"/>",
        "<path d=\"M1 1z\"/>",
        "<path d=\"M8 8q1 1 2 2\"/>",
        "<path d=\"M8 8t1 1\"/>",
        "<path d=\"M1 1A1 1 0 0\"/>",
    };
    int n = 0;
    for (const char* s : inputs) {
        iconraster::Mask m;
        std::string e;
        const bool ok = iconraster::RenderMarkup(s, 1.5f, kPx, 4, m, e);
        std::printf("fuzz [%02d] ok=%d %-40s %s%s\n", ++n, ok ? 1 : 0, Quote(s).c_str(),
                    ok ? "" : "err=", e.c_str());
    }
    struct Api {
        const char* name;
        float sw;
        int px;
        int ss;
    };
    const Api api[] = {
        {"strokeWidth=-1", -1.0f, kPx, 4},
        {"strokeWidth=NaN", std::nanf(""), kPx, 4},
        {"strokeWidth=0", 0.0f, kPx, 4},
        {"px=0", 1.5f, 0, 4},
        {"px=-5", 1.5f, -5, 4},
        {"px=5000", 1.5f, 5000, 4},
        {"supersample=0", 1.5f, kPx, 0},
        {"supersample=17", 1.5f, kPx, 17},
    };
    for (const Api& a : api) {
        iconraster::Mask m;
        std::string e;
        const bool ok = iconraster::RenderMarkup("<rect x=\"2\" y=\"2\" width=\"12\" height=\"12\" "
                                                 "fill=\"currentColor\" stroke=\"none\"/>",
                                                 a.sw, a.px, a.ss, m, e);
        std::printf("fuzz [%02d] ok=%d %-16s %s%s\n", ++n, ok ? 1 : 0, a.name,
                    ok ? "" : "err=", e.c_str());
    }
    return 0;
}

void Usage() {
    std::fprintf(stderr, "usage: spike <selftest|render|compare> <dir>\n       spike fuzz\n");
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        Usage();
        return 2;
    }
    const std::string cmd = argv[1];
    if (cmd == "fuzz") return CmdFuzz();
    if (cmd == "selftest" || cmd == "render" || cmd == "compare") {
        if (argc < 3) {
            Usage();
            return 2;
        }
        const std::string dir = argv[2];
        if (cmd == "selftest") return CmdSelftest(dir);
        if (cmd == "render") return CmdRender(dir);
        return CmdCompare(dir);
    }
    std::fprintf(stderr, "error: 未知子命令 %s\n", cmd.c_str());
    return 1;
}
