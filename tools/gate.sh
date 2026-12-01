#!/bin/bash
# Lemon 分级门禁——把「每次改完都跑回归 full + 金回放（约 1 小时）」拆成按改动面取用
# （AGENTS.md「分级脚本 L0/L1 待建」兑现；口径登记 09-Testing §9）
#
# 用法：tools/gate.sh <l0|l1|l2> [选项]
#   l0   每次改完代码：增量构建 + editor-regression.sh quick（ctest 四项 + 基础冒烟）
#   l1   任务收尾 / 提交前：l0 的步 + 按改动面选出的回归步 + 金回放（改到确定性核心才带）
#   l2   批收口：tools/ci-daily.sh（增量构建 → 回归 full → bench-lights/td-flow → 金回放三档）
#
# l0/l1 选项：
#   --skip-build    跳过增量构建（刚建过）
# l1 选项：
#   --base <ref>    改动面比对基线（缺省 HEAD = 工作树未提交改动，含未跟踪文件；
#                   提交后再验用 --base <批次起点>）
#   --dry-run       只打印计划（文件 → 规则 → 步集），不构建不跑
#   --add <id,id…>  追加回归步——映射表漏项时的手动兜底（id 见 editor-regression.sh --list）
#   --full          不按改动面裁步，回归走 full（仍不含 ci-daily 的 bench-lights/td-flow）
#   --replay        强制带金回放三档
# l2 选项：透传给 ci-daily.sh（--skip-build）
#
# 退出码：0 全绿 / 1 有红 / 2 回归守卫中止（编辑器交互会话在场）/ 3 用法或映射表失配
#
# 纪律：L1 是「少跑无关步」，不是「降低判据」——选中步的判定与 full 逐步同源；未入表的
# 路径一律升级 full；映射表对不上回归链的步 id 即红（防显示名改了映射静默漏步）。
# 批收口仍必须过 l2。
set -u
cd "$(dirname "${0}")/.."
export PATH="/usr/local/bin:/opt/homebrew/bin:${PATH}"

usage() {
    sed -n '/^# 用法/,/^# 批收口/p' "${0}" | sed 's/^# \{0,1\}//'
}
now_ms() { perl -MTime::HiRes=time -e 'printf "%d\n", time * 1000'; }
fmt_ms() { # 毫秒 → 人读：< 60s 记 12.3s，否则 3m05s
    if [ "${1}" -ge 60000 ]; then
        printf '%dm%02ds' $(( ${1} / 60000 )) $(( ${1} % 60000 / 1000 ))
    else
        awk -v ms="${1}" 'BEGIN { printf "%.1fs", ms / 1000 }'
    fi
}

TIER="${1:-}"
case "${TIER}" in
    l0|l1|l2) shift ;;
    -h|--help) usage; exit 0 ;;
    *) usage; exit 3 ;;
esac
BASE=HEAD
DRY=0
SKIP_BUILD=0
ADD=""
FORCE_FULL=0
FORCE_REPLAY=0
while [ $# -gt 0 ]; do
    case "${1}" in
        --base|--add)
            if [ $# -lt 2 ]; then echo "ABORT: ${1} 缺参数"; usage; exit 3; fi
            case "${1}" in --base) BASE="${2}" ;; --add) ADD="${2}" ;; esac
            shift 2 ;;
        --skip-build) SKIP_BUILD=1; shift ;;
        --dry-run) DRY=1; shift ;;
        --full) FORCE_FULL=1; shift ;;
        --replay) FORCE_REPLAY=1; shift ;;
        *) echo "ABORT: 未知选项 ${1}"; usage; exit 3 ;;
    esac
done
if [ "${TIER}" != "l1" ] && { [ "${DRY}" -eq 1 ] || [ "${FORCE_FULL}" -eq 1 ] || [ "${FORCE_REPLAY}" -eq 1 ] || [ -n "${ADD}" ] || [ "${BASE}" != "HEAD" ]; }; then
    echo "ABORT: --base / --dry-run / --add / --full / --replay 只属于 l1"
    usage
    exit 3
fi

