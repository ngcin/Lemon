#!/bin/bash
# battle-test 基准跑法：一次跑一个配置，原始输出落盘，摘要打到终端。
#
# 用法（在仓库任意位置均可）：
#   demo/battle-test/tools/bench.sh editor <标签> [LEMON_BSK_键=值 ...]   # 逐系统分解（lemon-editor --bench-scene）
#   demo/battle-test/tools/bench.sh game    <标签> [LEMON_BSK_键=值 ...]   # 单视口端到端 fps + 截图（lemon-game）
# 例：demo/battle-test/tools/bench.sh editor R2 LEMON_BSK_SKILLS=typical LEMON_BSK_FIRE=2
#
# 环境：BSK_FRAMES（默认 1800）· BSK_OUT（默认 <Lemon>/build/bsk-bench）
#       BSK_SCENE（默认 Scenes/BattleSkills.scene；编队代理模式用 Scenes/BattleSquad.scene）
#       BSK_LEMON_ROOT（默认 = 本脚本上两级；在 worktree 里跑时指向主树以复用其 build/mac 二进制）
# 机器上有 lemon 进程在跑时直接拒跑（回归脚本启动会杀掉带 --bench/--frames 的进程；
# 并行负载也会污染读数）。开关一律经 `env KEY=VAL` 逐个传入（zsh 下未加引号的 $var 不分词，
# 把多个开关粘成一个变量会静默失效——WIP「踩到一半的坑」）。
set -u

HERE="$(cd "$(dirname "$0")/.." && pwd)"                    # demo/battle-test
LEMON="${BSK_LEMON_ROOT:-$(cd "$HERE/../.." && pwd)}"
FRAMES="${BSK_FRAMES:-1800}"
SCENE="${BSK_SCENE:-Scenes/BattleSkills.scene}"
OUT="${BSK_OUT:-$LEMON/build/bsk-bench}"
EDITOR="$LEMON/build/mac/Editor/lemon-editor"
GAME="$LEMON/build/mac/Engine/Entry/lemon-game"

mode="${1:-}"; tag="${2:-}"
[ -f "$EDITOR" ] && [ -f "$GAME" ] || { echo "bench.sh: 找不到二进制（$LEMON/build/mac）" >&2; exit 2; }
[ -f "$HERE/.lemon/manifest.json" ] || echo "bench.sh: 提示：.lemon/manifest.json 不存在，先用编辑器打开一次工程" >&2
case "$mode" in editor|game) ;; *) echo "bench.sh: 用法见文件头" >&2; exit 2 ;; esac
[ -n "$tag" ] || { echo "bench.sh: 缺标签" >&2; exit 2; }
shift "$(( $# > 2 ? 2 : $# ))"

if pgrep -f "lemon-editor|lemon-game" >/dev/null 2>&1; then
    echo "bench.sh: 机器上有 lemon 进程在跑，先等它结束：" >&2
    pgrep -fl "lemon-editor|lemon-game" >&2
    exit 3
fi

mkdir -p "$OUT"
log="$OUT/$tag-$(date +%Y%m%d-%H%M%S).log"
# 总帧数同步传给场景（裁决行在场景自己数到 FRAMES-30 帧时打印；不传 = 默认 1800，
# 短程冒烟就永远等不到裁决行）。命令行上显式给的 LEMON_BSK_FRAMES 排在后面，会覆盖它。
if [ "$mode" = game ]; then
    LEMON_NO_ACTIVATE=1 env "LEMON_BSK_FRAMES=$FRAMES" "$@" "$GAME" --project "$HERE" \
        --scene "$SCENE" \
        --frames "$FRAMES" --screenshot "$OUT/$tag.png" >"$log" 2>&1
else
    LEMON_NO_ACTIVATE=1 env "LEMON_BSK_FRAMES=$FRAMES" "$@" "$EDITOR" --project "$HERE" \
        --scene "$HERE/$SCENE" \
        --bench-scene --frames "$FRAMES" >"$log" 2>&1
fi
rc=$?

echo "== $mode $tag rc=$rc log=$log"
grep -E '^\[bsk\] (ready|verdict)' "$log"
grep -E '\[bench-scene\] (RESULT|分段avg|frameMax|尖刺帧)' "$log"
grep -E '\[lemon-game\] exit' "$log"
grep -E 'lemon\]\[error\]|\[lemon\]\[warn\]' "$log" | sort | uniq -c | sort -rn | head -8
echo "== sim 逐系统（按耗时降序前 12；首行括号内是 Σ 对 sim 段）"
grep -m1 'sim系统分解' "$log"
grep -A12 'sim系统分解' "$log" | tail -12
exit $rc
