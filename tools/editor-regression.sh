#!/bin/bash
# Lemon 编辑器自动化回归（Editor-Manual-Test-Guide.md §1）
# 用法：tools/editor-regression.sh [quick|full] [--only <id,id…>] [--list] [build-dir]
#   quick     = ctest + 基础冒烟 + 关闭状态机（约 1 分钟）
#   full      = 缺省；追加 资产链/脚本链/终验/场景 roundtrip
#   --only    = 按步 id 筛选，只跑列出的步（隐含 full 步面；未选步记 skip 不执行）
#               ——分级门禁 tools/gate.sh l1 的执行面。步 id = 显示名首段（" (" 或
#               ": " 之前），--list 可查；依赖夹具随其消费步自动建
#   --list    = 只列步 id 后退出（解析本脚本源码，不起任何进程）
#   build-dir 缺省 build/mac（cmake --preset mac 产物）
#   每步结论行尾带耗时；末尾列总耗时与最慢 15 项，台账追加 build/ci-reports/
#   regress-timing.tsv（gate.sh 的步集按这份分布定）
# 后台跑：编辑器窗口不抢前台焦点（smoke 输入为合成事件注入，不依赖激活；
# 2026-09-24 用户反馈回归运行打断前台工作而加，机制见 Window.cpp LEMON_NO_ACTIVATE）
export LEMON_NO_ACTIVATE=1
# M8 批⑧（2026-10-14）：HiDPI 钉 1×——交互模式默认开 HIGH_PIXEL_DENSITY（4K/Retina
# 交换链取设备分辨率，编辑器字体按密度栅格化）；回归口径必须逐位稳定 = 全步旁路
#（编辑器 smoke 族固定 px 断言/截图判据/金回放读数均在 1× 锚定，机制见 Window.cpp
# LEMON_NO_HIGHDPI 注）
export LEMON_NO_HIGHDPI=1

# --list 不起任何进程：解析须早于残留实例守卫——gate.sh 拿它对账映射表，交互会话在场
# （守卫会中止）时也得能查步 id
LIST_ONLY=0
case " $* " in *" --list "*) LIST_ONLY=1 ;; esac

# 残留实例前置守卫（2026-09-30 批③c-5 事故复盘：前夜泄漏的 headless 实例与
# 回归链争 GPU/窗口资源，帧锚定注入链间歇失败、三轮排障才现形）。分类处置：
# 带 smoke/bench/frames 等 CLI 旗标的 = headless 残留 → 清理后继续；无旗标的 =
# 疑似交互会话 → 中止交人裁决（自动杀交互会话 = 丢用户未存状态）。
stale_pids=""
live_pids=""
# M7a 批④：守卫面扩 lemon-game（独立运行时同争 GPU；交互局同样不自动杀）
for pid in $(pgrep -f 'lemon-editor|lemon-game' 2>/dev/null); do
    cmd="$(ps -p "${pid}" -o command= 2>/dev/null)" || continue
    [ -z "${cmd}" ] && continue
    # review 2026-10-02 #30：可执行名改取 ucomm——此前 "${cmd%% *}" 取首空格前段，
    # build 目录含空格时截成目录名 → 残留实例既不清理也不中止（守卫静默失效，
    # 正是本守卫要防的 GPU 争用场景）。ucomm = 可执行名，与路径空格无关。
    exe="$(basename "$(ps -p "${pid}" -o ucomm= 2>/dev/null)")"
    [ "${exe}" = "lemon-editor" ] || [ "${exe}" = "lemon-game" ] || continue
    case "${cmd}" in
        *--smoke*|*--bench*|*--frames*|*--final*|*--play*|*--scene*|*--save-scene*|*--screenshot*|*--gen-vs-template*|*--gen-td-template*)
            stale_pids="${stale_pids} ${pid}" ;;
        *) live_pids="${live_pids} ${pid}" ;;
    esac
done
if [ -n "${live_pids}" ] && [ "${LIST_ONLY}" -eq 0 ]; then
    echo "== ABORT: lemon-editor 正在运行（疑似交互会话，不自动杀）：${live_pids}"
    echo "       关闭它或手动 kill 后重跑；headless 残留会被本守卫自动清理"
    exit 2
fi
if [ -n "${stale_pids}" ]; then
    echo "-- 清理残留 headless 实例（前次回归泄漏，与本次争 GPU）：${stale_pids}"
    kill ${stale_pids} 2>/dev/null
    sleep 1
    alive=""
    for pid in ${stale_pids}; do
        kill -0 "${pid}" 2>/dev/null && alive="${alive} ${pid}"
    done
    [ -n "${alive}" ] && kill -9 ${alive} 2>/dev/null && sleep 1
fi

# 注：macOS 自带 bash 3.2——所有展开一律 ${BRACED}（变量名后跟全角标点会把
#     高位字节并进名字 → "unbound variable"）。
set -u
cd "$(dirname "${0}")/.."
MODE=full
BUILD=build/mac
ONLY=""      # --only 的步 id 集（逗号分隔原样保留）；空 = 全跑
ONLY_NEXT=0
LIST_ONLY=0
for a in "$@"; do
    case "${a}" in
        quick|full) MODE="${a}" ;;
        --list) LIST_ONLY=1 ;;
        --only) ONLY_NEXT=1 ;;
        *) if [ "${ONLY_NEXT}" -eq 1 ]; then ONLY="${a}"; ONLY_NEXT=0
           else BUILD="${a}"; fi ;;
    esac
done
# --only 跨 quick/full 全步面选步（隐含 full）
if [ -n "${ONLY}" ]; then MODE=full; fi
EDITOR="${BUILD}/Editor/lemon-editor"
SDK="${BUILD}/Scripting/dotnet/TestScript.dll"
TMP="$(mktemp -d /tmp/lemon-regress.XXXXXX)"
trap 'rm -rf "${TMP}"' EXIT
# M7b 批①（ADR-022 D2）：包形态存档 OS 用户目录重定向单源——全程挂到 tmp，
# 防回归污染真机用户目录（~/Library/Application Support\<name>）。只有零参包
# 形态的 lemon-game 消费；--project/编辑器步（dev 形态）不读此 env
export LEMON_USERDATA_DIR="${TMP}/userdata"

pass=0
fail=0
skip=0
TIMES=""    # 耗时台账，每行 <kind<TAB>毫秒<TAB>名>：step = 回归步 / fixture = 夹具段 /
            # sub = ctest 分项（已含在 ctest 步内，不重复计入总耗时）
SKIPPED=""  # --only 未选中的步 id（汇总处一行列出）
STEP_ID=""
STEP_T0=0
FIX_T0=0
TAB="$(printf '\t')"

