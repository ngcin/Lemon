#pragma once
// IconRaster.h —— 迷你 SVG 光栅化器（M15 批④a spike 验收 → 批④ 接产；header-only，只用标准库）。
// 语义 = docs/EditorUI/ui.mjs icon() 渲染语境：16×16 栅格、组描边宽度由调用方传入、圆头圆角。
// 算法（§4.1 规定）：弧/曲线展平 → 填充 nonzero 逐样本 → 描边 = 到折线距离 ≤ sw/2 → ss² 盒式平均。
// fill：缺省不填；currentColor 填；#1D1D1F 挖孔。path：M m L l H h V v C c S s A a Z z；Q q T t 与
// x-axis-rotation 非零报 unsupported（ICONS 全为 0）；弧半径 0 按 SVG 退化当直线；整圆弧 ≥ 96 段
// （按角度等比），三次贝塞尔每段固定 32 段。
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace iconraster {
// 行主序覆盖率掩膜，a[i] ∈ [0,255]；w == h == px。
struct Mask {
    int w = 0;
    int h = 0;
    std::vector<std::uint8_t> a;
};
namespace ir {
constexpr double kPi = 3.14159265358979323846;
struct Pt {
    double x = 0, y = 0;
};
// 折线（输出像素坐标）；closed 只影响描边是否补收尾边，填充一律按闭合处理。
struct Poly {
    std::vector<Pt> p;
    bool closed = false;
};
struct Line {
    Pt a, b;
};
// 一个元素的几何：填充 / 挖孔 / 描边（均为输出像素坐标的线段）。
struct ElemGeom {
    std::vector<Line> fill, hole, stroke;
};
struct Attr {
    std::string name, value;
};

// 通用扫描器：SVG 数字文法（-.6 / .5 / 1e3，逗号/空白/正负号分隔）。
struct Scan {
    std::string_view s;
    std::size_t i = 0;
    std::string err;
    Scan() = default;
    explicit Scan(std::string_view v) : s(v) {}
    bool eof() const { return i >= s.size(); }
    bool setErr(const std::string& m) {
        if (err.empty()) err = m;
        return false;
    }
    void skipSep() {
        while (i < s.size() &&
               (s[i] == ' ' || s[i] == ',' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
            ++i;
    }
    bool num(double& v) {
        skipSep();
        const std::string t(s.substr(i));
        char* end = nullptr;
        v = std::strtod(t.c_str(), &end);
        if (end == t.c_str() || !std::isfinite(v)) return setErr("error: 数值缺失或非有限");
        i += static_cast<std::size_t>(end - t.c_str());
        return true;
    }
    bool flag(int& f) {
        skipSep();
        if (eof() || (s[i] != '0' && s[i] != '1')) return setErr("error: 弧线标志缺失或非 0/1");
        f = s[i++] - '0';
        return true;
    }
};

// 椭圆弧（phi = 0）从 a0 到 a1，追加 k = 1..n 的点（不含起点）。
inline void EllipseArc(Poly& poly, double cx, double cy, double rx, double ry, double a0, double a1,
                       double scale) {
    const double d = a1 - a0;
    int n = static_cast<int>(std::ceil(96.0 * std::fabs(d) / (2.0 * kPi)));
    if (n < 2) n = 2;
    for (int k = 1; k <= n; ++k) {
        const double t = a0 + d * k / n;
        poly.p.push_back({(cx + rx * std::cos(t)) * scale, (cy + ry * std::sin(t)) * scale});
    }
}

// 路径 d 解析：输出折线（坐标已乘 scale）。大小写区分绝对/相对，弧线标志按单字符解析。
struct PathBuild {
    Scan sc;
    double scale = 1;
    std::vector<Poly> polys;
    Poly cur;
    Pt p, start, prevC2;
    bool prevCubic = false;
    void flush() {
        if (!cur.p.empty()) {
            polys.push_back(std::move(cur));
            cur = Poly{};
        }
    }
    void beginSub(Pt q) {
        flush();
        cur.p.push_back({q.x * scale, q.y * scale});
        start = q;
        p = q;
    }
    void push(Pt q) {
        cur.p.push_back({q.x * scale, q.y * scale});
        p = q;
    }
    void cubic(Pt a, Pt b, Pt c) {
        const Pt q0 = p;
        for (int k = 1; k <= 32; ++k) {
            const double t = k / 32.0, u = 1.0 - t, b0 = u * u * u, b1 = 3 * u * u * t,
                         b2 = 3 * u * t * t, b3 = t * t * t;
            cur.p.push_back({(b0 * q0.x + b1 * a.x + b2 * b.x + b3 * c.x) * scale,
                             (b0 * q0.y + b1 * a.y + b2 * b.y + b3 * c.y) * scale});
        }
        p = c;
        prevC2 = b;
        prevCubic = true;
    }
    // 端点参数化弧线 → 中心参数化；半径不足时按 SVG 放大。
    bool arc(Pt p0, double rx, double ry, double phiDeg, int large, int sweep, Pt p1) {
        if (rx == 0 || ry == 0) {
            push(p1);
            return true;
        } // SVG 退化：直线
        const double dx = (p0.x - p1.x) / 2, dy = (p0.y - p1.y) / 2;
        if (dx == 0 && dy == 0) return true; // 端点重合：省略
        if (phiDeg != 0) return sc.setErr("unsupported: 弧线 x-axis-rotation 非零");
        double rx2 = rx * rx, ry2 = ry * ry;
        const double lam = dx * dx / rx2 + dy * dy / ry2;
        if (lam > 1) {
            const double k = std::sqrt(lam);
            rx *= k;
            ry *= k;
            rx2 = rx * rx;
            ry2 = ry * ry;
        }
        const double den = rx2 * dy * dy + ry2 * dx * dx;
        double coef = den > 0 ? std::sqrt(std::max(0.0, (rx2 * ry2 - den) / den)) : 0.0;
        if (large == sweep) coef = -coef;
        const double cxp = coef * rx * dy / ry, cyp = -coef * ry * dx / rx;
        const double cx = cxp + (p0.x + p1.x) / 2, cy = cyp + (p0.y + p1.y) / 2;
        const double ux = (dx - cxp) / rx, uy = (dy - cyp) / ry, vx = (-dx - cxp) / rx,
                     vy = (-dy - cyp) / ry;
        const double t1 = std::atan2(uy, ux);
        double dt = std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
        if (sweep && dt < 0) dt += 2 * kPi;
        if (!sweep && dt > 0) dt -= 2 * kPi;
        int n = static_cast<int>(std::ceil(96.0 * std::fabs(dt) / (2.0 * kPi)));
        if (n < 2) n = 2;
        for (int k = 1; k <= n; ++k) {
            const double t = t1 + dt * k / n;
            cur.p.push_back({(cx + rx * std::cos(t)) * scale, (cy + ry * std::sin(t)) * scale});
        }
        p = p1;
        return true;
    }
    bool run() {
        char cmd = 0;
        bool started = false, need = false;
        auto P = [&](double x, double y) {
            return (cmd >= 'a' && cmd <= 'z') ? Pt{p.x + x, p.y + y} : Pt{x, y};
        };
        while (true) {
            sc.skipSep();
            if (sc.eof()) break;
            const char c = sc.s[sc.i];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                if (need) return sc.setErr(std::string("error: 命令 ") + cmd + " 缺参数");
                cmd = c;
                ++sc.i;
                if (cmd == 'Z' || cmd == 'z') {
                    if (!cur.p.empty()) cur.closed = true;
                    flush();
                    p = start;
                    cmd = 0;
                    prevCubic = false;
                } else {
                    need = true;
                }
                continue;
            }
            if (cmd == 0) return sc.setErr("error: 路径缺少命令字母");
            if (!started && cmd != 'M' && cmd != 'm') return sc.setErr("error: 路径须以 M/m 开始");
            need = false;
            const char lc = static_cast<char>(cmd | 0x20);
            double v[6] = {0, 0, 0, 0, 0, 0};
            const int nk = lc == 'm' || lc == 'l'   ? 2
                           : lc == 'h' || lc == 'v' ? 1
                           : lc == 'c'              ? 6
                           : lc == 's'              ? 4
                                                    : -1;
            if (nk > 0) {
                for (int k = 0; k < nk; ++k) {
                    if (!sc.num(v[k])) return false;
                }
                if (lc != 'm' && cur.p.empty()) return sc.setErr("error: 子路径缺失");
            }
            if (lc == 'm') {
                beginSub(P(v[0], v[1]));
                started = true;
                cmd = cmd == 'M' ? 'L' : 'l'; // 隐式 lineto
                prevCubic = false;
            } else if (lc == 'l') {
                push(P(v[0], v[1]));
                prevCubic = false;
            } else if (lc == 'h') {
                push(cmd == 'h' ? Pt{p.x + v[0], p.y} : Pt{v[0], p.y});
                prevCubic = false;
            } else if (lc == 'v') {
                push(cmd == 'v' ? Pt{p.x, p.y + v[0]} : Pt{p.x, v[0]});
                prevCubic = false;
            } else if (lc == 'c') {
                cubic(P(v[0], v[1]), P(v[2], v[3]), P(v[4], v[5]));
            } else if (lc == 's') {
                const Pt c1 = prevCubic ? Pt{2 * p.x - prevC2.x, 2 * p.y - prevC2.y} : p;
                cubic(c1, P(v[0], v[1]), P(v[2], v[3]));
            } else if (lc == 'a') {
                int large = 0, sweep = 0;
                if (!sc.num(v[0]) || !sc.num(v[1]) || !sc.num(v[2]) || !sc.flag(large) ||
                    !sc.flag(sweep) || !sc.num(v[3]) || !sc.num(v[4])) {
                    return false;
                }
                if (cur.p.empty()) return sc.setErr("error: 子路径缺失");
                if (!arc(p, v[0], v[1], v[2], large, sweep, P(v[3], v[4]))) return false;
                prevCubic = false;
            } else {
                return sc.setErr(std::string("unsupported: 路径命令 ") + cmd);
            }
        }
        if (need) return sc.setErr(std::string("error: 命令 ") + cmd + " 缺参数");
        flush();
        return true;
    }
};

// 扫描线 nonzero 填充 + 折线印章描边（逐输出行带处理，内存不随 px 平方增长）。
struct Raster {
    int ss = 1, wss = 1;
    std::vector<std::uint8_t> ink, hole;
    std::vector<std::pair<double, int>> cross;
    void Span(std::vector<std::uint8_t>& target, int rl, double xa, double xb) {
        if (!std::isfinite(xa) || !std::isfinite(xb) || !(xa < xb)) return;
        double c0 = std::ceil(xa * ss - 0.5), c1 = std::ceil(xb * ss - 0.5) - 1.0;
        if (c1 < 0 || c0 > wss - 1) return;
        c0 = std::max(0.0, c0);
        c1 = std::min<double>(wss - 1, c1);
        std::uint8_t* row = target.data() + static_cast<std::size_t>(rl) * wss;
        for (int c = static_cast<int>(c0); c <= static_cast<int>(c1); ++c) row[c] = 1;
    }
    void ScanFill(const std::vector<Line>& edges, int r0, int r1,
                  std::vector<std::uint8_t>& target) {
        for (int r = r0; r < r1; ++r) {
            const double y = (r + 0.5) / ss;
            cross.clear();
            for (const Line& e : edges) {
                const double ya = e.a.y, yb = e.b.y;
                if ((ya <= y && yb > y) || (yb <= y && ya > y))
                    cross.emplace_back(e.a.x + (y - ya) * (e.b.x - e.a.x) / (yb - ya),
                                       yb > ya ? 1 : -1);
            }
            if (cross.size() < 2) continue;
            std::sort(cross.begin(), cross.end(),
                      [](const std::pair<double, int>& l, const std::pair<double, int>& q) {
                          return l.first < q.first;
                      });
            int wind = 0;
            for (std::size_t k = 0; k + 1 < cross.size(); ++k) {
                wind += cross[k].second;
                if (wind != 0) Span(target, r - r0, cross[k].first, cross[k + 1].first);
            }
        }
    }
    void Stamp(const Line& s, double hw, int r0, int r1) {
        const double hw2 = hw * hw;
        const double minx = std::min(s.a.x, s.b.x) - hw, maxx = std::max(s.a.x, s.b.x) + hw;
        const double miny = std::min(s.a.y, s.b.y) - hw, maxy = std::max(s.a.y, s.b.y) + hw;
        double rr0 = std::ceil(miny * ss - 0.5), rr1 = std::floor(maxy * ss - 0.5);
        if (!std::isfinite(rr0) || !std::isfinite(rr1) || rr1 < r0 || rr0 > r1 - 1) return;
        double cc0 = std::ceil(minx * ss - 0.5), cc1 = std::floor(maxx * ss - 0.5);
        if (!std::isfinite(cc0) || !std::isfinite(cc1) || cc1 < 0 || cc0 > wss - 1) return;
        rr0 = std::max<double>(r0, rr0);
        rr1 = std::min<double>(r1 - 1, rr1);
        cc0 = std::max(0.0, cc0);
        cc1 = std::min<double>(wss - 1, cc1);
        const int ir0 = static_cast<int>(rr0), ir1 = static_cast<int>(rr1);
        const int ic0 = static_cast<int>(cc0), ic1 = static_cast<int>(cc1);
        const double dx = s.b.x - s.a.x, dy = s.b.y - s.a.y, len2 = dx * dx + dy * dy;
        for (int r = ir0; r <= ir1; ++r) {
            const double y = (r + 0.5) / ss;
            std::uint8_t* row = ink.data() + static_cast<std::size_t>(r - r0) * wss;
            for (int c = ic0; c <= ic1; ++c) {
                const double x = (c + 0.5) / ss;
                double t = len2 > 0 ? ((x - s.a.x) * dx + (y - s.a.y) * dy) / len2 : 0.0;
                t = t < 0 ? 0 : (t > 1 ? 1 : t);
                const double ex = s.a.x + t * dx - x, ey = s.a.y + t * dy - y;
                if (ex * ex + ey * ey <= hw2) row[c] = 1;
            }
        }
    }
};

// 折线 → 线段：填充/挖孔一律补收尾边（closeAll = true），描边只在 closed 子路径补。
inline void LinesFrom(const std::vector<Poly>& polys, std::vector<Line>& out, bool closeAll) {
    for (const Poly& poly : polys) {
        const std::size_t n = poly.p.size();
        if (n < 2) continue;
        for (std::size_t i = 0; i + 1 < n; ++i) out.push_back({poly.p[i], poly.p[i + 1]});
        if (closeAll || poly.closed) out.push_back({poly.p[n - 1], poly.p[0]});
    }
}

inline void Rasterize(const std::vector<ElemGeom>& geoms, double hw, int px, int ss, Mask& out) {
    out.w = px;
    out.h = px;
    out.a.assign(static_cast<std::size_t>(px) * px, 0);
    Raster r;
    r.ss = ss;
    r.wss = px * ss;
    r.ink.assign(static_cast<std::size_t>(r.wss) * ss, 0);
    r.hole.assign(static_cast<std::size_t>(r.wss) * ss, 0);
    const int den = ss * ss;
    for (int iy = 0; iy < px; ++iy) {
        std::fill(r.ink.begin(), r.ink.end(), 0);
        std::fill(r.hole.begin(), r.hole.end(), 0);
        const int r0 = iy * ss, r1 = r0 + ss;
        for (const ElemGeom& g : geoms) {
            if (!g.fill.empty()) r.ScanFill(g.fill, r0, r1, r.ink);
            if (hw > 0) {
                for (const Line& s : g.stroke) r.Stamp(s, hw, r0, r1);
            }
            if (!g.hole.empty()) r.ScanFill(g.hole, r0, r1, r.hole);
        }
        std::uint8_t* dst = out.a.data() + static_cast<std::size_t>(iy) * px;
        for (int ix = 0; ix < px; ++ix) {
            int cnt = 0;
            for (int j = 0; j < ss; ++j) {
                const std::uint8_t* irow =
                    r.ink.data() + static_cast<std::size_t>(j) * r.wss + ix * ss;
                const std::uint8_t* hrow =
                    r.hole.data() + static_cast<std::size_t>(j) * r.wss + ix * ss;
                for (int i = 0; i < ss; ++i) cnt += (irow[i] && !hrow[i]) ? 1 : 0;
            }
            dst[ix] = static_cast<std::uint8_t>((cnt * 255 + den / 2) / den);
        }
    }
}

// ---- 元素解析 ----
inline const Attr* FindAttr(const std::vector<Attr>& attrs, std::string_view name) {
    for (const Attr& a : attrs) {
        if (a.name == name) return &a;
    }
    return nullptr;
}

inline bool AttrNum(const std::vector<Attr>& attrs, const char* name, double& v, Scan& sc) {
    const Attr* a = FindAttr(attrs, name);
    if (!a) return sc.setErr(std::string("error: 缺属性 ") + name);
    Scan s{a->value};
    if (!s.num(v)) return sc.setErr(s.err);
    s.skipSep();
    if (!s.eof()) return sc.setErr(std::string("error: 属性 ") + name + " 值非数");
    return true;
}

inline bool ParseNumList(std::string_view text, std::vector<double>& out, Scan& sc) {
    Scan s{text};
    while (true) {
        s.skipSep();
        if (s.eof()) break;
        double v = 0;
        if (!s.num(v)) return sc.setErr(s.err);
        out.push_back(v);
    }
    return true;
}

// 属性文法按 ICONS 实际写法：name="value"，双引号，无等号两侧空白。
inline bool ParseAttrs(Scan& sc, std::vector<Attr>& attrs) {
    while (true) {
        sc.skipSep();
        if (sc.eof()) return sc.setErr("error: 元素截断");
        if (sc.s[sc.i] == '/') {
            if (++sc.i >= sc.s.size() || sc.s[sc.i] != '>')
                return sc.setErr("error: 自闭合语法错误");
            ++sc.i;
            return true;
        }
        if (sc.s[sc.i] == '>') return sc.setErr("unsupported: 仅支持自闭合元素");
        const std::size_t ns = sc.i;
        while (!sc.eof() && (std::isalnum(static_cast<unsigned char>(sc.s[sc.i])) ||
                             sc.s[sc.i] == '-' || sc.s[sc.i] == '_' || sc.s[sc.i] == ':')) {
            ++sc.i;
        }
        if (sc.i == ns) return sc.setErr("error: 属性名缺失");
        const std::string name(sc.s.substr(ns, sc.i - ns));
        if (sc.eof() || sc.s[sc.i] != '=') return sc.setErr("error: 属性 " + name + " 缺 =");
        if (++sc.i >= sc.s.size() || sc.s[sc.i] != '"')
            return sc.setErr("error: 属性 " + name + " 缺引号");
        const std::size_t vs = ++sc.i;
        const std::size_t ve = sc.s.find('"', vs);
        if (ve == std::string_view::npos) return sc.setErr("error: 属性引号未闭合");
        attrs.push_back({name, std::string(sc.s.substr(vs, ve - vs))});
        sc.i = ve + 1;
    }
}

inline bool EmitElement(const std::string& name, const std::vector<Attr>& attrs, double strokeWidth,
                        double scale, std::vector<ElemGeom>& out, Scan& sc) {
    std::string extra;
    if (name == "polyline" || name == "polygon")
        extra = "points";
    else if (name == "line")
        extra = "x1 y1 x2 y2";
    else if (name == "circle")
        extra = "cx cy r";
    else if (name == "rect")
        extra = "x y width height rx";
    else if (name == "path")
        extra = "d";
    else
        return sc.setErr("unsupported: 元素 <" + name + ">");
    const std::string allowed = " fill stroke " + extra + " ";
    for (const Attr& a : attrs) {
        if (allowed.find(" " + a.name + " ") == std::string::npos)
            return sc.setErr("unsupported: 属性 " + a.name);
    }
    int fillMode = 0; // 0 不填 / 1 currentColor / 2 #1D1D1F 挖孔
    if (const Attr* fa = FindAttr(attrs, "fill")) {
        fillMode = fa->value == "currentColor" ? 1 : fa->value == "#1D1D1F" ? 2 : -1;
        if (fillMode < 0) return sc.setErr("unsupported: fill 取值 " + fa->value);
    }
    bool doStroke = false;
    if (const Attr* sa = FindAttr(attrs, "stroke")) {
        if (sa->value != "none") return sc.setErr("unsupported: stroke 取值 " + sa->value);
    } else {
        doStroke = strokeWidth > 0;
    }
    std::vector<Poly> polys;
    if (name == "polyline" || name == "polygon") {
        const Attr* pa = FindAttr(attrs, "points");
        if (!pa) return sc.setErr("error: 缺属性 points");
        std::vector<double> nums;
        if (!ParseNumList(pa->value, nums, sc)) return false;
        if (nums.size() % 2 != 0) return sc.setErr("error: points 数值个数为奇数");
        Poly poly;
        poly.closed = (name == "polygon");
        for (std::size_t k = 0; k + 1 < nums.size(); k += 2)
            poly.p.push_back({nums[k] * scale, nums[k + 1] * scale});
        if (poly.p.size() < (name == "polygon" ? 3u : 2u))
            return sc.setErr("error: points 点数不足");
        polys.push_back(std::move(poly));
    } else if (name == "line") {
        double x1 = 0, y1 = 0, x2 = 0, y2 = 0;
        if (!AttrNum(attrs, "x1", x1, sc) || !AttrNum(attrs, "y1", y1, sc) ||
            !AttrNum(attrs, "x2", x2, sc) || !AttrNum(attrs, "y2", y2, sc)) {
            return false;
        }
        polys.push_back(Poly{{{x1 * scale, y1 * scale}, {x2 * scale, y2 * scale}}});
    } else if (name == "circle") {
        double cx = 0, cy = 0, r = 0;
        if (!AttrNum(attrs, "cx", cx, sc) || !AttrNum(attrs, "cy", cy, sc) ||
            !AttrNum(attrs, "r", r, sc))
            return false;
        if (r < 0) return sc.setErr("error: circle r 为负");
        if (r > 0) {
            Poly poly;
            poly.closed = true;
            poly.p.push_back({(cx + r) * scale, cy * scale});
            EllipseArc(poly, cx, cy, r, r, 0, 2 * kPi, scale);
            polys.push_back(std::move(poly));
        }
    } else if (name == "rect") {
        double x = 0, y = 0, w = 0, h = 0, rx = 0;
        if (!AttrNum(attrs, "x", x, sc) || !AttrNum(attrs, "y", y, sc) ||
            !AttrNum(attrs, "width", w, sc) || !AttrNum(attrs, "height", h, sc)) {
            return false;
        }
        if (w < 0 || h < 0) return sc.setErr("error: rect 宽高为负");
        if (const Attr* ra = FindAttr(attrs, "rx")) {
            Scan s{ra->value};
            if (!s.num(rx)) return sc.setErr(s.err);
            if (rx < 0) return sc.setErr("error: rect rx 为负");
        }
        if (w > 0 && h > 0) {
            const double r = std::min(rx, std::min(w, h) / 2);
            Poly poly;
            poly.closed = true;
            if (r <= 0) {
                poly.p = {{x * scale, y * scale},
                          {(x + w) * scale, y * scale},
                          {(x + w) * scale, (y + h) * scale},
                          {x * scale, (y + h) * scale}};
            } else {
                poly.p.push_back({(x + r) * scale, y * scale});
                poly.p.push_back({(x + w - r) * scale, y * scale});
                EllipseArc(poly, x + w - r, y + r, r, r, -kPi / 2, 0, scale);
                poly.p.push_back({(x + w) * scale, (y + h - r) * scale});
                EllipseArc(poly, x + w - r, y + h - r, r, r, 0, kPi / 2, scale);
                poly.p.push_back({(x + r) * scale, (y + h) * scale});
                EllipseArc(poly, x + r, y + h - r, r, r, kPi / 2, kPi, scale);
                poly.p.push_back({x * scale, (y + r) * scale});
                EllipseArc(poly, x + r, y + r, r, r, kPi, 3 * kPi / 2, scale);
            }
            polys.push_back(std::move(poly));
        }
    } else { // path
        const Attr* da = FindAttr(attrs, "d");
        if (!da) return sc.setErr("error: 缺属性 d");
        PathBuild pb;
        pb.sc.s = da->value;
        pb.scale = scale;
        if (!pb.run()) return sc.setErr(pb.sc.err);
        polys = std::move(pb.polys);
    }
    if (polys.empty()) return true;
    ElemGeom e;
    if (fillMode == 1) LinesFrom(polys, e.fill, true);
    if (fillMode == 2) LinesFrom(polys, e.hole, true);
    if (doStroke) LinesFrom(polys, e.stroke, false);
    out.push_back(std::move(e));
    return true;
}

inline bool ParseMarkup(Scan& sc, double strokeWidth, double scale, std::vector<ElemGeom>& out) {
    while (true) {
        sc.skipSep();
        if (sc.eof()) break;
        if (sc.s[sc.i] != '<') return sc.setErr("error: 片段含非元素文本");
        ++sc.i;
        if (sc.eof()) return sc.setErr("error: 片段截断");
        std::string name;
        while (!sc.eof() &&
               (std::isalpha(static_cast<unsigned char>(sc.s[sc.i])) || sc.s[sc.i] == '-'))
            name += sc.s[sc.i++];
        if (name.empty()) return sc.setErr("error: 标签名缺失");
        std::vector<Attr> attrs;
        if (!ParseAttrs(sc, attrs)) return false;
        if (!EmitElement(name, attrs, strokeWidth, scale, out, sc)) return false;
    }
    return true;
}
} // namespace ir

// 唯一入口：markup = ICONS 表里的一段 SVG 片段；px = 16 栅格对应的输出边长；
// supersample = 每像素每边采样数。失败返回 false 且 err 以 unsupported:/error: 开头。
inline bool RenderMarkup(std::string_view markup, float strokeWidth, int px, int supersample,
                         Mask& out, std::string& err) {
    err.clear();
    auto fail = [&](const char* m) {
        err = m;
        out = Mask{};
        return false;
    };
    if (px < 1 || px > 4096) return fail("error: px 越界（1–4096）");
    if (supersample < 1 || supersample > 16) return fail("error: supersample 越界（1–16）");
    if (!std::isfinite(strokeWidth) || strokeWidth < 0.0f) return fail("error: strokeWidth 非法");
    const double scale = px / 16.0;
    ir::Scan sc{markup};
    std::vector<ir::ElemGeom> geoms;
    if (!ir::ParseMarkup(sc, static_cast<double>(strokeWidth), scale, geoms)) {
        err = sc.err.empty() ? "error: 解析失败" : sc.err;
        out = Mask{};
        return false;
    }
    ir::Rasterize(geoms, static_cast<double>(strokeWidth) * scale / 2.0, px, supersample, out);
    return true;
}
} // namespace iconraster
