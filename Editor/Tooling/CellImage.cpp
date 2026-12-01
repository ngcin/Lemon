// Lemon 编辑器 — 切片格缩略图采样参数（M14 批① 自 AnimationPanel 提炼共享）
#include "Tooling/CellImage.h"

#include "App/EditorApp.h"
#include "Assets/AssetDatabase.h"

namespace lemon::editor {
namespace ui {

bool CellImageParams(EditorApp& app, const AssetEntry* sheet, uint32_t cell,
                     void*& tex, ImVec2& uv0, ImVec2& uv1, float& aspect) {
    // 切片号 → 页缩略图 UV（行优先换算）；未切片 = 全幅（T3b-1 整图引用）
    const bool sliced = sheet && sheet->Sliced();
    const bool valid = sheet && !sheet->missing && sheet->type == AssetType::Sprite &&
                       (sliced ? cell < sheet->sliceCount : cell == 0);
    tex = valid ? app.AssetGpu().Thumbnail(sheet->guid) : nullptr;
    uint32_t w = 0, h = 0;
    if (!tex || !valid || !app.AssetGpu().PageInfo(sheet->guid, w, h) || !w || !h)
        return false;
    uint32_t cw = w, ch = h;
    if (sliced) {
        const uint32_t cols = sheet->gridCols ? sheet->gridCols : 1;
        const uint32_t rows = sheet->gridRows ? sheet->gridRows : 1;
        cw = sheet->cellW ? sheet->cellW : w / cols;
        ch = sheet->cellH ? sheet->cellH : h / rows;
        const uint32_t cx = cell % cols, cy = cell / cols;
        uv0 = ImVec2((float)(cx * cw) / (float)w, (float)(cy * ch) / (float)h);
        uv1 = ImVec2((float)((cx + 1) * cw) / (float)w, (float)((cy + 1) * ch) / (float)h);
    } else {
        uv0 = ImVec2(0.0f, 0.0f);
        uv1 = ImVec2(1.0f, 1.0f);
    }
    aspect = (float)ch / (float)cw;
    return true;
}

} // namespace ui
} // namespace lemon::editor