now_ms() { perl -MTime::HiRes=time -e 'printf "%d\n", time * 1000'; }
fmt_ms() { # 毫秒 → 人读：< 60s 记 12.3s，否则 3m05s
    if [ "${1}" -ge 60000 ]; then
        printf '%dm%02ds' $(( ${1} / 60000 )) $(( ${1} % 60000 / 1000 ))
    else
        awk -v ms="${1}" 'BEGIN { printf "%.1fs", ms / 1000 }'
    fi
}
step_id() { # 显示名 → 步 id：" (" 或 ": " 之前的首段，空格/斜杠 → "-"，小写
            # （--only 与 --list 同用本规则；改显示名首段 = 改步 id，gate.sh 映射表对账会红）
    local id="${1%%(*}"
    id="${id%%:*}"; id="${id% }"
    printf '%s\n' "${id}" | tr ' /' '--' | tr 'A-Z' 'a-z'
}
step_selected() { # step_selected <id>：--only 筛选——无筛选恒真；本步产物被选中步
                  # 依赖的（见 step_depends）亦算选中
    [ -z "${ONLY}" ] && return 0
    local id dep
    for id in ${ONLY//,/ }; do
        [ "${id}" = "${1}" ] && return 0
        for dep in $(step_depends "${id}"); do
            [ "${dep}" = "${1}" ] && return 0
        done
    done
    return 1
}
step_depends() { # step_depends <id>：该步依赖的前置步 id（产物依赖；全跑时次序天然满足）
    case "${1}" in
        scene-rt-reopen) printf 'scene-rt-save\n' ;; # --scene 读 --save-scene 的 rt.scene
    esac
    return 0
}
any_selected() { # 任一步选中即真
    local id
    for id in "$@"; do step_selected "${id}" && return 0; done
    return 1
}
fixture_gate() { # fixture_gate <消费步 id…>：任一消费步选中 = 真（夹具要建）；否则把未选的
                 # 消费步记 skip（它们走不到 step_begin）并返回假。同一夹具的多段守卫
                 # 会重复问到同一步——已在 skip 名单的不重复计
    local id
    if any_selected "$@"; then return 0; fi
    for id in "$@"; do
        case " ${SKIPPED} " in *" ${id} "*) continue ;; esac
        SKIPPED="${SKIPPED} ${id}"; skip=$((skip+1))
    done
    return 1
}
step_begin() { # step_begin <显示名>：未选中 = 记 skip、返回 1（调用处不执行）；
               # 选中 = 记步 id 与起点、返回 0
    STEP_ID="$(step_id "${1}")"
    if ! step_selected "${STEP_ID}"; then
        SKIPPED="${SKIPPED} ${STEP_ID}"; skip=$((skip+1)); return 1
    fi
    STEP_T0="$(now_ms)"
    return 0
}
step_end() { # step_end <OK|FAIL> <printf 格式> [参数…]——原结论行照打（不带换行）、
             # 尾带耗时；计数 + 台账
    local kind="${1}"; shift
    local dt; dt=$(( $(now_ms) - STEP_T0 ))
    TIMES="${TIMES}step	${dt}	${STEP_ID}
"
    printf "$@"
    printf ' (%s)\n' "$(fmt_ms "${dt}")"
    case "${kind}" in OK) pass=$((pass+1)) ;; FAIL) fail=$((fail+1)) ;; esac
    return 0
}
fixture_end() { # fixture_end <名>：夹具段耗时入台账并打一行（不计 pass/fail；起点 FIX_T0）
    local dt; dt=$(( $(now_ms) - FIX_T0 ))
    TIMES="${TIMES}fixture	${dt}	fixture-${1}
"
    printf '  ..   fixture %s (%s)\n' "${1}" "$(fmt_ms "${dt}")"
}
sub_times_ctest() { # ctest 分项耗时（ctest --output-log 自报的每测试秒数）入台账——只读不改判
    local log="${TMP}/ctest.log"
    [ -f "${log}" ] || return 0
    while IFS="${TAB}" read -r kind ms id; do
        TIMES="${TIMES}${kind}	${ms}	${id}
"
    done < <(awk '/Test +#[0-9]+: / && / sec$/ {
                 n = split($0, f, /[ \t]+/)
                 for (i = 1; i < n; i++) if (f[i] ~ /^#[0-9]+:$/) { name = f[i + 1]; break }
                 if (name != "") printf "sub\t%d\tctest:%s (%s)\n", f[n - 1] * 1000, name, f[n - 2]
             }' "${log}")
}
step() { # step <名称> <命令...> — 退出码 0 = PASS
    local name="${1}"; shift
    step_begin "${name}" || return 0
    if "$@" >/dev/null 2>&1; then
        step_end OK '  OK   %s' "${name}"
    else
        step_end FAIL '  FAIL %s' "${name}"
    fi
}
grep_step() { # grep_step <名称> <期望子串> <命令...>
    # 09 §9 门禁分流①（批⑧ 落地）：输出匹配 AND 退出码 0 才 PASS——
    # 关死"打印 => OK 但进程非 0 退出"的假绿口子（smoke 退出码与结论行应同源，
    # 双判让不同步当场现形）
    local name="${1}" want="${2}"; shift 2
    step_begin "${name}" || return 0
    local out rc
    out="$("$@" 2>&1)"; rc=$?
    if [ ${rc} -eq 0 ] && echo "${out}" | grep -q "${want}"; then
        step_end OK '  OK   %s' "${name}"
    else
        step_end FAIL '  FAIL %s (rc=%d want: %s)' "${name}" "${rc}" "${want}"
        echo "${out}" | tail -5 | sed 's/^/       /'
    fi
}
retry_step() { # retry_step <名称> <期望子串> <命令...>——已知注入抖动位两次取优
    # （09 §9 flake 治理；smoke-drag 三跑三态/HEAD 同场再现，M7a §8 登记项收口）
    # 首跑红自动重跑一次：重跑绿 = PASS 标 retry 1（"重跑至全绿放行"口径机器化）；
    # 两次红 = FAIL。判定与 grep_step 同源双判。
    local name="${1}" want="${2}"; shift 2
    step_begin "${name}" || return 0
    local out rc
    out="$("$@" 2>&1)"; rc=$?
    if [ ${rc} -eq 0 ] && echo "${out}" | grep -q "${want}"; then
        step_end OK '  OK   %s' "${name}"; return
    fi
    out="$("$@" 2>&1)"; rc=$?
    if [ ${rc} -eq 0 ] && echo "${out}" | grep -q "${want}"; then
        step_end OK '  OK   %s (retry 1——首跑抖动)' "${name}"; return
    fi
    step_end FAIL '  FAIL %s (rc=%d 两次均红; want: %s)' "${name}" "${rc}" "${want}"
    echo "${out}" | tail -5 | sed 's/^/       /'
}

list_steps() { # 步 id 清单直接解析本脚本源码：取三类 runner 与 step_begin（含 if 形式的
               # 内联步）调用的显示名，过同一 step_id 规则——不执行任何步、不起任何进程。
               # 引号后须是字面显示名（排除 runner 内部的 step_begin "${name}"）
    local line
    while IFS= read -r line; do
        line="${line#*\"}"
        step_id "${line%%\"*}"
    done < <(grep -E '^ *(if )?(step|grep_step|retry_step|step_begin) "[^$]' "${0}")
}

if [ "${LIST_ONLY}" -eq 1 ]; then
    # gate.sh 据此对账它的映射表（失配即红，防显示名首段改了映射静默漏步）
    list_steps
    exit 0
fi
if [ -n "${ONLY}" ]; then
    # --only 的 id 必须个个在册：拼错/过期的 id 若被静默忽略 = 少跑了一步还全绿
    for id in ${ONLY//,/ }; do
        list_steps | grep -qx "${id}" || {
            echo "== ABORT: --only 含未知步 id '${id}'（对照 tools/editor-regression.sh --list）=="
            exit 3
        }
    done
fi

echo "== Lemon editor regression (mode=${MODE}, build=${BUILD}${ONLY:+, only=${ONLY}}) =="

echo "-- ctest --"
step "ctest 4/4 (engine-tests/imgui-isolation/script-tests/pkg-pe-selftest)" \
    ctest --test-dir "${BUILD}" --output-on-failure --output-log "${TMP}/ctest.log"
sub_times_ctest

echo "-- static lint --"
# M8.5 批⑤：手填 GUID 防线（hex→低 32 位换算/硬编码常量只能出现在 SDK 的 GuidLow32）
step "guid-lint (手填 GUID 换算/常量收口防线)" tools/guid-lint.sh

echo "-- editor smoke --"
grep_step "basic smoke (shell/panels/font/ID sweep)" "editor-smoke PASS" \
    "${EDITOR}" --smoke --frames 120
grep_step "smoke-close clean (clean scene exits at once)" "OK" \
    "${EDITOR}" --smoke-close clean --frames 300
grep_step "smoke-close dirty (dirty scene confirm)" "OK" \
    "${EDITOR}" --smoke-close dirty --frames 300
# smoke-drag = 已知注入抖动位（M7a §8 登记：三跑三态、HEAD 基线同场再现，
# 复跑绿是口头先例）——两次取优机器化（09 §9 flake 口径）
retry_step "smoke-drag (viewport gizmo move+rotate+resize+zoom+sling+focus injection)" \
    "smoke-drag: .* => OK" \
    "${EDITOR}" --smoke-drag --frames 90 --no-reopen
# smoke-ui = 注入抖动位（批⑨ 登记首例：回归并发负载下 hier 行点击偶失——独立
# 复跑两连绿、smoke-drag 同族；两次取优机器化 09 §9）
# 2026-11-25：帧预算 160 → 168——L 段 Scene 工具胶囊（点按钮/位置/不穿透）占 f152-159，
# 总裁决后移 f160（A–K 段帧号不动）
retry_step "smoke-ui (real-person session: shortcuts/undo/scrub/save/play/rename/reparent/nav/layout/scene-tool-pill)" \
    "smoke-ui: .* => OK" \
    "${EDITOR}" --project "${TMP}/ui" --smoke-ui --frames 168 --no-reopen
# smoke-assets（ADR-024 批④ + 批⑤）：资源面板 v2 真人操作链——树/前进后退/上级/类型/视图/
# 点选·全选·方向键/搜索/右键菜单/新建文件夹/就地重命名/删除（即时 + 确认）/拖放移动，
# 外加停靠分隔条四拖（三档密度）；f312 起接文件对话框 v2 段（Esc 取消 / Enter 确认 /
# 类型下拉 / 收藏与最近持久化 / 覆盖确认真写盘 + 视图·排序·筛选·隐藏文件·新建文件夹·
# 路径栏·多选；裁决行 "smoke-assets picker: N/N => OK"，任一项红 = 退出码 1）。
# 注入抖动位同 smoke-ui（两次取优）。截帧：LEMON_SMOKE_ASSETS_SHOT_DIR=<dir> 时落 PNG
#（观察项，不进裁决）。冒烟族的编辑器设置改道临时文件（不读写用户真设置）
retry_step "smoke-assets (asset panel v2: tree/nav/type/view/select/keys/search/menus/new-folder/rename/delete/dnd-move + dock tiers; file dialog v2: esc/enter/type-filter/favorites+recent/overwrite/views/filter/hidden/new-folder/path-bar/multi)" \
    "smoke-assets: .* => OK" \
    "${EDITOR}" --project "${TMP}/assets" --smoke-assets --frames 660 --no-reopen
# review 2026-11-02 F12：HiDPI 密度路径防回归——全步钉 1× 旁路了批⑧（2026-10-14）
# 双修复的整条路径（恢复修复前代码回归仍全绿，只有 4K/Retina 真人可察）；本步
# 单独放开 HIGH_PIXEL_DENSITY：交换链像素 = 逻辑×密度 + 设计行高（M15 批③ 按字体度量）两断言
#（1× 显示器上退化恒真——防线密度随显示器走，4K/Retina 本机回归即拦住两类回退）。
# 批⑮ #41：原 ( unset … ) 子 shell 把 pass/fail 计数与退出码全丢在子 shell 里
#（bash 子 shell 自增不传播）——该步 FAIL 时脚本仍 exit 0、汇总不含它 =「FAIL
# 但门禁绿」；去掉子 shell、env -u 套在编辑器命令上（grep_step 须留在母 shell
# 计数），同层执行计数照常累计（汇总含本步 = 全绿 29/29）
grep_step "hidpi smoke (pixel=logic×density + design line-height font; b8 regression guard)" \
    "smoke-hidpi.*=> PASS" \
    env -u LEMON_NO_HIGHDPI "${EDITOR}" --smoke-hidpi --frames 60
# M15 批⑭：首选项模态 + 全局缩放（1.25 档启动生效；设置档显式注入临时文件——
# 冒烟改道让位于 LEMON_EDITOR_SETTINGS_PATH，仍不读写用户真设置）
printf '%s' '{"version":2,"appearance":{"fontPath":"","uiScale":1.25}}' \
    > "${TMP}/prefs-1.25.json"
grep_step "prefs smoke (File > Preferences modal + uiScale 1.25 startup; M15-b14)" \
    "smoke-prefs.*=> PASS" \
    env LEMON_EDITOR_SETTINGS_PATH="${TMP}/prefs-1.25.json" \
    "${EDITOR}" --smoke-prefs --frames 20

if [ "${MODE}" = "full" ]; then
    grep_step "asset-chain smoke (import/hot-replace/thumbnail)" "editor-smoke PASS" \
        "${EDITOR}" --project "${TMP}/assets" --smoke --frames 240
    # M15 批⑬（批⑫ §4 移交）：en 态全 UI 链——层级 / 检查器 / 控制台 / 资源 / 视口 /
    # 动画 / 构建面板的英文文案 + 钩子矩形不超窗（hooks=1）。独立夹具目录，不依赖
    # zh 态步的写入状态；注入抖动位同 smoke-ui（retry 两次取优，09 §9 口径）。
    retry_step "smoke-ui en (full UI chain in English: hierarchy/inspector/console/assets/viewport; hooks no-overflow; M15-b13)" \
        "smoke-ui: .* => OK" \
        "${EDITOR}" --project "${TMP}/ui-en" --smoke-ui --smoke-lang en --frames 168 --no-reopen
    # smoke-anim = 注入抖动位（2026-10-08 批⑥b 回归类现：sheet 全选帧锚定注入
    # 边沿偶失，独立复跑两连绿、与本批改动正交定性非回归）——两次取优机器化
    # （09 §9 flake 口径，smoke-drag 同款）
    # 帧预算 120 → 132（2026-10-12 修复回归位：f119-122 移除后同名重建接回链）
    retry_step "anim-chain smoke (grid slice + clip + animator frame mapping; M5-b3)" \
        "smoke-anim: .* => OK" \
        "${EDITOR}" --project "${TMP}/anim" --smoke-anim --frames 141 --no-reopen
    # M7c 收官批：en 态宽度锚——smoke 族语言已默认钉 zh-CN（AnySmokeMode，
    # 回归不依赖本机 editor-settings），en 态由本步独立行走：选帧对话框底行
    # 「替换为」越窗修复（提示按剩余宽省略截断）的回归锚 = f80 row 锁；
    # 夹具自播种独立目录，不依赖 zh 态步的写入状态（批④ §4 登记项收口）
    retry_step "anim-chain smoke en (i18n bottom-row width anchor; M7c close)" \
        "smoke-anim: .* => OK" \
        "${EDITOR}" --project "${TMP}/anim-en" --smoke-anim --smoke-lang en --frames 141 --no-reopen
    grep_step "template-chain smoke (wizard copy + build + play menu/run/cards/death/revive/results/restart/pause/settings/tomenu; M5-b4+M6b-b3d2)" \
        "smoke-template: .* => OK" \
        "${EDITOR}" --smoke-template --frames 3400 --no-reopen
    # M7a 批④：独立运行时全链（lemon-game 直渲染 swapchain：entry dll 解析/
    # AssetIndex/四缓存/存档装载/UI 点击进局/prefab 运行时 spawn/渲染提取/
    # 存档回写）。夹具 = vs-survivor 模板拷贝 + 脚本侧 dotnet build（"构建归
    # 编辑器/packager，lemon-game 只消费"口径在回归里由脚本代行）
    GAME="${BUILD}/Engine/Entry/lemon-game"
    # --only：夹具（模板拷贝 + 脚本编译）只在其消费步被选中时才建——消费步 = 下列四步
    # + 全部 pkg-* 步（出包复用同一夹具）；无筛选时 fixture_gate 恒真 = 行为不变
    if ! fixture_gate game-smoke scene-smoke light-smoke fx-smoke viewport-smoke \
            pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template; then
        : # 消费步全未选：夹具不建
    elif [ -x "${GAME}" ]; then
        FIX_T0="$(now_ms)"
        cp -R Templates/vs-survivor "${TMP}/game"
        if dotnet build "${TMP}/game/Assets/Scripts/Game.csproj" -c Release \
                -o "${TMP}/game/.lemon/bin" >/dev/null 2>&1; then
            fixture_end game
            grep_step "game-smoke (lemon-game standalone runtime: four caches + ui-click-to-run + prefab spawn + direct render + saves; M7a-b4)" \
                "game-smoke: .* => OK" \
                "${GAME}" --project "${TMP}/game" --frames 900 --smoke
            # M7c 批⑥b：换场编排单跳（引擎直调 Request → Essential #18 执行 → 七面
            # 断言：旧组归零/DDOL 幸存句柄不变/新组打标/零孤组/UI origin=Scene 卸载+
            # 新声明 Show/Audio.Paused 强制清/Fx 整场清/档案 isLoaded 翻转）
            grep_step "scene-smoke (engine scene-switch orchestration: group sweep + ddol survivor + stamp + ui origin unload + audio unpaused + fx clear; M7c-b6b)" \
                "scene-smoke: .* => OK" \
                "${GAME}" --project "${TMP}/game" --frames 240 --smoke-scene
            # M8 批③：游戏壳光贴图竖切（三段式 sceneRT→lightRT→composite 直写交换链 +
            # 蒙版光斑/blob 椭圆暗斑 lightRT 断言 + 三档 lightRT 尺寸 + QualityManager
            # 游戏壳 + fps≥60 门禁 = "干净包开灯场景跑满 60fps 零 C++"出口判据）
            grep_step "light-smoke (lemon-game lightmap 3-stage: SpriteMask spot + blob ellipse + quality tiers + fps>=60; M8-b3)" \
                "light-smoke: .* => OK" \
                "${GAME}" --project "${TMP}/game" --frames 240 --smoke-light
            # M8 批④：游戏壳后处理链（FX 链→交换链重构：bloom 分离差分/tone 全帧差/
            # 冲击波位移+寿终 + 关链帧逐位同（与编辑器同款口径）+ fps≥60 门禁）
            grep_step "fx-smoke (lemon-game postfx chain: bloom/tone/shockwave + chain-off bit-identical + fps>=60; M8-b4)" \
                "fx-smoke: .* => OK" \
                "${GAME}" --project "${TMP}/game" --frames 240 --smoke-fx
            # M13 批①：视口/letterbox 运行时（设计 960×720 keep × 窗口 1280×720——
            # 左右黑边纯黑 + 中心红块（矩形内渲场景）+ 设计右缘白条（相机比探针））
            grep_step "viewport-smoke (lemon-game design-resolution letterbox: black bars + center scene + design-edge probe; M13-b1)" \
                "viewport-smoke: .* => OK" \
                "${GAME}" --project "${TMP}/game" --frames 120 --smoke-viewport
        else
            echo "  FAIL game-smoke (夹具 Assets/Scripts 编译失败：dotnet build ${TMP}/game)"
            fail=$((fail+1))
        fi
    else
        echo "  SKIP game-smoke (missing ${GAME})"
    fi
    # M8.5 批⑥：TD 作者路径样例端到端（出口验收载体）——塔属性 = prefab + 脚本字段：
    # 样例拷进 tempdir（不在仓库里留 .lemon/bin）→ dotnet build 脚本 → lemon-game 跑
    # 入口场景 → 脚本 Start 打印的字段值必须等于 .scene 里 scripts[].fields 的值
    #（"档 → attach_ex → 脚本读到配置"全链；改回代码默认值/丢 fields 都会红）。
    if ! fixture_gate td-author-path-smoke; then
        : # --only 未选：夹具不建
    elif [ -x "${GAME}" ] && [ -f demo/td-author-path/Assets/Scripts/Game.csproj ]; then
        FIX_T0="$(now_ms)"
        cp -R demo/td-author-path "${TMP}/td"
        rm -rf "${TMP}/td/.lemon" # 不带开发机缓存（manifest 可能引已删夹具）
        if dotnet build "${TMP}/td/Assets/Scripts/Game.csproj" -v q --nologo \
                -o "${TMP}/td/.lemon/bin" >/dev/null 2>&1; then
            fixture_end td-author
            grep_step "td-author-path smoke (prefab + scripts[].fields -> Play: tower fields from .scene; M8.5-b6)" \
                "\[tower\] ready label=塔A range=320 dmg=25 interval=0.6 target=Closest" \
                "${GAME}" --project "${TMP}/td" --frames 60
        else
            echo "  FAIL td-author-path (样例脚本编译失败：dotnet build ${TMP}/td)"
            fail=$((fail+1))
        fi
    else
        echo "  SKIP td-author-path (missing ${GAME} 或样例)"
    fi
    # M7a 批⑤：出包链（lemon-packager 目录拷贝式：dylib 闭包 @rpath 重锚 + rpath
    # 卫生 + MoltenVK ICD 自举 + self-contained runtime + 预烤音频 + manifest.pkg.json
    # + 自检闭环/清单对账；包体**零参** --smoke = data/ 缺省路径端到端——"解包即跑"
    # 的机器面）。夹具复用上方 game-smoke 的 ${TMP}/game;fps ≥ 60 = 08 M7a 判据。
    PKGR="${BUILD}/Tools/packager/lemon-packager"
    if ! fixture_gate pkg-smoke pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template; then
        : # --only 未选到任何 pkg-* 步：不出包
    elif [ -x "${PKGR}" ] && [ -d "${TMP}/game" ]; then
        FIX_T0="$(now_ms)"
        if "${PKGR}" --project "${TMP}/game" --runtime "${BUILD}" \
                --out "${TMP}/pkg" --force --zip --app >"${TMP}/pkg-build.log" 2>&1 &&
           grep -q "pkg-selfcheck: .* => OK" "${TMP}/pkg-build.log"; then
            fixture_end pkg
            pkg_smoke_run() {
                local out
                out="$("${TMP}/pkg/lemon-game" --smoke --frames 900 2>&1)" || return 1
                echo "${out}" | grep -q "game-smoke: .* => OK" || return 1
                echo "${out}" | grep -q "atlas=[1-9]" || return 1
                echo "${out}" | grep -o "fps=[0-9.]*" | head -1 | awk -F= '{ exit !($2+0 >= 60) }'
            }
            step "pkg-smoke (packager clean-dir bundle: closure+sc-runtime+baked-audio+LAT1-atlas sprites, zero-arg run fps>=60; M7a-b5+b6)" \
                pkg_smoke_run
        else
            echo "  FAIL pkg-smoke (出包/自检失败，日志 ${TMP}/pkg-build.log)"
            tail -5 "${TMP}/pkg-build.log" 2>/dev/null | sed 's/^/       /'
            fail=$((fail+1))
        fi
    else
        echo "  SKIP pkg-smoke (missing ${PKGR} 或夹具 ${TMP}/game)"
    fi
    # M7b 批①（ADR-022 D2）：包形态存档 OS 用户目录迁移锚——① 零参启动（判定 =
    # --project 缺省 ∧ exe 旁 data/project.lemon）跑包 → RESULT OK ∧ 重定向目录
    # <env>/<name>/saves/ 有 .sav 落盘（name 从夹具 project.lemon 解析）∧ 安装
    # 目录 data/.lemon/saves 零写入（便携旧位不动）；② cwd 误触阴例：build 树
    # lemon-game（exe 旁无 data/）在"cwd 摆好完整项目陷阱"下零参启动 → 红字
    # 退出（rc≠0）∧ 重定向目录零写入（判定只看 exe 布局的机器证）
    if ! fixture_gate pkg-saves pkg-cwdtrap pkg-corrupt pkg-zip pkg-app nsi-template; then
        : # --only 未选到本块任何步
    elif [ -x "${GAME}" ] && [ -d "${TMP}/pkg" ]; then
        pkg_saves_run() {
            local out rc name
            name="$(sed -n 's/.*"name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' \
                "${TMP}/game/project.lemon" | head -1)"
            [ -n "${name}" ] || return 1
            out="$("${TMP}/pkg/lemon-game" --smoke --frames 900 2>&1)"; rc=$?
            [ ${rc} -eq 0 ] || return 1
            echo "${out}" | grep -q "game-smoke: .* => OK" || return 1
            echo "${out}" | grep -q "包形态存档 → " || return 1
            ls "${TMP}/userdata/${name}/saves/"*.sav >/dev/null 2>&1 || return 1
            [ ! -e "${TMP}/pkg/data/.lemon/saves" ] || return 1
            return 0
        }
        step "pkg-saves (package-form saves -> OS user dir; install dir untouched; M7b-b1)" \
            pkg_saves_run
        pkg_cwdtrap_run() {
            local out rc game_abs
            # GAME 可能相对（缺省 build/mac——脚本根相对），cd 进陷阱目录前先锚绝对
            case "${GAME}" in
                /*) game_abs="${GAME}" ;;
                *) game_abs="${PWD}/${GAME}" ;;
            esac
            mkdir -p "${TMP}/cwdtrap/data"
            cp -R "${TMP}/game/." "${TMP}/cwdtrap/data/" || return 1
            out="$(cd "${TMP}/cwdtrap" && \
                env LEMON_USERDATA_DIR="${TMP}/userdata-neg" \
                "${game_abs}" --frames 30 2>&1)"; rc=$?
            [ ${rc} -ne 0 ] || return 1                # 红字退出（exe 旁无 data/）
            [ ! -e "${TMP}/userdata-neg" ] || return 1 # 且零 OS 目录写入
            return 0
        }
        step "pkg-cwdtrap (cwd data/ trap ignored: exe-side judgment only; M7b-b1)" \
            pkg_cwdtrap_run
        # M7b 批②（ADR-022 D5）：包完整性校验阴例——清单内文件（LAT1 图集）等长
        # 翻转 1 字节 → 零参启动必须拒启（rc≠0）∧ 红字列坏文件（哈希不符）∧ 汇总
        # 锚。原字节备份/还原：不污染包体（块外零 ${TMP}/pkg 消费 + 复跑安全双保险）。
        # 等长翻转走"哈希不符"面——长度面/缺项面单测钉板，不在回归重复
        pkg_corrupt_run() {
            local out rc victim orig flip
            victim="${TMP}/pkg/data/.lemon/baked/atlas/atlas.baked"
            [ -f "${victim}" ] || return 1
            orig="$(dd if="${victim}" bs=1 skip=64 count=1 2>/dev/null | od -An -tx1 | tr -d ' \n')"
            [ -n "${orig}" ] || return 1
            flip="00"; [ "${orig}" = "00" ] && flip="ff"
            printf "\\x${flip}" | dd of="${victim}" bs=1 seek=64 conv=notrunc 2>/dev/null
            out="$("${TMP}/pkg/lemon-game" --smoke --frames 60 2>&1)"; rc=$?
            printf "\\x${orig}" | dd of="${victim}" bs=1 seek=64 conv=notrunc 2>/dev/null
            [ ${rc} -ne 0 ] || return 1              # 拒启（rc=1）
            echo "${out}" | grep -q "包完整性校验失败" || return 1 # 汇总红字锚
            echo "${out}" | grep -q "哈希不符" || return 1        # 坏文件行锚
            return 0
        }
        step "pkg-corrupt (flipped byte in packaged file -> refuse-to-start red anchor; M7b-b2)" \
            pkg_corrupt_run
        # M7b 批③（ADR-022 D4-A）：zip 分发形态端到端——出包期产物 ${TMP}/pkg.zip
        # （构建已带 --zip；zip 失败 = 出包失败在 pkg-smoke 构建位即红）解压到净
        # 目录 → 零参 --smoke 跑通（顶层单目录 pkg/ + LAT1 链从解压副本装载）。
        # 不钉 fps 门：分发容器不改性能面（pkg-smoke 已钉 ≥60），本步钉结构面
        # （exec 位随 zip 外部属性还原 + ad-hoc 签名在 Mach-O 字节内容器不扰的
        # 机器证——"解压即跑"）
        pkg_zip_run() {
            local out rc
            [ -f "${TMP}/pkg.zip" ] || return 1
            rm -rf "${TMP}/pkgx"
            unzip -q "${TMP}/pkg.zip" -d "${TMP}/pkgx" || return 1
            [ -x "${TMP}/pkgx/pkg/lemon-game" ] || return 1
            out="$("${TMP}/pkgx/pkg/lemon-game" --smoke --frames 900 2>&1)"; rc=$?
            [ ${rc} -eq 0 ] || return 1
            echo "${out}" | grep -q "game-smoke: .* => OK" || return 1
            echo "${out}" | grep -q "atlas=[1-9]" || return 1
            return 0
        }
        step "pkg-zip (zip dist bundle: unzip -> zero-arg run OK; engine read-side unchanged; M7b-b3)" \
            pkg_zip_run
        # M7b 批④（ADR-022 D6）：mac .app bundle 分发形态端到端——出包期产物
        # ${TMP}/<净名>.app（构建已带 --app；失败 = 出包失败在 pkg-smoke 构建位即红）
        # 结构三件（Info.plist/MacOS exe/Frameworks）+ plutil -lint + exe 签名裸验
        # （**bundle 外拷出验**：codesign --verify 对带 Info.plist 的 bundle 内路径
        # 强制走封印校验——内签名形态（批④ 实抓修订：MacOS 内 data/ 树与 seal 不
        # 兼容）必须脱离 bundle 上下文验）+ .app 内 exe 零参 --smoke 跑通（exe 旁
        # data/ 判定 → OS 存档 → ICD → CoreCLR → LAT1 全链双击面机器证）。不钉
        # fps 门（容器步钉结构面，pkg-zip 同款口径）。净名 = 夹具名（vs-survivor
        # ASCII 恒等——SanitizeName 对非 ASCII 名会折叠，模板夹具名变更时同步）
        pkg_app_run() {
            local name out rc
            name="$(sed -n 's/.*"name"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' \
                "${TMP}/game/project.lemon" | head -1)"
            [ -n "${name}" ] || return 1
            [ -f "${TMP}/${name}.app/Contents/Info.plist" ] || return 1
            [ -x "${TMP}/${name}.app/Contents/MacOS/lemon-game" ] || return 1
            [ -n "$(ls "${TMP}/${name}.app/Contents/Frameworks/" 2>/dev/null)" ] || return 1
            plutil -lint "${TMP}/${name}.app/Contents/Info.plist" >/dev/null || return 1
            cp "${TMP}/${name}.app/Contents/MacOS/lemon-game" "${TMP}/app-exe-bare" || return 1
            codesign --verify "${TMP}/app-exe-bare" || return 1
            rm -f "${TMP}/app-exe-bare"
            out="$("${TMP}/${name}.app/Contents/MacOS/lemon-game" --smoke --frames 900 2>&1)"; rc=$?
            [ ${rc} -eq 0 ] || return 1
            echo "${out}" | grep -q "game-smoke: .* => OK" || return 1
            echo "${out}" | grep -q "atlas=[1-9]" || return 1
            return 0
        }
        step "pkg-app (mac .app bundle: structure+lint+sig bare-verify+in-app zero-arg smoke OK; M7b-b4)" \
            pkg_app_run
        # M7b 批④（ADR-022 D6）：NSIS 模板生成 + makensis 编译机器证（mac 侧）——
        # stub win 包树（真 data/ 树 + MZ 头假 lemon-game.exe + 假 runtime 一件）→
        # packager --nsi 独立模式 → .nsi 生成 + makensis 编译出真 Win 安装器 .exe
        # （'MZ' 头）。VM 实装面（安装/卸载/开始菜单）= 批⑤；makensis 缺席 = SKIP
        # （工具面缺席非代码回归——与 PKGR 缺席 SKIP 同先例；在场但失败 = 红响亮）
        if ! step_selected nsi-template; then
            : # --only 未选
        elif command -v makensis >/dev/null 2>&1; then
            pkg_nsi_run() {
                local out rc
                rm -rf "${TMP}/nsistub" "${TMP}/nsistub.nsi" "${TMP}/nsistub-setup.exe"
                mkdir -p "${TMP}/nsistub/runtime"
                cp -R "${TMP}/pkg/data" "${TMP}/nsistub/data" || return 1
                printf 'MZ' > "${TMP}/nsistub/lemon-game.exe"
                printf 'test' > "${TMP}/nsistub/runtime/Lemon.Entry.dll"
                out="$("${PKGR}" --nsi "${TMP}/nsistub" 2>&1)"; rc=$?
                [ ${rc} -eq 0 ] || { echo "${out}" | tail -5 | sed 's/^/       /'; return 1; }
                echo "${out}" | grep -q "nsi: .* => OK" || return 1
                [ -f "${TMP}/nsistub.nsi" ] || return 1
                [ "$(head -c 2 "${TMP}/nsistub-setup.exe" 2>/dev/null)" = "MZ" ] || return 1
                return 0
            }
            step "nsi-template (NSIS template gen + makensis compile -> real Win installer; M7b-b4)" \
                pkg_nsi_run
        else
            echo "  SKIP nsi-template (makensis 缺席——brew install makensis 后重跑)"
        fi
    else
        echo "  SKIP pkg-saves (missing ${GAME} 或 ${TMP}/pkg)"
    fi
    # M7b 段后支持批 S2 批①：VM 农场编排链入场检查（tools/package-win.sh
    # --dry-run = 前置探测 + 计划行，不 tar、不动 VM 快照）。prlctl 缺席 = SKIP
    # 工具面先例（makensis 同款）；VM 缺席不红——dry-run 口径 = 脚本功能可用性
    # （探测行 + RESULT 单一结论行双判），环境完备性是事实报告非门禁；工程坏 = 红响亮
    if command -v prlctl >/dev/null 2>&1; then
        grep_step "package-win-dry (VM farm orchestrator probe+plan; M7b-s2-b1)" \
            "RESULT package-win(dry-run): .* => OK" \
            tools/package-win.sh --project demo/svr-test --dry-run
        # S2 批②：打包面板冒烟（开面板 + dry-run 同链自证 + RESULT 行裁决）——
        # 同 prlctl 门（VM 农场链面探测缺席 = SKIP 响亮；在场则脚本秒级跑完）
        grep_step "package-panel (editor package panel dry-run chain; M7b-s2-b2)" \
            "package-smoke: .* => OK" \
            "${EDITOR}" --project demo/svr-test --smoke-package --frames 420 --no-reopen
        # M15 批⑬（批⑫ §4 移交）：en 态构建面板——状态条 / 前置检查 chips / 日志区
        # 英文不越窗；dry-run 链与 zh 态同源，仅语言覆写。
        grep_step "package-panel en (editor package panel dry-run chain in English; M15-b13)" \
            "package-smoke: .* => OK" \
            "${EDITOR}" --project demo/svr-test --smoke-package --smoke-lang en --frames 420 --no-reopen
    else
        echo "  SKIP package-win-dry (prlctl 缺席——Parallels CLI 不在场，VM 链检查跳过)"
    fi
    grep_step "guid-chain smoke (insert+rename+manifest-wipe -> reopen per-entity resolve; M6a-b0)" \
        "smoke-guid: .* => OK" \
        "${EDITOR}" --smoke-guid --no-reopen
    # M6c 批③：音频全链（夹具自播种 wav → 导入/meta/后台烤/Peek/试听 +
    # AudioSource playOnStart 逻辑声部断言）。LEMON_AUDIO=off 强制静音 = 无头
    # 确定性口径（"off 无头环境同绿"判据的机器面；设备路径 = 真人/svr-test 验）
    grep_step "audio-chain smoke (seeded wav import/bake/preview + playOnStart voices; LEMON_AUDIO=off; M6c-b3)" \
        "smoke-audio.*OK" \
        env LEMON_AUDIO=off "${EDITOR}" --project "${TMP}/audio" --smoke-audio --no-reopen
    if [ -f "${SDK}" ]; then
        grep_step "uirml-chain smoke (RmlUi C# API: ops/clone/click-events/contract + font/asset/hot-reload + uidoc dual-channel/stale/layer/watcher-evict + zombie-render triple-form + reconcile + entity-delete evict3; M6b-b3d)" \
            "smoke-uirml: .* => OK" \
            "${EDITOR}" --script "${SDK}" --smoke-uirml --frames 470 --validate --no-reopen
    else
        echo "  SKIP uirml-chain (missing ${SDK})"
    fi
    # 形态 D 画面防线（2026-09-29）：无脚本模式——第四局（声明实体已删）gameRT
    # 像素断言；脚本模式 C# 帧 1 合法拉回，pix 位不裁决
    grep_step "uirml-noscript smoke (entity-delete evict3 pixel guard; M6b-b3d)" \
        "smoke-uirml: .* => OK" \
        "${EDITOR}" --smoke-uirml --frames 470 --validate --no-reopen
    # M10 批②（ADR-023 D2/D3/D4）：绑定引擎面冒烟——内存夹具（绑定声明 +
    # ui-template 反例 + 重复 key 反例）→ C++ 直驱 ApplyOps → DOM 探针断言
    # （建表目标数/施加/未命中恰 3/#H3 摘除/克隆 inert/热重载重建/装载卸载事件）。
    # 无 Play 无像素——DOM 探针即断言源；C# 注册表面（去重/park/resume）=
    # script-tests TestUiBind 捕获钩子全链（两层拼合 = 批② 全链机器证）
    grep_step "uibind smoke (binding engine-side: build/apply/miss3/H3-invalidate/clone-inert/reload-rebuild/load-unload-events; M10-b2)" \
        "smoke-uibind: .* => OK" \
        "${EDITOR}" --smoke-uibind --frames 12 --no-reopen
    if [ -f "${SDK}" ]; then
        # 批⑮ 顺手收（批⑭ 候选登记）：overlay-visible 采样帧与 smoke-drag/ui 同
        # 抖动谱系（M8.5 批⑭ 门禁实报：GPU 争用下 grid/sel/handle 三计数归 0），
        # 两次取优机器化（09 §9 flake 口径）
        retry_step "script-chain smoke (CoreCLR/spawn/play byte-exact/--validate)" "editor-smoke PASS" \
            "${EDITOR}" --project "${TMP}/script" --script "${SDK}" --smoke --play --frames 240 --validate
    else
        echo "  SKIP script-chain (missing ${SDK})"
    fi
    grep_step "final acceptance (wizard/judgement/fps/hot-reload/statebag/autosave/cold)" "editor-smoke PASS" \
        "${EDITOR}" --final --smoke --project "${TMP}/final" --frames 620
    # 步 id 取显示名首段（scene-rt-save / scene-rt-reopen）——reopen 读 save 的产物，
    # --only 单选 reopen 时由 step_depends 回拉 save
    step "scene-rt save: --save-scene -> rt.scene" \
        "${EDITOR}" --smoke --frames 60 --save-scene "${TMP}/rt.scene"
    grep_step "scene-rt reopen: --scene rt.scene" "editor-smoke PASS" \
        "${EDITOR}" --smoke --frames 60 --scene "${TMP}/rt.scene"
    # M8 批②：光贴图冒烟（三段式开灯帧 + 关灯帧逐位同 + SceneView gizmo + 三档
    # lightRT 尺寸；--validate = Vulkan 改动纪律）。选择注入为程序化（非事件注入
    # 抖动族），grep_step 单跑双判。
    grep_step "smoke-light (lightmap 3-stage + lights-off bit-identical + gizmo + tier sizes; M8-b2)" \
        "smoke-light.* => PASS" \
        "${EDITOR}" --smoke-light --frames 240 --validate --no-reopen
    # M8 批④：编辑器后处理链（GameView gameRT 终点照旧、合成终点前移 fxSceneRT：
    # bloom 分离差分/tone 全帧差/冲击波位移+寿终 + chainPasses==5 + 关链帧逐位同）
    grep_step "smoke-fx (editor postfx chain: bloom/tone/shockwave + chain-off bit-identical + tier switch; M8-b4)" \
        "smoke-fx.* => PASS" \
        "${EDITOR}" --smoke-fx --frames 240 --validate --no-reopen
    # M9 批② 立；M12 批④ 升 v3 三层（Ground/Decor/Top）——scene 真装载 → 逐层 chunk
    # 烘焙 → Edit gameRT 与 Play gameRT 逐位同（同一提取路径机器证）+ 地/装饰/顶层/
    # 墙/标记五像素（逐层 order 叠放 + 实体上层）+ 合并碰撞（非碰撞层 solid 瓦不挡）+
    # 流场重建门控（改非碰撞层不重建 / 改碰撞层重建）+ ExitPlay 复原逐位同；--validate
    grep_step "smoke-tilemap (tilemap 4-layer stack (3 tile layers + terrain) + blocked hand cell: edit-vs-play bit-identical + ground/decor/top/wall/marker pixels + merged collision + nav rebuild gate + exit restore + terrain derive/half-cell pixels + blocked nav sync; M12-b4 + M14-b2)" \
        "smoke-tilemap: .* => PASS" \
        "${EDITOR}" --project "${TMP}/tilemap" --smoke-tilemap --frames 240 --validate --no-reopen
    # M12 批②：按 Y 排序（ADR-026 D3 / G5 夹具。夹具项目空目录自播种：player/mob 两图集页
    # → 跨页前后关系随 Y 翻转像素断言 + 翻回 / Play 首帧逐位同 + 检查器「按 Y 排序」
    # 勾选行注入（bit3 置位 + 图层顺序灰显）+ Undo 复原逐位同 + 同 Y 密集场并列同序）；
    # --validate
    grep_step "smoke-ysort (sprite y-sort: cross-atlas front/back flips with Y + edit-vs-play bit-identical + inspector checkbox injection + undo restore + same-Y dense crowd stable; M12-b2)" \
        "smoke-ysort: .* => PASS" \
        "${EDITOR}" --project "${TMP}/ysort" --smoke-ysort --frames 220 --validate --no-reopen
    # M13 批②：编辑器设计分辨率消费面（夹具项目空目录自播种 viewport=960×720 keep →
    # Aspect 默认 Project / GameView 画布比 4:3 / GameCam 半高 = 设计高/2/zoom /
    # gameUi dp 参考高 / SceneView 参考半高 五项探针；Scene|Game 标签页逐帧切换保证两块
    # 视口都真实 OnGui；纯状态探针无 GPU 捕获）
    grep_step "smoke-viewport-editor (editor design-resolution: gameview project aspect + 4:3 canvas + gamecam half + gameui dp + sceneview ref half; M13-b2)" \
        "smoke-viewport-editor: .* => PASS" \
        "${EDITOR}" --project "${TMP}/viewport-editor" --smoke-viewport --frames 60 --no-reopen
    # M9 批④：编辑器瓦片链（TilePalette 新建图 + 五工具真实输入注入 + Undo/Redo/
    # 存读场景串逐字节 + Edit vs Play gameRT 逐位同 + tileset.solid 翻转 walkable）
    # M9 S2 扩段：瓦片类型管理 UI（添加 append-only + 组编辑 + 换贴 + 新瓦碰撞翻转）
    grep_step "smoke-tile (editor tile palette: brush/rect/flood/pick/erase input injection + undo/redo/save-reopen byte-exact + edit-vs-play bit-identical + solid toggle + add-tile/group/sprite UI + layer UI: create/drag-cross-separator/duplicate/delete/lock/cross-layer pick/out-of-domain/play-readonly/no-map-hidden + sheet tileset create/recognize/palette-grid/pick-cell/slice-resolve/tileset-undo-redo; M9-b4+S2+M12-b5+M14-b1)" \
        "smoke-tile: .* => PASS" \
        "${EDITOR}" --project "${TMP}/tile" --smoke-tile --frames 220 --validate --no-reopen
    # M10 批③：UiKit 零手写冒烟（向导 blank+UiKit 勾选 → 标准管线 → Play → 菜单/
    # 暂停/HUD 闭环 + 绑定稳态零 op + kit 资产直驱——ADR-023 D7 出口判据机器面）
    grep_step "smoke-uikit (wizard blank+uikit zero-handwrite: menu/pause/hud loop + steady bind zero-op + kit assets direct-drive; M10-b3)" \
        "smoke-uikit: .* => OK" \
        "${EDITOR}" --smoke-uikit --frames 600 --no-reopen
    # M10 批①（ADR-023 D5）：非 Play Ui 实时预览——uirml 夹具复用 → 预览截帧（正向像素闸）
    # → 改盘热重载二次截帧 diff（正向双闸）→ 非 Play 点击事件队列 → Play 往返（T3 逐位同 +
    # ExitPlay 逐字节 + Edit 装载保持）→ 归位恢复帧逐位同。--validate = 渲染分支改动纪律
    grep_step "smoke-uipreview (non-Play ui preview: load->frame->hot-reload pixel-diff->click event queue->play roundtrip T3 bit-identical + exit byte-exact; M10-b1)" \
        "smoke-uipreview: .* => OK" \
        "${EDITOR}" --smoke-uipreview --frames 150 --validate --no-reopen
    # M10 批④（ADR-023 D6）：本地化引擎面冒烟——locale 表直喂（列契约三档）+
    # {{tr:}} 装载期替换 + SetLocale op 全文档重灌**正向断言**（DOM 文本确实变了）
    # + 缺 key 回退原文 warn 恰一次 + 同值去重/未知语言保持 + zh 闭环
    grep_step "smoke-uiloc (ui localization: table-contract/tr-replace/setlocale-reload-positive/missing-key-fallback-once/dedup/zero-table; M10-b4)" \
        "smoke-uiloc: .* => OK" \
        "${EDITOR}" --smoke-uiloc --frames 12 --no-reopen
    # M9 批⑦ ⑦a：TD 模板重生成逐字节同源（生成器 = 真源，产物 Templates/ 入库；
    # 生成器无 RNG/时间戳/绝对路径，diff -r 全等即证「改产物不改生成器」会被抓）
    if step_begin "td-template regen"; then
        td_gen="${TMP}/td-gen"
        td_gen_out="$("${EDITOR}" --gen-td-template "${td_gen}" 2>&1)"; td_gen_rc=$?
        if [ ${td_gen_rc} -eq 0 ] && echo "${td_gen_out}" | grep -q '\[gen-td-template\] OK' && \
           diff -r -q Templates/tower-defense "${td_gen}" >/dev/null 2>&1; then
            step_end OK '  OK   td-template regen (byte-identical: generator -> Templates/tower-defense; M9-b7a)'
        else
            step_end FAIL '  FAIL td-template regen (rc=%d byte diff or generator failure)' "${td_gen_rc}"
            echo "${td_gen_out}" | tail -3 | sed 's/^/       /'
            diff -r -q Templates/tower-defense "${td_gen}" 2>&1 | head -5 | sed 's/^/       /'
        fi
    fi
    # M14 批① ⑦：整图瓦片集样例重生成逐字节同源（生成器 = 真源，产物 Samples/Assets/sheet-grass/
    # 入库；生成器无 RNG/时间戳/绝对路径，--check 逐字节比对即证「改产物不改生成器」会被抓）
    if step_begin "sheet-sample regen"; then
        sheet_out="$(node tools/gen-sheet-tileset.mjs --check 2>&1)"; sheet_rc=$?
        if [ ${sheet_rc} -eq 0 ] && echo "${sheet_out}" | grep -q 'sheet-tileset-assets: OK'; then
            step_end OK '  OK   sheet-sample regen (byte-identical: generator -> Samples/Assets/sheet-grass; M14-b1)'
        else
            step_end FAIL '  FAIL sheet-sample regen (rc=%d byte diff or generator failure)' "${sheet_rc}"
            echo "${sheet_out}" | tail -3 | sed 's/^/       /'
        fi
    fi
    # M9 批⑦ ⑦a：模板可装载可 Play（向导复制 + csproj HintPath 重锚 + 脚本域 ready）
    if ! fixture_gate td-template-smoke; then
        : # --only 未选：夹具不建
    elif [ -x "${GAME}" ] && [ -f Templates/tower-defense/Assets/Scripts/Game.csproj ]; then
        FIX_T0="$(now_ms)"
        cp -R Templates/tower-defense "${TMP}/td-play"
        rm -rf "${TMP}/td-play/.lemon"
        perl -pi -e "s#\.\./\.\./\.\./\.\./build/mac/Scripting/dotnet/Lemon.SDK.dll#${PWD}/build/mac/Scripting/dotnet/Lemon.SDK.dll#" \
            "${TMP}/td-play/Assets/Scripts/Game.csproj"
        if dotnet build "${TMP}/td-play/Assets/Scripts/Game.csproj" -v q --nologo \
                -o "${TMP}/td-play/.lemon/bin" >/dev/null 2>&1; then
            fixture_end td-template
            grep_step "td-template smoke (project load + script domain ready + 40x24 tilemap; M9-b7a)" \
                "\[td\] ready .* => OK" \
                "${GAME}" --project "${TMP}/td-play" --frames 60
        else
            echo "  FAIL td-template (脚本编译失败：dotnet build ${TMP}/td-play)"
            fail=$((fail+1))
        fi
    fi
    # M9 批⑦ ⑦b：TD 10 波自动通关（08 判据「TD 模板 10 波通关」机器载体）——
    # 向导复制 → Play → 直灌点击摆塔 ×3 + 金币不足拒绝 → 波 3 掐火验漏怪扣血恢复
    # → 胜利屏快照（守恒式常量与生成器单源）→ 双 Play 失败屏注入。
    # M9 批⑧：+LEMON_TD_CODEX_STRESS=500（图鉴 env 压测钩子——值与
    # TdTemplateGen.h kCodexStressRows 成对改）→ 图鉴 505 行 + RtUi 跨局回读 +
    # 波次横幅三位进 verdict（08 随迁判据「图鉴 500 条 ADR-008 预算内」真 DOM 面）
    LEMON_TD_CODEX_STRESS=500 \
        grep_step "smoke-td (TD 10-wave clear: build x3 + funds-block + leak-damage + victory + defeat-inject + codex-505/col-readback/banner; M9-b7b/b8)" \
        "smoke-td: .* => PASS" \
        "${EDITOR}" --smoke-td --frames 6000 --validate --no-reopen
    # M7a 批⑧：性能基线门禁（回归第 26 步——批④ 起 full 26 步；09 §9/§10"对基线
    # 回退 >10% 标红"口径）。
    # bench-survivor 退出码自带 45fps 硬判据（BenchVerdict 聚合，08 §3），本步附加
    # 软门禁 fps >= 65 = 基线 72 × 0.9（64.8 上取整）。2026-11-08 重锚（用户拍板，
    # 批⑤/⑥/⑦ 先例链）：旧门禁 76.5（基线 85，2026-10-04/12 实测）自 2026-11-03 起
    # 读数带整体下移（隔离 66–76 偶发 83–84，21 样本中位 72；批⑦ A/B 实证非代码
    # 回归），76.5 落带内致回归随机红。基线刷新随批 DevLog 人工更新本常量。
    # --frames 900 = 批⓪ 基线刷新先例口径（怪海涨满 ~240 帧 预热 + 波次 ≥3）。
    echo "-- perf gate --"
    if step_begin "bench-survivor gate"; then
        bench_out="$("${EDITOR}" --bench-survivor --frames 900 2>&1)"; bench_rc=$?
        bench_fps="$(echo "${bench_out}" | grep -o "fps=[0-9.]*" | head -1 | cut -d= -f2)"
        if [ ${bench_rc} -eq 0 ] && echo "${bench_out}" | grep -q "=> PASS" && \
           awk -v f="${bench_fps:-0}" 'BEGIN { exit !(f+0 >= 65) }'; then
            step_end OK '  OK   bench-survivor gate (fps=%s >= 65 = baseline-72 regression <10%%; reanchored 2026-11-08)' \
                "${bench_fps}"
        else
            step_end FAIL '  FAIL bench-survivor gate (rc=%d fps=%s floor=65)' \
                "${bench_rc}" "${bench_fps:-none}"
            echo "${bench_out}" | tail -5 | sed 's/^/       /'
        fi
    fi
fi

# 耗时汇总 + 台账（2026-11-28 分级门禁立此：此前 full 的一小时花在哪几步无数据）
if [ -n "${TIMES}" ]; then
    total_ms="$(printf '%s\n' "${TIMES%$'\n'}" | awk -F'\t' '$1 != "sub" { s += $2 } END { printf "%d", s }')"
    printf -- '-- timing: total %s（step+fixture 合计；sub = ctest 分项，不重复计）--\n' "$(fmt_ms "${total_ms}")"
    printf '%s\n' "${TIMES%$'\n'}" | sort -t "${TAB}" -k2,2nr | head -15 | \
        while IFS="${TAB}" read -r kind ms id; do
            printf '  %8s  %-7s %s\n' "$(fmt_ms "${ms}")" "${kind}" "${id}"
        done
    if [ -n "${SKIPPED}" ]; then
        printf -- '-- skip %d（--only 未选，未执行）--%s\n' "${skip}" "${SKIPPED}"
    fi
    mkdir -p build/ci-reports 2>/dev/null && {
        printf '# %s mode=%s build=%s head=%s only=%s PASS=%d FAIL=%d SKIP=%d total_ms=%s\n' \
            "$(date '+%Y-%m-%dT%H:%M:%S')" "${MODE}" "${BUILD}" \
            "$(git rev-parse --short HEAD 2>/dev/null || echo no-git)" "${ONLY:-none}" \
            "${pass}" "${fail}" "${skip}" "${total_ms}"
        printf '%s\n' "${TIMES%$'\n'}"
    } >> build/ci-reports/regress-timing.tsv 2>/dev/null
fi
echo "== summary: PASS=${pass} FAIL=${fail} =="
[ "${fail}" -eq 0 ]
