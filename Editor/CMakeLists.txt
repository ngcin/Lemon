# Lemon 编辑器（M4.md §3.1/§3.2）
# 纪律：
#   * ImGui 头文件只准出现在本目录（lemon-engine 零 ImGui 引用；tests/imgui_isolation.cmake 断言）
#   * App/ImGuiBackend.cpp 是本目录唯一含 Vulkan 头的 TU（后端 glue 豁免，07 例外登记）
#   * Vulkan 类型不出现在 Editor 其他文件；引擎资源一律经 rhi:: 自有句柄
# 分层（M4.4）：
#   * lemon-editor-core —— 无 ImGui/无窗口的编辑器逻辑（EditorContext/AssetDatabase/
#     FileWatcher/AssetGpuCache/Undo），lemon-tests 链接它做纯逻辑单测
#   * lemon-editor —— 面板/App 壳（ImGui），链接 core + lemon-imgui

if(NOT imgui_SOURCE_DIR)
  message(FATAL_ERROR "imgui dependency missing (cmake/Dependencies.cmake)")
endif()
if(NOT stb_SOURCE_DIR)
  message(FATAL_ERROR "stb dependency missing (cmake/Dependencies.cmake)")
endif()

# ---------------------------------------------------------------------------
# lemon-editor-core —— 编辑器逻辑层（ImGui-free；AssetGpuCache 仅经 ImGuiBackend.h
# 纯净头调用注册接口，实现链接在 lemon-editor）
# M15 批⑭：EditorSettings / FontStack 下沉（纯逻辑，可进 lemon-tests）——FontStack
# 依赖 ImGui vendored 的 imstb_truetype 单头（非 ImGui API，不引入 imgui.h）。
add_library(lemon-editor-core STATIC
  EditorContext.cpp
  App/CommandTable.cpp
  App/EditorSettings.cpp
  App/FontStack.cpp
  Localization/Localization.cpp
  Assets/AssetDatabase.cpp
  Assets/AssetGpuCache.cpp
  Assets/FileWatcher.cpp
  Assets/PackageRunner.cpp
  Assets/ProjectWizard.cpp
  Interaction/TileBrush.cpp
  Layers/TilemapLayerOps.cpp
  Tooling/IconCatalog.cpp
  Tooling/ItemModel.cpp
  Tooling/ThumbCache.cpp
  Tooling/UndoStack.cpp)
