# 2026-11-26 — M7b 批⑥：评估与登记项（C# 保护三案报告 + 实测三件收口）

**事件**：用户开工令（"那开工吧" = M7b 关键链 ⑤✅ 后下一批⑥）。批性质 = 评估登记批：零引擎面改动预期，唯一代码面 = packager ICD 小改；D6-1（C# 保护三案）出报告后**待用户拍板**。批文件 = [Plans/M7b/2026-11-26-b6-eval-and-registrations.md](../Plans/M7b/2026-11-26-b6-eval-and-registrations.md)，报告 = [Reports/2026-11-26-m7b-b6-eval-registrations.md](../Reports/2026-11-26-m7b-b6-eval-registrations.md)。

**评估（C# 程序集保护三案，报告 §1）**：核心事实链 = Lemon 持久化/挂载协议**以名字为键**（`scripts[].class` 持久键 `SceneArchive.cpp:195` + 值袋按字段名 ADR-020 + `__f:` 自动保值 `StateBag.cs:21` + `BehaviourTypeNames` 运行时名表 `ScriptHost.cpp:1205`）。据此三案定性：**Obfuscar 可行但上限低**（类名 + 持久字段名必须 keep，保护剩方法名改名 + 字符串加密 = 防顺手抄不防有心人；keep 清单随协议演进的维护成本实述）；**NativeAOT 证伪**（AOT 产物无 IL，hostfxr 宿主链加载不了；编辑器 Play/热重载必须 IL——04 §8 原设想"AOT 为发布选项"不成立；可行子集 R2R = 启动优化非保护，登记注记）；**不做 = 现状默认**（本地单机 + 个人开发威胁模型收益趋零；模板/demo 脚本本就公开入仓）。**推荐案 C + 重排触发条件**（成规模商业分发 ∧ 保护诉求 → 案 A；发行形态专项 → 案 B 重评）。D6-1 = 待用户拍板（结构化问题已发未答——挂用户窗口，勿代拍）。

**实测① dotnet publish 确定性（销账）**：vs-survivor 夹具 osx-x64 self-contained 合成宿主 ×3 对拍——双 publish（增量、两份独立宿主目录）仅 `Host.dll`/`Host.pdb` 差异（差异源 = 宿主工程绝对路径，**恰在 packager 剪除清单内**，包面零影响）；obj/bin **清底重编零差异** = SDK Deterministic 面 + MVID 逐位稳定。M7a 批⑧ 条5 该项销账。

**实测③ ICD `api_version` 兜底探测化（收口）**：`Tools/packager/main.cpp` 三处小改——①MoltenVK 探测路径族补 arm64 brew 两档；②api_version 三级探测（env `VK_DRIVER_FILES`/`VK_ICD_FILENAMES` 指名列优先 → 双 brew etc 前缀 `icd.d/*.json` 字典序扫描 + `library_path` MoltenVK 过滤 → dlopen 包内 dylib 经 `vkGetInstanceProcAddr(NULL)` 取 `vkEnumerateInstanceVersion` 实装探测 → 红字 + 保守 `1.1.0`，D6-2 不阻塞出包）；③旧两坑收口（单点 `/usr/local/etc` 路径 + 抄不到静默写死 `1.4.0`）。验证：selftest `pe-selftest: OK`；真包 `ICD api_version = 1.4.0（注册位 /usr/local/etc/.../MoltenVK_icd.json）`（本机注册位实值 1.4.0，旧硬编码即源自本机）；**新二进制包 pkg-c 与旧二进制包 pkg-a 逐位一致** = 零包面漂移。②③为纯降级路径，本机注册位恒在场无法黑盒构造——编译面 + 审读面交付（诚实记录）。

**实测② 包字节可复现（销账 + 口径收紧）**：双包对拍（同夹具 ×2 `--zip --app`）——目录包 **337 件 115MiB 逐位一致**（收件序结构保证实测兑现：`entries_` relPath 升序 `AssetIndex.h:141` + 装箱 sort `AtlasBake.cpp:98` + `g_written` 字典序）+ `.app` 逐位一致 + **NSIS stub 双跑逐位一致（"NSIS 头含编译时间戳"预设被实测推翻——现代 NSIS 3.x 同输入字节稳定）**。唯一字节缺口 = **zip 容器 mtime**（`/usr/bin/zip` 外呼记录条目时间戳；解压内容已证一致）。D6-3 拟定口径：**复现以内容级为准；zip 容器字节不复现，判不做归一**（无消费方，零新依赖口径不为此引入归一工序）。M7a 条5 该项销账。

**门格**：回归 full **46/46 PASS**（bench fps=88）/ ctest **4/4** / 单测 **35,926 checks OK**（floor 35,800；现行基线 = M9 S2 后）/ script-tests **2,116 OK** / `Engine/` 零 diff（改动面 = `Tools/packager/main.cpp` + docs 五区）/ pkg-selfcheck OK ×3（pkg-a/b/c 计数器全同）/ `pe-selftest: OK` / vtable·金回放不涉（零引擎改动）。

**坑**：① ctest `engine-tests` 在**回归 full 并行期** Subprocess aborted（0.88s 早退）——GPU/夹具争用；回归收尾后干净重跑 4/4 全绿。归因 = "回归期间禁并行重活"纪律（M7b 批③ 坑②从 CPU/GPU 压 bench 面扩到 ctest 面），后续跑 ctest 前先确认回归不在场。② `--nsi` 独立模式**不收 `--out`**（互斥参数面报错即澄清）；且 NSIS 双跑须 **win 包根**（`lemon-game.exe` 判定），mac 包不可复用——改用最小 stub 包根（假 exe + `data/project.lemon`）隔离测 makensis 输出稳定性，实测恰好推翻 timestamp 预设。

**产物**：`build/repro-b6/`（run-det.sh 编排脚本 + `DIFF-REPORT.txt` + 双包逐件哈希账 `h-*.txt` + ICD json 双跑 + 各步日志；重组件 pub/pkg/app 树与 zip 对拍后已清，账面保留）。build/ 不入库，配方记报告 §2。

**落账**：批文件 Status 回填实测与门格终值；M7b.md 批⑥ 行 ◐（报告面 done，**D6-1 待拍板落 04 §8 后收批**）；AGENTS.md 待用户 +1；04 §8 修订 = 拍板后动作。工作树内同日 q2 会话未提交改动（THIRD_PARTY.md / demo/combat-test/ 等）非本批文件，未触碰。
