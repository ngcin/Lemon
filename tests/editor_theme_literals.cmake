# M15 批①：Editor/ 字面色字面量只准出现在 Theme.h / Theme.cpp（+ 登记豁免）。
# 由 tests/imgui_isolation.cmake 末尾 include() 执行，保持 ctest 4/4。
# 规则：ImVec4 前三通道为数字字面量即命中；theme:: 派生透明度、矩形变量不命中。
file(GLOB_RECURSE _editor_sources
  "${CMAKE_CURRENT_LIST_DIR}/../Editor/*.cpp"
  "${CMAKE_CURRENT_LIST_DIR}/../Editor/*.h")

set(_theme_violations "")
foreach(f IN LISTS _editor_sources)
  get_filename_component(_name "${f}" NAME)
  if(_name STREQUAL "Theme.h" OR _name STREQUAL "Theme.cpp")
    continue()
  endif()
  # 登记豁免：资产类型 tint（RML 紫 / RCSS 品红 / Audio 青，非 chrome；需要时再收编）
  if(_name STREQUAL "AssetBrowserPanel.cpp")
    continue()
  endif()
  file(STRINGS "${f}" _lines)
  set(_line_no 0)
  foreach(line IN LISTS _lines)
    math(EXPR _line_no "${_line_no} + 1")
    if(line MATCHES "ImVec4[ \t]*([A-Za-z_][A-Za-z0-9_]*[ \t]*)?[({][ \t]*[-+]?[0-9.]+f?[ \t]*,[ \t]*[-+]?[0-9.]+f?[ \t]*,[ \t]*[-+]?[0-9.]+f?[ \t]*,")
      # 全透明哨兵豁免
      if(line MATCHES "ImVec4[ \t]*([A-Za-z_][A-Za-z0-9_]*[ \t]*)?[({][ \t]*0([.]0f?)?[ \t]*,[ \t]*0([.]0f?)?[ \t]*,[ \t]*0([.]0f?)?[ \t]*,")
        continue()
      endif()
      list(APPEND _theme_violations "${f}:${_line_no}: ${line}")
    endif()
  endforeach()
endforeach()

if(_theme_violations)
  foreach(v IN LISTS _theme_violations)
    message(SEND_ERROR "[theme-literals] 字面色字面量应收编到 Theme.h: ${v}")
  endforeach()
  message(FATAL_ERROR "[theme-literals] Editor/ 字面色字面量越界（见上）")
endif()
message(STATUS "[theme-literals] Editor/ 字面色字面量仅在 Theme.h / Theme.cpp + 登记豁免（断言通过）")