target_include_directories(lemon-editor-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(lemon-editor-core PRIVATE ${stb_SOURCE_DIR} ${imgui_SOURCE_DIR})
target_link_libraries(lemon-editor-core
  # json 头路径随 PUBLIC 传给上层（M4.6：recent.json 在 App 层读写）
  PUBLIC lemon-engine nlohmann_json::nlohmann_json)
target_compile_features(lemon-editor-core PUBLIC cxx_std_20)

# ---------------------------------------------------------------------------
# lemon-imgui — Dear ImGui 官方源包装（docking 分支 v1.92.9b-docking）
# third-party 源：警告全关（不进项目 -Werror 面）；backend 两 TU 链 SDL3/Vulkan
add_library(lemon-imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_demo.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
target_include_directories(lemon-imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends
                                            ${imgui_SOURCE_DIR}/misc/cpp)
target_link_libraries(lemon-imgui PUBLIC SDL3::SDL3 Vulkan::Vulkan)
target_compile_features(lemon-imgui PUBLIC cxx_std_20)
if(NOT MSVC)
  target_compile_options(lemon-imgui PRIVATE -w)
endif()

# ---------------------------------------------------------------------------
# lemon-editor — 同源双入口的编辑器入口（ADR-005）
add_executable(lemon-editor
  EditorEntry.cpp
  App/EditorApp.cpp
  App/EditorAppActions.cpp
  App/EditorAppChrome.cpp
  App/EditorCommands.cpp
  App/EditorAppScripts.cpp
  App/EditorAppSmoke.cpp
  App/EditorAppSmokeTpl.cpp
  App/EditorAppSmokeUirml.cpp
  App/EditorAppSmokeUibind.cpp
  App/EditorAppSmokeUikit.cpp
  App/EditorAppSmokeUipreview.cpp
  App/EditorAppSmokeAssets.cpp
  App/EditorAppSmokeUiloc.cpp
  App/EditorAppSmokeAudio.cpp
  App/EditorAppSmokeLight.cpp
  App/EditorAppSmokeFx.cpp
  App/EditorAppSmokeTilemap.cpp
  App/EditorAppSmokeYsort.cpp
  App/EditorAppSmokeViewport.cpp
  App/EditorAppSmokeTile.cpp
  App/EditorAppSmokeTd.cpp
  App/EditorAppSmokePackage.cpp
  App/EditorAppBench.cpp
  App/EditorAppFinal.cpp
  App/EditorAppUiBridge.cpp
  App/EditorAppScriptReload.cpp
  App/RecentProjects.cpp
  App/ImGuiBackend.cpp
  Panels/Panels.cpp
  Panels/AnimationPanel.cpp
  Panels/AnimControllerPanel.cpp
  Panels/AssetBrowserPanel.cpp
  Panels/HierarchyPanel.cpp
  Panels/InspectorPanel.cpp
  Panels/PackagePanel.cpp
  Panels/ProfilerPanel.cpp
  Panels/TilePalettePanel.cpp
  Panels/ViewportPanels.cpp
  Interaction/ViewportRenderer.cpp
  Templates/VsTemplateGen.cpp
  Templates/TdTemplateGen.cpp
  Tooling/AssetView.cpp
  Tooling/CellImage.cpp
  Tooling/FilePicker.cpp
  Tooling/Reveal.cpp
  Tooling/Theme.cpp)
target_include_directories(lemon-editor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${stb_SOURCE_DIR})
target_link_libraries(lemon-editor PRIVATE lemon-editor-core lemon-imgui)
target_compile_features(lemon-editor PRIVATE cxx_std_20)

if(MSVC)
  # W6 拖入闪退取证（2026-10-06）：链接器 map = 崩溃偏移→符号的文本表，配合
  # WER LocalDumps 的 dmp 免调试器定位出错函数（只出 .map 文件，零行为影响）
  target_link_options(lemon-editor PRIVATE "/MAP")
endif()

# M4.4 脚本宿主：--script 需要 LEMON.Entry 产物路径宏（无脚本层构建 = 该参数降级告警）
if(LEMON_BUILD_SCRIPTING)
  target_link_libraries(lemon-editor PRIVATE lemon-csharp)
  add_dependencies(lemon-editor lemon-dotnet-asm)
endif()

# M5 批④：模板项目源根（向导 vs-survivor 分支 / --gen-vs-template / --smoke-template）
# M10 批③：UiKit 安装面（ProjectWizard 在 editor-core——定义上移库目标，
# lemon-editor 经链接传递同值）
target_compile_definitions(lemon-editor-core PUBLIC
  LEMON_TEMPLATE_DIR="${CMAKE_SOURCE_DIR}/Templates")

# M7c 批③：编辑器 UI 文案翻译源（Strings/<lang>/*.json；启动扫描装载，改动免编译）
target_compile_definitions(lemon-editor PRIVATE
  LEMON_EDITOR_STRINGS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Strings")

# S2 批②：打包编排脚本绝对路径（PackageRunner/Package 面板/冒烟单源——
# 编辑器构建树与引擎仓库同源假设与 LEMON_TEMPLATE_DIR 同口径）
target_compile_definitions(lemon-editor PRIVATE
  LEMON_PACKAGE_SCRIPT="${CMAKE_SOURCE_DIR}/tools/package-win.sh")

# M6a 批③b（ADR-014）：引擎 UI 正字随仓库（Noto Sans SC，OFL——Engine/Ui/Fonts；
# EditorApp 经此宏装载为 RmlUi fallback 字体；打包 runtime 的字体分发形态归 M8）
target_compile_definitions(lemon-editor PRIVATE
  LEMON_ENGINE_FONT_DIR="${CMAKE_SOURCE_DIR}/Engine/Ui/Fonts")

if(APPLE)
  # 进程内 NSEvent 滚轮旁听（App/ScrollWheelTap.mm；SceneView 精密滚轮的像素量输入源，
  # SDL 在 mac 不出该值）。单 TU 开 ARC（本地监视器 block/monitor 的引用计数）
  target_sources(lemon-editor PRIVATE App/ScrollWheelTap.mm)
  set_source_files_properties(App/ScrollWheelTap.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")

  # 开窗口目标必带（同 anim-smoke；DevLog P1）：brew 验证层 JSON 裸名 dlopen 靠此命中
  set_target_properties(lemon-editor PROPERTIES
    BUILD_RPATH "/usr/local/lib" INSTALL_RPATH "/usr/local/lib")
endif()
