# Manual — 用户手册（文档站源）

面向引擎**使用者**（用 Lemon 做游戏的开发者）的操作手册。设计依据、实测数字、
决策记录一律不在此复载——链回 `../EngineDesign/`、`../ADR/`、`../DevLog/`
（批⑦ D6 纪律：手册稳定优先，数字是 DevLog 的事）。

## 规约

- 页命名 `NN-slug.md`，数字前缀 = 站点导航序（目录树即索引，同 README 总规约）。
- 侧栏分组在 `tools/build-manual.mjs` 的 `GROUPS` 表登记。
- 受限 markdown 子集（标题/表格/两级列表/围栏代码/引用/水平线）；**不识别的语法
  构建硬失败**——白名单见生成器头注，先扩子集再写内容。
- 本 `README.md` 是区维护说明，不进站。

## 构建与查看

```sh
./tools/build-manual.sh          # → build/manual/（零依赖 node，产物已 gitignore）
open build/manual/index.html     # 浏览器 file:// 直开
```

站内死链 / 图片缺失 / 越子集语法 = 构建失败（exit 1）。

## 页清单（v1 十六页；批⑦ 十三页 + 2026-10-16 批⑪ 后补动画页 + M9 批⑨ 补 tilemap/TD 两页 + M7b 批⑨ 补发行页）

| 页 | 主题 | 状态 |
|---|---|---|
| 01-intro | 定位与快速跑起来 | ✅ |
| 02-getting-started | 新建项目/模板/运行/出包 | ✅ |
| 03-editor | 编辑器布局与工作流 | ✅ |
| 04-components | 组件目录全表（id 0–36） | ✅ |
| 05-scripting | C# 脚本模型与 SDK 总览 | ✅ |
| 06-scenes | 场景与多场景 | ✅ |
| 07-assets | 资产管线 | ✅ |
| 08-lighting | 2D 光照 | ✅ |
| 09-fx | 后处理与战斗表现 | ✅ |
| 10-ui | 界面（RtUi/RmlUi 三层分工） | ✅ |
| 11-audio | 音频 | ✅ |
| 12-packaging | 出包与独立运行时 | ✅ |
| 13-debug | 调试旗标与常见坑 | ✅ |
| 14-animation | 动画状态机操作指南（clip/ani/controller 三件套 + 画布 + Any 节点 + 脚本驱动；批⑪ 后补） | ✅ |
| 15-tilemap | 地形与 tilemap（tileset 资产 / TilePalette 五工具 / 自动瓦片 / 碰撞 / 流场 / C# 查询） | ✅ |
| 16-tower-defense | tower-defense 模板（摆塔 / 经济 / 10 波 / 图鉴收集 / 改造路径） | ✅ |
| 17-distribution | 本地单机发行（分发三形态 / NSIS 安装器 / 存档落位 / 校验 / 卸载 / SmartScreen；M7b 批⑨ 后补） | ✅ |
