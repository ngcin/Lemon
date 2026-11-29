// lint 自检夹具（非编译单元）：这些写法都不得命中。
#include "imgui.h"

auto b1 = ImVec4(theme::kAccent.x, theme::kAccent.y, theme::kAccent.z, 0.35f);  // token 派生透明度
auto b2 = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);     // 全透明哨兵
auto b3 = ImVec4(0, 0, 0, 0);                 // 同上，另一种写法
auto b4 = ImVec4{v.x, v.y, v.z, 1.0f};        // 变量矩形
auto b5 = ImVec4{min.x, min.y, max.x, max.y};
auto b6 = ImGui::GetColorU32(IM_COL32(255, 255, 255, 255));   // AddImage 无着色
// ImGui::TextColored(ImVec4(0.5f, 0.5f, 0.5f, 1.0f), "注释掉的代码");
/* ImVec4(0.5f, 0.5f, 0.5f, 1.0f) 单行块注释 */
dl->AddText(p,
             IM_COL32(255, 255, 255, 255), "换行写的无着色哨兵");
auto b7 = ImVec4(
    theme::kAccent.x, theme::kAccent.y, theme::kAccent.z, 0.35f);   // 换行的 token 派生
auto b8 = ImVec4(c.r, c.g, c.b, 1.0f);        // 变量色
const ImVec4& b9 = SomeFunc(0.5f);            // 返回 ImVec4 的函数调用
ImVec4 Blend(float t = 1.0f);                 // 返回 ImVec4 的声明，首参不是色
ImVec2 pad(8.0f, 4.0f);                       // 不是颜色类型
void Take(ImColor& out);                      // 引用形参