build() { # 增量构建（与 ci-daily 同口径）；失败 = 环境态红，门禁不跑
    local log
    log="$(mktemp /tmp/lemon-gate-build.XXXXXX)"
    echo "-- incremental build (preset mac) --"
    if cmake --build --preset mac >"${log}" 2>&1; then
        echo "build OK ($(tail -1 "${log}" | head -c 120))"
        rm -f "${log}"
        return 0
    fi
    echo "BUILD-FAIL（工作树 WIP 或依赖变动——门禁未跑；非回归红）"
    tail -15 "${log}"
    echo "(完整日志 ${log})"
    return 1
}

if [ "${TIER}" = "l2" ]; then
    echo "== gate l2 → tools/ci-daily.sh（进度与结果写 build/ci-reports/$(date +%Y-%m-%d).log，可 tail -f）=="
    [ "${SKIP_BUILD}" -eq 1 ] && set -- --skip-build
    exec tools/ci-daily.sh "$@"
fi

if [ "${TIER}" = "l0" ]; then
    echo "== gate l0（构建 + 回归 quick）=="
    [ "${SKIP_BUILD}" -eq 1 ] || build || exit 1
    tools/editor-regression.sh quick
    exit $?
fi

# =========================================================================
# l1：改动面 → 受影响步
# =========================================================================

# quick 九步：l1 恒带（任何代码改动至少过这层；ctest 四项含单测与 script-tests）
QUICK="ctest-4-4 guid-lint basic-smoke smoke-close-clean smoke-close-dirty smoke-drag smoke-ui smoke-assets hidpi-smoke"
TAB="$(printf '\t')"

