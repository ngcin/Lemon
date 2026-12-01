// Lemon.SDK — Tilemap 查询门面（M9 批②；ADR-021 S4：查询合并批量口；M12 批③
// 多层扩展 ADR-027 D9：TryGetInfo 增 layerCount、GetTile 增 layerId（两参重载 =
// 数组首层）、新增 LayerId 按名解析；M14 批②a 地形层 ADR-029 D3：GetTerrain 查询
// 地形 id（两参重载 = 首个地形层）；M14 批②b 阻挡层 ADR-029 D11：SetBlocked /
// SetBlockedRect 运行时成批写 kBlockRuntime 来源位）。作用域 = 脚本所在场景的
// tilemap（Scene 级，ADR-021 D3）。编辑面写笔刷不经 SDK（编辑器 C++ 直写）；运行时
// 写地形 / 瓦片不做（ADR Non-goals），阻挡写走 SetBlocked 族（同步落地）。无图/
// 全层未解析降级口径与引擎钳制旁路一致：IsWalkable=true（真空可走）、GetTile=-1、
// TryGetInfo=false、SetBlocked=0。坐标约定：格 (x,y) 行主序、Y 向下行 0=顶、世界
// 原点 (0,0) = 图左上角（批② D-②f）。
using System;

namespace Lemon;

public static class Tilemap
{
    /// <summary>图存在且至少一层已解析（tileset 装载成功）。无图/全层失败/旧宿主 = false
    /// （out 零初始化）。</summary>
    public static bool TryGetInfo(out int width, out int height, out int cellSize)
        => Native.TilemapInfo(out width, out height, out cellSize, out _);

    /// <summary>多层版：layerCount = 档内层数（含降级层；无图 = 0）。</summary>
    public static bool TryGetInfo(out int width, out int height, out int cellSize,
                                  out int layerCount)
        => Native.TilemapInfo(out width, out height, out cellSize, out layerCount);

    /// <summary>网格宽（格）；0 = 无图。</summary>
    public static int Width => Native.TilemapInfo(out int w, out _, out _, out _) ? w : 0;

    /// <summary>网格高（格）；0 = 无图。</summary>
    public static int Height => Native.TilemapInfo(out _, out int h, out _, out _) ? h : 0;

    /// <summary>格边长（世界像素）；0 = 无图。</summary>
    public static int CellSize => Native.TilemapInfo(out _, out _, out int c, out _) ? c : 0;

    /// <summary>层数（含降级层）；0 = 无图。</summary>
    public static int LayerCount => Native.TilemapInfo(out _, out _, out _, out int n) ? n : 0;

    /// <summary>格瓦片号（数组首层；tileset tiles[] 下标）；-1 = 无图/未解析/未画/越界。</summary>
    public static int GetTile(int x, int y) => Native.TilemapGetTile(x, y, 0);

    /// <summary>按稳定 layerId 取瓦片号；layerId ≤ 0 = 数组首层。<paramref name="layerId"/>
    /// 用 <see cref="LayerId(string)"/> 解析（找不到 = 0）。-1 = 无此层/该层未解析/
    /// 未画（哨兵）/越界。</summary>
    public static int GetTile(int x, int y, int layerId)
        => Native.TilemapGetTile(x, y, layerId > 0 ? (uint)layerId : 0u);

    /// <summary>格地形 id（首个地形层；地形定义 id ≥ 1）；0 = 未设置/无图/未解析/
    /// 越界/无地形层。</summary>
    public static int GetTerrain(int x, int y) => Native.TilemapGetTerrain(x, y, 0u);

    /// <summary>按稳定 layerId 取格地形 id；layerId ≤ 0 = 首个地形层。该层不是地形层
    /// （普通瓦片层）/未解析/越界 = 0。</summary>
    public static int GetTerrain(int x, int y, int layerId)
        => Native.TilemapGetTerrain(x, y, layerId > 0 ? (uint)layerId : 0u);

    /// <summary>稳定 layerId（1 起）；0 = 无此层/空名/无图。名称在装载期由层名解析，
    /// 建议缓存（删除/复制/拖序都不影响已解析的 id）。</summary>
    public static int LayerId(string name) => Native.TilemapLayerId(name);

