# 2026-11-02 — M8.5 批③：Inspector 脚本字段表 + 字段轨 Undo + Play 调参

**段位**：M8.5 批③（ADR-020 M6 编辑器落地）。批② 的数据面（影子值袋 + 序列化）同日
上午收口；本批把"值"接到作者眼前——脚本槽下展开字段表，编辑/Undo/Play 调参全回路。

## 1. 落地内容

| 面 | 落点 |
|---|---|
| 值类型族拆分 | 新 `ScriptFieldValue.h`（`ScriptFieldKind`/`ScriptFieldValueC` 从 ScriptHost.h 搬家 + 进程内 `ScriptFieldValue`（POD + string 侧车）+ AssetKind 串表 + 值 JSON 编解码声明）——Inspector 不必为拿一个 enum 拖 CoreCLR 头 |
| manifest 结构化 | 新 `ScriptFieldMeta.h/.cpp`：JSON → 描述表（name/kind/range/tip/enum/assetKind/def；未知 kind 跳过）；`ScriptHost::ScriptFieldTypes()` 惰性解析缓存，与 manifest 同点位失效（装载/换装两处） |
| 袋单字段读写 | `ScriptFieldBag.cpp`：`BagGetValue`/`BagSetValue`（kind 驱动编解码、未知键原样保留、类型不符 = 未命中） |
| Inspector 字段表 | `DrawScriptFieldRow`：**Edit = 影子值袋 / Play = field_get-set 桥**；控件族与 C++ 组件同 hint 同控件（Bool=Checkbox、Int/UInt=DragInt+夹取、Float=DragFloat+Range 夹取、Double=DragScalar、string=InputText、Enum=Combo（值=下标）、Vec2=DragFloat2、Color=ColorEdit4 ABGR、AssetRef=`DrawGuidSlot` 按 assetKind 过滤）；未编辑字段灰字 "(默认)" |
| 字段轨 Undo | `EditorContext::PushScriptFieldUndo`：袋条目 JSON 前后快照（**不是**整场景 JSON——字段拖拽是高频交互）；首个变更帧拍前值、交互结束沿入栈 = 拖拽天然合并；Play 中禁用照旧 |
| i18n | 三键双语（`insp.script_field_default` / `_tip` / `insp.script_asset_none`） |

## 2. 门禁实测（2026-11-02）

- 构建零警告 ✅；engine-tests **35,120**（+15）/ script-tests **1,992**（持平）/ ctest **4/4** ✅。
- 回归 full **26/26 PASS**，bench-survivor **fps=77** ≥ 76.5 ✅（同日机器空载窗口——
  批② 记的"环境噪声"判定在此反证：同代码不同负载，读数 63/65 → 77）。
- **金回放三档 mismatches=0 零重录** ✅（m8b5 sim st/mt avg 6.426/2.668ms + m8b1 script 双线程）。

## 3. 试过并否掉：manifest 携带默认值（`"def"`）

为了让"未编辑"的字段显示**真实**默认值（而不是零值），先做了 SDK 侧注册期
`Activator.CreateInstance(t)` 读字段初始化值 → manifest 增 `"def"` → C++ 解析显示。

**实测直接炸掉 script-tests**（`single receipt after re-attach`）：`SubProbeBehaviour` 的
**构造函数里 Subscribe** —— 注册期探测实例凭空注册了一条全局订阅，之后真实实例挂载即
双份回执。这不是探针的怪癖，而是**注册期构造用户类型本身不安全**：ctor 副作用不可枚举
（订阅 / 静态计数 / Instantiate / 资源加载）。

处置：**回退 SDK 侧改动**；C++ 侧保留 `"def"` 解析（前向兼容：将来若换 Source Generator
等安全来源提供默认值，编辑器零改动即可显示）。当前 UX = 未编辑字段显示 kind 零值 +
灰字 "(默认)" + tooltip "编辑即写入场景"——**不谎报默认值**，也不在启动期构造用户类型。

> 教训登记：**"给编辑器补元数据"的第一反应不能是"注册期跑一次用户代码"**。

## 4. 下一步

批④ = AssetRef 类型本体（`Lemon.AssetRef{ulong Guid, AssetKind Kind}`）+ `[Asset]` 生效 +
SDK GUID 重载（`Instantiate.Prefab` / `Audio.Play`）+ 手填 GUID 收口的第一段。本批 assetRef
字段的**选择器已按 manifest assetKind 接线**（值 = u64 全量 guid），批④ 只需补类型与重载。
