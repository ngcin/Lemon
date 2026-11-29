# M15 批①：Editor/ 字面色字面量只准出现在 Editor/Tooling/Theme.h / Theme.cpp。
# 由 tests/imgui_isolation.cmake 末尾 include() 执行，保持 ctest 4/4。
#
# 命中：ImVec4 / ImColor 的直接初始化、具名声明、`ImVec4 x = {…}` 拷贝列表初始化，以及
# IM_COL32(r, g, b …)——前三个通道里只要有一个以数字字面量开头就算（变量矩形、token 派生
# 透明度不命中）。实参换行先并成一条逻辑行再判；行注释与单行块注释先剥掉。
# 豁免只有两条，都按内容锚定、不按文件或行号：
#   · 全透明哨兵 (0, 0, 0, 0) 的各种写法
#   · IM_COL32(255, 255, 255, 255)（AddImage 无着色）
# 不在范围：裸 u32 / 十六进制色（游戏内容色，语法上分不开）、多行块注释。
# 扫描器是函数：先对 tests/fixtures/theme-literals/ 自检（期望命中逐行写死），再扫真实树。

set(_tl_arg "[^,()]*") # 一个实参（不含嵌套括号 / 逗号）
# 数字字面量的开头（可带 C 风格 cast 前缀）
set(_tl_num "(\\([A-Za-z_][A-Za-z0-9_ \t]*\\)[ \t]*)?[-+]?([0-9]|[.][0-9])")
# 前三个通道任一是数字字面量
set(_tl_any3 "(${_tl_num}|${_tl_arg},[ \t]*${_tl_num}|${_tl_arg},[ \t]*${_tl_arg},[ \t]*${_tl_num})")
set(_tl_open "(ImVec4|ImColor)[ \t]*([A-Za-z_][A-Za-z0-9_]*[ \t]*)?[({][ \t]*")
set(_tl_hit "${_tl_open}${_tl_any3}|(ImVec4|ImColor)[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]*=[ \t]*[{][ \t]*${_tl_any3}|IM_COL32[ \t]*\\([ \t]*${_tl_any3}")
set(_tl_z "0(f|[.]0f?|[.]f)?")
set(_tl_exempt "${_tl_open}${_tl_z}[ \t]*,[ \t]*${_tl_z}[ \t]*,[ \t]*${_tl_z}[ \t]*,[ \t]*${_tl_z}[ \t]*[)}]|IM_COL32[ \t]*\\([ \t]*255[ \t]*,[ \t]*255[ \t]*,[ \t]*255[ \t]*,[ \t]*255[ \t]*\\)")
set(_tl_kw "ImVec4|ImColor|IM_COL32")

# 宏不改作用域，且不吃文本实参（宏实参是文本替换，行内的双引号会炸）——一律经 ${_tl_cur} 传。
macro(lemon_tl_parens) # 把 ${_tl_cur} 里的 ( − ) 个数累加进 _tl_depth
  string(REGEX MATCHALL "\\(" _tl_o "${_tl_cur}")
  string(REGEX MATCHALL "\\)" _tl_c "${_tl_cur}")
  list(LENGTH _tl_o _tl_no)
  list(LENGTH _tl_c _tl_nc)
  math(EXPR _tl_depth "${_tl_depth} + ${_tl_no} - ${_tl_nc}")
endmacro()

macro(lemon_tl_check _line) # 判 ${_tl_cur} 这条逻辑行；命中记成「相对路径:行号」
  string(REGEX REPLACE "${_tl_exempt}" "" _tl_t "${_tl_cur}")
  if(_tl_t MATCHES "${_tl_hit}")
    list(APPEND _tl_hits "${_tl_rel}:${_line}")
  endif()
endmacro()