    /// <summary>格可走性（多层合并：所有「参与碰撞 ∧ 启用 ∧ 已解析」层都非 solid，
    /// 且该格无任何阻挡来源位）。墙/图外 = false；无图/全层失败 = true（引擎 Movement
    /// 钳制旁路口径——真空可走）。</summary>
    public static bool IsWalkable(int x, int y) => Native.TilemapIsWalkable(x, y) != 0;

    /// <summary>运行时阻挡成批写（M14 批②b；ADR-029 D11）：<paramref name="cells"/> =
    /// 行主序格下标；<paramref name="blocked"/> true = 置 kBlockRuntime / false = 清该
    /// 来源位（手绘 / prefab / 地形位独立，不受影响）。同步落地——写后同帧 IsWalkable
    /// 即见新值。返回本次 walkable 真变格数；越界下标跳过；无图 / 未合并 / 旧宿主 = 0。</summary>
    public static unsafe int SetBlocked(ReadOnlySpan<int> cells, bool blocked)
    {
        fixed (int* p = cells)
            return Native.TilemapSetBlocked(p, cells.Length, blocked);
    }

    /// <summary>单格阻挡写（同上口径）；Width == 0（无图）= 0，越界格 = 0（显式域检，
    /// 防 y·Width+x 在极端坐标下 int 溢出别名到合法格）。</summary>
    public static int SetBlocked(int x, int y, bool blocked)
    {
        if (Width == 0) return 0;
        if ((uint)x >= (uint)Width || (uint)y >= (uint)Height) return 0;
        return SetBlocked(stackalloc int[] { y * Width + x }, blocked);
    }

    /// <summary>矩形区域阻挡写（含边界；下标 = (y+dy)·Width + (x+dx)）。w/h ≤ 0、
    /// Width == 0 或 w·h 溢出 int 域 = 0；越界格不计入列表（long 算下标 + 逐格域检，
    /// 同样防极端坐标 int 溢出别名——不交原生侧按 u32 跳过）；过滤后 0 格 = 0。
    /// ≤1024 格走栈缓冲（按过滤后数量），否则堆分配。返回真变格数。</summary>
    public static int SetBlockedRect(int x, int y, int w, int h, bool blocked)
    {
        if (w <= 0 || h <= 0) return 0;
        int width = Width;
        if (width == 0) return 0;
        if ((long)w * h > int.MaxValue) return 0;
        int height = Height;
        // 第一遍：按过滤后数量分配；第二遍：long 算格坐标，只收域内格
        int count = 0;
        for (int dy = 0; dy < h; dy++)
            for (int dx = 0; dx < w; dx++)
            {
                long gx = (long)x + dx;
                long gy = (long)y + dy;
                if (gx >= 0 && gx < width && gy >= 0 && gy < height) count++;
            }
        if (count == 0) return 0;
        if (count <= 1024)
        {
            Span<int> cells = stackalloc int[count];
            int n = 0;
            for (int dy = 0; dy < h; dy++)
                for (int dx = 0; dx < w; dx++)
                {
                    long gx = (long)x + dx;
                    long gy = (long)y + dy;
                    if (gx < 0 || gx >= width || gy < 0 || gy >= height) continue;
                    cells[n++] = (int)(gy * width + gx);
                }
            return SetBlocked(cells, blocked);
        }
        var heap = new int[count];
        int m = 0;
        for (int dy = 0; dy < h; dy++)
            for (int dx = 0; dx < w; dx++)
            {
                long gx = (long)x + dx;
                long gy = (long)y + dy;
                if (gx < 0 || gx >= width || gy < 0 || gy >= height) continue;
                heap[m++] = (int)(gy * width + gx);
            }
        return SetBlocked(heap, blocked);
    }

    /// <summary>世界坐标 → 格（floor 换算；Y 向下）。无图 = (-1,-1) 哨兵。</summary>
    public static void WorldToCell(float worldX, float worldY, out int cellX, out int cellY)
    {
        if (!Native.TilemapInfo(out _, out _, out int cell, out _) || cell <= 0)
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
        if (!Native.TilemapInfo(out _, out _, out int cell, out _) || cell <= 0)
        {
            worldX = -1f;
            worldY = -1f;
            return;
        }
        worldX = (cellX + 0.5f) * cell;
        worldY = (cellY + 0.5f) * cell;
    }
}
