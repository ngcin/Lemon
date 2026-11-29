// lint 自检夹具（非编译单元，不进任何 target）：每一处都应命中；
// 期望的「文件:行号」写死在 tests/editor_theme_literals.cmake 文末。
// 行里刻意混入中文注释与空行——file(STRINGS) 的 ASCII 模式会把它们算错行。
#include "imgui.h"

const ImVec4 kNamed(0.1f, 0.2f, 0.3f, 1.0f);                          // 具名直接初始化
const ImVec4 kCopy = {0.1f, 0.2f, 0.3f, 1.0f};                        // 拷贝列表初始化
const ImVec4 kBrace{0.1f, 0.2f, 0.3f, 1.0f};                          // 花括号直接初始化
auto a3 = ImVec4(0.0f, 0.0f, 0.0f, 0.5f);      // 半透明黑：alpha 不是 0，不算哨兵
auto a4 = ImVec4(0, 0, 0, alpha);              // 黑 + 变量 alpha
auto a5 = ImVec4(1.0f, 0.5f, 0.0f);            // 三参
auto a11 = ImVec4(theme::kAccent.x, 0.5f, 0.5f, 1.0f);   // 首通道是 token，其余是数字
auto a18 = ImVec4(1e-1f, 2e-1f, 3e-1f, 1.0f);  // 科学计数法
auto a21 = ImVec4((float)0x80 / 255, 0, 0, 1); // cast 开头
auto both = Mix(ImVec4(0, 0, 0, 0), ImVec4(1, 0, 0, 1));  // 同一行既有哨兵又有违规

auto w6 = ImVec4(0.30f, 0.57f,      // 实参换行
                 0.85f, 1.0f);
auto w19 = ImVec4(
    0.1f, 0.2f, 0.3f, 1.0f);
auto w22 = ImVec4(theme::kAccent.x,
                 0.5f, 0.5f, 1.0f);
auto w8 = IM_COL32(
    255, 0, 0, 255);
auto c13 = ImColor(1.0f, 0.0f, 0.0f, 1.0f).Value;   // ImColor
auto u8 = IM_COL32(255, 0, 0, 255);                 // IM_COL32
auto u28 = IM_COL32(255, 255, 255, alpha);          // 白但 alpha 是变量：不是无着色哨兵