# —— 区域 → 回归步集 / 金回放档 ——
# 每行：<区域>|<本区域追加的回归步 id>|<金回放档>。空 = 无；* = 回归走 full。
# 步 id 与 tools/editor-regression.sh --list 同源（启动时对账，失配即红）。quick 九步
# 恒带，不写在这里。取值原则：宁多勿漏——拿不准的面并入更宽的区域；实测耗时
# （build/ci-reports/regress-timing.tsv；2026-11-28 首测 full 48 步 = 6m39s，其中
# smoke-td 1m54s + template-chain 1m08s 占 46%）证明某步贵且关联弱，再收窄。
AREA_TABLE="
none||
full|*|sim-st sim-mt script tilemap
buildsys|*|
sim|game-smoke scene-smoke viewport-smoke script-chain-smoke smoke-td final-acceptance bench-survivor-gate|sim-st sim-mt script tilemap
renderer|uirml-noscript-smoke smoke-light smoke-fx smoke-tilemap smoke-ysort smoke-uipreview smoke-viewport-editor light-smoke fx-smoke game-smoke viewport-smoke final-acceptance bench-survivor-gate|
ui|uirml-chain-smoke uirml-noscript-smoke uibind-smoke smoke-uipreview smoke-uiloc smoke-uikit game-smoke scene-smoke viewport-smoke template-chain-smoke smoke-td final-acceptance|
script|script-chain-smoke uirml-chain-smoke uibind-smoke smoke-uipreview smoke-uiloc smoke-uikit game-smoke scene-smoke light-smoke fx-smoke viewport-smoke td-author-path-smoke td-template-smoke template-chain-smoke smoke-td final-acceptance|script
assets|asset-chain-smoke guid-chain-smoke anim-chain-smoke anim-chain-smoke-en audio-chain-smoke game-smoke viewport-smoke smoke-tile smoke-tilemap smoke-ysort td-template-regen final-acceptance pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template sheet-sample-regen|script
audio|audio-chain-smoke game-smoke scene-smoke viewport-smoke final-acceptance|
serial|scene-rt-save scene-rt-reopen smoke-tile smoke-tilemap smoke-ysort td-template-regen td-template-smoke td-author-path-smoke game-smoke viewport-smoke final-acceptance|script tilemap
entry|game-smoke scene-smoke light-smoke fx-smoke viewport-smoke td-author-path-smoke td-template-smoke pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template|
userdirs|pkg-saves pkg-cwdtrap game-smoke viewport-smoke|
ed-all|asset-chain-smoke anim-chain-smoke anim-chain-smoke-en template-chain-smoke guid-chain-smoke audio-chain-smoke uirml-chain-smoke uirml-noscript-smoke uibind-smoke script-chain-smoke final-acceptance scene-rt-save scene-rt-reopen smoke-light smoke-fx smoke-tilemap smoke-ysort smoke-tile smoke-uikit smoke-uipreview smoke-uiloc smoke-viewport-editor td-template-regen smoke-td bench-survivor-gate package-panel package-panel-en smoke-ui-en|
ed-assets|asset-chain-smoke|
ed-audio|audio-chain-smoke|
ed-fx|smoke-fx|
ed-light|smoke-light|
ed-package|pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template package-panel package-panel-en|
ed-td|smoke-td td-template-regen td-template-smoke|
ed-tile|smoke-tile smoke-tilemap|
ed-tilemap|smoke-tilemap smoke-tile|
ed-template|td-template-regen td-template-smoke template-chain-smoke smoke-td game-smoke scene-smoke light-smoke fx-smoke viewport-smoke|
ed-uibind|uibind-smoke|
ed-uiloc|smoke-uiloc|
ed-uipreview|smoke-uipreview uirml-chain-smoke|
ed-uirml|uirml-chain-smoke uirml-noscript-smoke|
ed-ysort|smoke-ysort|
ed-smoke-core|anim-chain-smoke anim-chain-smoke-en guid-chain-smoke|
ed-final|final-acceptance|
ed-bench|bench-survivor-gate|
ed-scripts|script-chain-smoke uirml-chain-smoke uibind-smoke smoke-uikit smoke-uipreview smoke-uiloc smoke-viewport-editor template-chain-smoke td-template-smoke td-author-path-smoke game-smoke viewport-smoke|
ed-ui|smoke-drag smoke-ui smoke-ui-en scene-rt-save scene-rt-reopen final-acceptance|
ed-anim|anim-chain-smoke anim-chain-smoke-en|
ed-hierarchy|smoke-ui smoke-tile final-acceptance|
ed-inspector|smoke-ui smoke-ysort smoke-tile smoke-light final-acceptance|
ed-viewport|smoke-drag smoke-ui smoke-tile smoke-tilemap smoke-ysort smoke-viewport-editor smoke-light smoke-fx final-acceptance|
ed-thumb|asset-chain-smoke anim-chain-smoke|
ed-undo|smoke-ui smoke-tile smoke-tilemap smoke-ysort anim-chain-smoke smoke-assets final-acceptance|
ed-watcher|asset-chain-smoke uirml-chain-smoke smoke-uipreview final-acceptance smoke-assets|
ed-wizard|final-acceptance template-chain-smoke smoke-uikit td-template-smoke smoke-td|
ed-i18n|anim-chain-smoke-en smoke-ui smoke-ui-en smoke-assets smoke-tile smoke-tilemap final-acceptance package-panel package-panel-en|
tmpl-shared|td-template-regen td-template-smoke template-chain-smoke smoke-td game-smoke scene-smoke light-smoke fx-smoke viewport-smoke pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template|
tmpl-vs|template-chain-smoke game-smoke scene-smoke light-smoke fx-smoke viewport-smoke pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template|
tmpl-td|td-template-regen td-template-smoke smoke-td|
demo-svr|package-panel package-panel-en package-win-dry|
demo-tdauthor|td-author-path-smoke|
unit|sheet-sample-regen|
unit-script|script-chain-smoke uirml-chain-smoke|
packager|pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template package-panel package-panel-en|
vmfarm|package-win-dry package-panel|
gold||sim-st sim-mt script tilemap
bench-sim|bench-survivor-gate|sim-st sim-mt script
bench-script||script
"

area_row() { # area_row <区域> → "<步集>|<金回放档>"（表行去掉区域列）；查无 = 空
    printf '%s\n' "${AREA_TABLE}" | grep -m1 -E "^${1}\|" | cut -d'|' -f2-
}