# 扫描 <root>/Editor 下的 *.cpp / *.h / *.mm，把命中写进 <out-var>（「相对路径:行号」列表）。
function(lemon_theme_literals_scan root out)
  file(GLOB_RECURSE _tl_srcs "${root}/Editor/*.cpp" "${root}/Editor/*.h" "${root}/Editor/*.mm")
  set(_tl_hits "")
  foreach(_tl_f IN LISTS _tl_srcs)
    file(RELATIVE_PATH _tl_rel "${root}" "${_tl_f}")
    if(_tl_rel STREQUAL "Editor/Tooling/Theme.h" OR _tl_rel STREQUAL "Editor/Tooling/Theme.cpp")
      continue()
    endif()
    # ENCODING UTF-8 不能省：默认 ASCII 模式把每个非 ASCII 字节当分隔符，中文注释一来行号就漂
    file(STRINGS "${_tl_f}" _tl_lines ENCODING UTF-8)
    set(_tl_n 0)
    set(_tl_buf "")
    set(_tl_depth 0)
    set(_tl_start 0)
    foreach(_tl_line IN LISTS _tl_lines)
      math(EXPR _tl_n "${_tl_n} + 1")
      if(_tl_depth GREATER 0) # 续行：并入未闭合的构造
        string(REGEX REPLACE "//.*$" "" _tl_cur "${_tl_line}")
        string(STRIP "${_tl_cur}" _tl_cur)
        string(APPEND _tl_buf " ${_tl_cur}")
        lemon_tl_parens()
        math(EXPR _tl_run "${_tl_n} - ${_tl_start}")
        if(NOT _tl_depth GREATER 0 OR _tl_run GREATER 40) # 闭合，或失控兜底
          set(_tl_cur "${_tl_buf}")
          lemon_tl_check(${_tl_start})
          set(_tl_depth 0)
        endif()
        continue()
      endif()
      if(NOT _tl_line MATCHES "${_tl_kw}")
        continue()
      endif()
      string(REGEX REPLACE "//.*$" "" _tl_s "${_tl_line}") # 剥行注释
      string(REGEX REPLACE "/\\*.*\\*/" "" _tl_s "${_tl_s}") # 剥单行块注释
      if(NOT _tl_s MATCHES "${_tl_kw}") # 关键字只在注释里
        continue()
      endif()
      # 行尾停在未闭合的实参上：最后一个关键字之后并入后续行再判（之前的部分照常判）
      string(REGEX MATCH "^.*(${_tl_kw})" _tl_pre "${_tl_s}") # 贪心 → 截到最后一个关键字
      string(REGEX MATCH "(${_tl_kw})$" _tl_kwlast "${_tl_pre}")
      string(LENGTH "${_tl_kwlast}" _tl_kwlen)
      string(LENGTH "${_tl_pre}" _tl_prelen)
      math(EXPR _tl_split "${_tl_prelen} - ${_tl_kwlen}")
      string(SUBSTRING "${_tl_s}" "${_tl_split}" -1 _tl_tail) # 最后一个关键字到行尾
      set(_tl_cur "${_tl_tail}")
      set(_tl_depth 0)
      lemon_tl_parens()
      if(_tl_depth GREATER 0)
        string(SUBSTRING "${_tl_s}" 0 "${_tl_split}" _tl_cur)
        lemon_tl_check(${_tl_n})
        set(_tl_buf "${_tl_tail}")
        set(_tl_start "${_tl_n}")
      else()
        set(_tl_cur "${_tl_s}")
        lemon_tl_check(${_tl_n})
      endif()
    endforeach()
    if(_tl_depth GREATER 0) # 文件尾仍未闭合
      set(_tl_cur "${_tl_buf}")
      lemon_tl_check(${_tl_start})
    endif()
  endforeach()
  set(${out} "${_tl_hits}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------- 自检 + 实扫
lemon_theme_literals_scan("${CMAKE_CURRENT_LIST_DIR}/fixtures/theme-literals" _tl_self)
set(_tl_want
  "Editor/Foo/Theme.cpp:3"
  "Editor/Panels/AssetBrowserPanel.cpp:2"
  "Editor/Panels/ObjC.mm:2"
  "Editor/Panels/Probe.cpp:6" "Editor/Panels/Probe.cpp:7" "Editor/Panels/Probe.cpp:8"
  "Editor/Panels/Probe.cpp:9" "Editor/Panels/Probe.cpp:10" "Editor/Panels/Probe.cpp:11"
  "Editor/Panels/Probe.cpp:12" "Editor/Panels/Probe.cpp:13" "Editor/Panels/Probe.cpp:14"
  "Editor/Panels/Probe.cpp:15"
  "Editor/Panels/Probe.cpp:17" "Editor/Panels/Probe.cpp:19" "Editor/Panels/Probe.cpp:21"
  "Editor/Panels/Probe.cpp:23" "Editor/Panels/Probe.cpp:25" "Editor/Panels/Probe.cpp:26"
  "Editor/Panels/Probe.cpp:27")
list(SORT _tl_self)
list(SORT _tl_want)
if(NOT "${_tl_self}" STREQUAL "${_tl_want}")
  message(SEND_ERROR "[theme-literals] 自检失败：扫描器与夹具期望不一致\n  实得：${_tl_self}\n  期望：${_tl_want}")
  message(FATAL_ERROR "[theme-literals] 自检未过（改扫描器必须同步改期望，或反之）")
endif()

lemon_theme_literals_scan("${CMAKE_CURRENT_LIST_DIR}/.." _tl_hits)
foreach(_tl_h IN LISTS _tl_hits)
  message(SEND_ERROR "[theme-literals] ${_tl_h}  字面色字面量应收编到 Editor/Tooling/Theme.h")
endforeach()
if(NOT "${_tl_hits}" STREQUAL "")
  message(FATAL_ERROR "[theme-literals] Editor/ 字面色字面量越界（见上）")
endif()
message(STATUS "[theme-literals] 自检通过；Editor/ 字面色字面量仅在 Theme.h / Theme.cpp（ImVec4 / ImColor / IM_COL32；豁免 = 全透明哨兵 + IM_COL32 白色无着色）")
