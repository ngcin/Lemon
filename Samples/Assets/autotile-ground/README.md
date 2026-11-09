# autotile-ground —— 自动瓦片 47 变体 + 空瓦样例（M9 批③/④）

**生成物，勿手改**：重生成 = `node tools/gen-autotile-assets.mjs`（幂等校验 = `--check`）。
来源 = Lemon 程序化生成（first-party，无第三方授权义务）；ADR-021 D10 程序化兜底。

## 规则

- 8 位邻居掩码：bit0 N / bit1 NE / bit2 E / bit3 SE / bit4 S / bit5 SW / bit6 W / bit7 NW；
  位=1 表示该邻居与当前格**同组**（group 1）。
- 角落位仅当相邻两边位均在时有效（NE⇒N&E、SE⇒E&S、SW⇒S&W、NW⇒W&N）；
  256 掩码据此压缩为 **47 等价类**（D-③a）。
- 图外邻居 = 不连通（边界格选边界变体，D-③b）。
- `v00.png`–`v46.png` 按 canonical 掩码升序编号；`autotile-ground.tileset` 的
  `maskToTile[256]` 指向对应变体瓦。47 个变体瓦 group 1、solid false（地面样例）。
- **48 号 `empty.png`** = 透明空瓦（solid true、group 0）；`.tileset` 的
  `"empty": 47` 让编辑器擦除工具有明确落点（M9 批④ D-④g）。