classify() { # classify <仓库相对路径> → 区域标签（自上而下首匹配：越具体的越靠前）
    local p="${1}"
    case "${p}" in
        # —— 不进门禁：文档 / 样例工程 / 本地配置 / 开发工具 ——
        docs/*|*.md|.clang-format|.editorconfig|.gitignore|.DS_Store|.github/*|.zcode/*|.workbuddy-ai/*) echo none ;;
        spike/*|tools/build-manual.*|tools/coverage.sh|tools/mutation-audit.py|tools/com.lemon.ci-daily.plist) echo none ;;
        demo/svr-test/*) echo demo-svr ;;
        demo/td-author-path/*) echo demo-tdauthor ;;
        demo/*) echo none ;;
        # —— 门禁脚本自身动了 = 全链复验 ——
        tools/editor-regression.sh|tools/ci-daily.sh|tools/gate.sh|tools/replay-golden.sh) echo full ;;
        tools/gen-sheet-tileset.mjs|Samples/Assets/sheet-grass/*) echo unit ;;
        tools/guid-lint.sh|tools/gen-autotile-assets.mjs) echo unit ;;
        tools/packager/*) echo packager ;;
        tools/package-win.sh|tools/vm/*) echo vmfarm ;;
        # —— 构建系统（横切：链接面 / 依赖 / 编译选项变了，什么都可能受影响）——
        CMakeLists.txt|CMakePresets.json|cmake/*|*/CMakeLists.txt|*/*.cmake) echo buildsys ;;
        # —— 引擎内核 ——
        Engine/ECS/*|Engine/Components/*|Engine/Systems/*|Engine/Physics2D/*) echo sim ;;
        Engine/Core/Random.h|Engine/Core/JobSystem.*) echo sim ;;
        Engine/Scripting/dotnet/TestScript/*) echo unit-script ;;
        Engine/Scripting/*) echo script ;;
        Engine/Renderer/*) echo renderer ;;
        Engine/Ui/*) echo ui ;;
        Engine/Audio/*) echo audio ;;
        Engine/Assets/*) echo assets ;;
        Engine/Serialization/*) echo serial ;;
        Engine/Entry/*) echo entry ;;
        Engine/Platform/UserDirs.*) echo userdirs ;;
        Engine/Platform/*) echo full ;; # 窗口 / 输入面：所有冒烟共用
        Engine/Core/*|Engine/*) echo full ;; # 数学 / 日志 / 容器等横切面
        # —— 编辑器：App/ 按冒烟夹具文件一一对应，其余按面板 / 子系统 ——
        Editor/App/EditorAppSmokeAssets.cpp|Editor/Panels/AssetBrowserPanel.cpp) echo ed-assets ;;
        Editor/App/EditorAppSmokeAudio.cpp) echo ed-audio ;;
        Editor/App/EditorAppSmokeFx.cpp) echo ed-fx ;;
        Editor/App/EditorAppSmokeLight.cpp) echo ed-light ;;
        Editor/App/EditorAppSmokePackage.cpp|Editor/Panels/PackagePanel.cpp|Editor/Assets/PackageRunner.*) echo ed-package ;;
        Editor/App/EditorAppSmokeTd.cpp) echo ed-td ;;
        Editor/App/EditorAppSmokeTile.cpp|Editor/Panels/TilePalettePanel.cpp|Editor/Interaction/TileBrush.*|Editor/Tooling/CellImage.*|Editor/Layers/*|Editor/Tooling/LayerIcons.h) echo ed-tile ;;
        Editor/App/EditorAppSmokeTilemap.cpp) echo ed-tilemap ;;
        Editor/App/EditorAppSmokeTpl.cpp|Editor/App/EditorAppSmokeUikit.cpp|Editor/Templates/*) echo ed-template ;;
        Editor/App/EditorAppSmokeUibind.cpp) echo ed-uibind ;;
        Editor/App/EditorAppSmokeUiloc.cpp) echo ed-uiloc ;;
        Editor/App/EditorAppSmokeUipreview.cpp) echo ed-uipreview ;;
        Editor/App/EditorAppSmokeUirml.cpp|Editor/App/EditorAppUiBridge.cpp) echo ed-uirml ;;
        Editor/App/EditorAppSmokeYsort.cpp) echo ed-ysort ;;
        Editor/App/EditorAppSmokeViewport.cpp) echo ed-viewport ;;
        Editor/App/EditorAppSmoke.cpp) echo ed-smoke-core ;;
        Editor/App/EditorAppFinal.cpp) echo ed-final ;;
        Editor/App/EditorAppBench.cpp) echo ed-bench ;;
        Editor/App/EditorAppScripts.cpp|Editor/App/EditorAppScriptReload.cpp) echo ed-scripts ;;
        Editor/App/RecentProjects.*) echo ed-ui ;;
        Editor/Panels/AnimationPanel.cpp|Editor/Panels/AnimControllerPanel.cpp) echo ed-anim ;;
        Editor/Panels/HierarchyPanel.cpp) echo ed-hierarchy ;;
        Editor/Panels/InspectorPanel.cpp) echo ed-inspector ;;
        Editor/Panels/ViewportPanels.cpp|Editor/Interaction/*) echo ed-viewport ;;
        Editor/Tooling/AssetView.*|Editor/Tooling/ItemModel.*|Editor/Tooling/FilePicker.*|Editor/Tooling/Reveal.*) echo ed-assets ;;
        Editor/Tooling/ThumbCache.*) echo ed-thumb ;;
        Editor/Tooling/UndoStack.*) echo ed-undo ;;
        Editor/Assets/FileWatcher.*) echo ed-watcher ;;
        Editor/Assets/ProjectWizard.*) echo ed-wizard ;;
        Editor/Assets/*) echo assets ;;
        Editor/Localization/*|Editor/Strings/*) echo ed-i18n ;;
        Editor/*) echo ed-all ;;
        # —— 模板 / 样例 ——
        Templates/tower-defense/*) echo tmpl-td ;;
        Templates/vs-survivor/*) echo tmpl-vs ;;
        Templates/Shared/*) echo tmpl-shared ;;
        Samples/bench-sim/*) echo bench-sim ;;
        Samples/bench-script/*) echo bench-script ;;
        Samples/Assets/autotile-ground/*) echo unit ;;
        Samples/Assets/*) echo tmpl-vs ;;
        Samples/*) echo full ;;
        # —— 测试 ——
        tests/replay-golden/*) echo gold ;;
        tests/script/*) echo unit-script ;;
        tests/*) echo unit ;;
        # —— 其余一律全量（新目录 / 新工具未入表 = 不赌）——
        *) echo full ;;
    esac
}

changed_files() { # 相对基线的改动文件：已暂存 + 未暂存 + 未跟踪（删除 / 改名也在内）。
                  # LEMON_GATE_FILES=<清单文件> 可顶替（配 --dry-run 问「假设这些路径变了会跑什么」）
    if [ -n "${LEMON_GATE_FILES:-}" ]; then cat "${LEMON_GATE_FILES}"; return 0; fi
    { git diff --name-only "${BASE}" --
      git ls-files --others --exclude-standard
    } | sort -u
}

table_steps() { # 全表出现过的步 id（对账 / 覆盖检查用）
    printf '%s\n' "${AREA_TABLE}" | cut -d'|' -f2 | tr ' ' '\n' | grep -v -E '^\*?$'
}

validate_table() { # 映射表 ↔ 回归链对账：表里的步 id（含 --add）必须都在 --list 里——显示名
                   # 首段改了 = 映射静默漏步，必须当场红；--list 有而全表没有的步只告警
    local known bad="" id
    known="$(tools/editor-regression.sh --list)"
    [ -n "${known}" ] || { echo "== ABORT: 取不到回归步清单（tools/editor-regression.sh --list）=="; exit 3; }
    for id in ${QUICK} ${ADD//,/ } $(table_steps); do
        echo "${known}" | grep -qx -- "${id}" || bad="${bad} ${id}"
    done
    if [ -n "${bad}" ]; then
        echo "== ABORT: 映射表引用了回归链没有的步 id（显示名首段改了？对照 tools/editor-regression.sh --list）：${bad} =="
        exit 3
    fi
    for id in ${known}; do
        case " $(table_steps | tr '\n' ' ') ${QUICK} " in
            *" ${id} "*) ;;
            *) echo "  warn: 步 ${id} 未被任何 l1 规则覆盖（只在 full / l2 跑）" ;;
        esac
    done
}

add_step() { # add_step <id…>：入受影响步集（去重、保持首现序；quick 恒带步不重复计入）
    local id
    for id in "$@"; do
        case " ${QUICK} " in *" ${id} "*) continue ;; esac
        case " ${STEPS} " in *" ${id} "*) ;; *) STEPS="${STEPS} ${id}" ;; esac
    done
}
add_replay() { # add_replay <档…>：入金回放档集（去重、保持首现序）
    local t
    for t in "$@"; do
        case " ${REPLAY} " in *" ${t} "*) ;; *) REPLAY="${REPLAY} ${t}" ;; esac
    done
}
extra_checks() { # 区域附带、不在回归链里的同面防线
    local a rc=0
    for a in "$@"; do
        case "${a}" in
            # i18n：en / zh-CN 键集对齐 + 代码消费键在场
            ed-i18n) echo "-- i18n alignment (Editor/Strings/check_alignment.py) --"
                    python3 Editor/Strings/check_alignment.py || rc=1 ;;
        esac
    done
    return ${rc}
}

git rev-parse --verify --quiet "${BASE}^{commit}" >/dev/null 2>&1 || {
    echo "== ABORT: --base '${BASE}' 不是有效提交 =="
    exit 3
}
validate_table

STEPS=""
REPLAY=""
AREAS=""
REASONS=""
FULL=0
while IFS= read -r f; do
    [ -n "${f}" ] || continue
    a="$(classify "${f}")"
    REASONS="${REASONS}${f}${TAB}${a}
"
    case " ${AREAS} " in *" ${a} "*) ;; *) AREAS="${AREAS} ${a}" ;; esac
    row="$(area_row "${a}")"
    [ -n "${row}" ] || { echo "== ABORT: 区域 '${a}'（${f}）不在映射表 =="; exit 3; }
    s="${row%%|*}"
    r="${row##*|}"
    [ "${s}" = "*" ] && FULL=1
    add_step ${s}
    add_replay ${r}
done < <(changed_files)
add_step ${ADD//,/ }
[ "${FORCE_REPLAY}" -eq 1 ] && REPLAY="sim-st sim-mt script tilemap"
[ "${FORCE_FULL}" -eq 1 ] && FULL=1

echo "== gate l1（基线 ${BASE}，构建 build/mac）=="
echo "-- 改动面 → 规则（$(printf '%s\n' "${REASONS}" | grep -c .) 个文件）--"
for a in ${AREAS}; do
    printf '  %s\n' "${a}"
    printf '%s\n' "${REASONS}" | awk -F'\t' -v a="${a}" '$2 == a { print "      " $1 }'
done
echo "-- 计划 --"
if [ -z "${AREAS}" ]; then
    echo "  工作树相对 ${BASE} 无改动：无可验面（提交后再验用 --base <批次起点>）"
    exit 0
fi
if [ "${AREAS}" = " none" ] && [ "${FULL}" -eq 0 ] && [ -z "${REPLAY}" ] && [ -z "${STEPS}" ]; then
    echo "  改动面全在门禁之外（文档 / 样例工程 / 本地配置）：无需门禁"
    exit 0
fi
if [ "${FULL}" -eq 1 ]; then
    echo "  回归：full（改动面含横切 / 未入表路径，不裁步）"
else
    echo "  回归：quick 九步 + 受影响 $(echo ${STEPS} | wc -w | tr -d ' ') 步"
    [ -z "${STEPS}" ] || echo "        ${STEPS# }"
fi
echo "  金回放：${REPLAY:-不带（未改到确定性核心）}"
if [ "${DRY}" -eq 1 ]; then
    echo "== gate l1 dry-run（未构建未跑）=="
    exit 0
fi

[ "${SKIP_BUILD}" -eq 1 ] || build || exit 1
GATE_T0="$(now_ms)"
rc=0
extra_checks ${AREAS} || rc=1
if [ "${FULL}" -eq 1 ]; then
    tools/editor-regression.sh full
    r=$?
else
    only="$(echo ${QUICK} ${STEPS} | tr ' ' ',')"
    tools/editor-regression.sh --only "${only}"
    r=$?
fi
if [ ${r} -ne 0 ] && [ ${rc} -eq 0 ]; then rc=${r}; fi
if [ -n "${REPLAY}" ]; then
    echo
    tools/replay-golden.sh ${REPLAY}
    r=$?
    if [ ${r} -ne 0 ] && [ ${rc} -eq 0 ]; then rc=${r}; fi
fi
if [ ${rc} -eq 0 ]; then
    total=$(( $(now_ms) - GATE_T0 ))
    echo "== gate l1 PASS（总计 $(fmt_ms "${total}")）=="
else
    echo "== gate l1 FAIL rc=${rc}（逐步明细见上；2 = 回归守卫中止）=="
fi
exit ${rc}
