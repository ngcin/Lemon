// Lemon.SDK — Tilemap 查询门面（M9 批②；ADR-021 S4：查询合并批量口，vtable 三槽）
// 作用域 = 脚本所在场景的 tilemap（Scene 级，ADR-021 D3）。只读通道——编辑面写
// 笔刷不经 SDK（编辑器 C++ 直写，批④）；运行时改图 API 不做（ADR Non-goals）。
// 无图/未解析降级口径与引擎钳制旁路一致：IsWalkable=true（真空可走）、
// GetTile=-1、TryGetInfo=false。坐标约定：格 (x,y) 行主序、Y 向下行 0=顶、
// 世界原点 (0,0) = 图左上角（批② D-②f）。
using System;

namespace Lemon;

public static class Tilemap
{
    /// <summary>图存在且已解析（tileset 装载成功）。无图/未解析/旧宿主 = false（out 零初始化）。</summary>
    public static bool TryGetInfo(out int width, out int height, out int cellSize)
        => Native.TilemapInfo(out width, out height, out cellSize);

    /// <summary>网格宽（格）；0 = 无图。</summary>
    public static int Width => Native.TilemapInfo(out int w, out _, out _) ? w : 0;

    /// <summary>网格高（格）；0 = 无图。</summary>
    public static int Height => Native.TilemapInfo(out _, out int h, out _) ? h : 0;

    /// <summary>格边长（世界像素）；0 = 无图。</summary>
    public static int CellSize => Native.TilemapInfo(out _, out _, out int c) ? c : 0;

    /// <summary>格瓦片号（tileset tiles[] 下标）；-1 = 无图/越界。</summary>
    public static int GetTile(int x, int y) => Native.TilemapGetTile(x, y);

    /// <summary>格可走性（派生自 tileset solid 标志）。墙/图外 = false；
    /// 无图/未解析 = true（引擎 Movement 钳制旁路口径——真空可走）。</summary>
    public static bool IsWalkable(int x, int y) => Native.TilemapIsWalkable(x, y) != 0;

    /// <summary>世界坐标 → 格（floor 换算；Y 向下）。无图 = (-1,-1) 哨兵。</summary>
    public static void WorldToCell(float worldX, float worldY, out int cellX, out int cellY)
    {
        if (!Native.TilemapInfo(out _, out _, out int cell) || cell <= 0)
        {
            cellX = -1;
            cellY = -1;
            return;
        }
        cellX = (int)MathF.Floor(worldX / cell);
        cellY = (int)MathF.Floor(worldY / cell);
    }

    /// <summary>格 → 世界坐标（格中心 = 渲染锚点同口径）。无图 = (-1,-1) 哨兵。</summary>
    public static void CellToWorld(int cellX, int cellY, out float worldX, out float worldY)
    {
        if (!Native.TilemapInfo(out _, out _, out int cell) || cell <= 0)
        {
            worldX = -1f;
            worldY = -1f;
            return;
        }
        worldX = (cellX + 0.5f) * cell;
        worldY = (cellY + 0.5f) * cell;
    }
}