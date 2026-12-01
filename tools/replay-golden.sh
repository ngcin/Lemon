#!/bin/bash
# Lemon 金回放——sim 单线程 / sim 多线程 / script 脚本域 / tilemap 阻挡层，逐帧
# StateHash 比对金档（金档 tests/replay-golden/ 随仓库入库：review 2026-11-02 F44；
# 换代规程见其 README）
# 用法：tools/replay-golden.sh [档…] [build-dir]
#   档名：sim-st | sim-mt | script | tilemap | sim（= sim-st + sim-mt）；不带 = 四档全跑
#   build-dir 缺省 build/mac
# 判读：replay=PASS mismatches=0 且 exit 0
# 参数面单源：复放参数（--n/--frames/--threads/金档名）原先是 ci-daily.sh 末段内联一份，
# 改动后想单跑金回放只能手拼命令——2026-11-28 分级门禁立（gate.sh l1「改到确定性核心
# 就带跑」）时抽出本脚本，ci-daily.sh 改为调用它。参数以 README 为准，勿改单边。
# 退出码：0 全绿 / 1 任一档红（含二进制或金档缺席）
set -u
cd "$(dirname "${0}")/.."

BUILD=build/mac
TIERS=""
for a in "$@"; do
    case "${a}" in
        sim-st|sim-mt|script|tilemap) TIERS="${TIERS} ${a}" ;;
        sim) TIERS="${TIERS} sim-st sim-mt" ;;
        *) BUILD="${a}" ;;
    esac
done
[ -n "${TIERS}" ] || TIERS=" sim-st sim-mt script tilemap"

now_ms() { perl -MTime::HiRes=time -e 'printf "%d\n", time * 1000'; }

echo "== Lemon golden replay (build=${BUILD}, tiers=${TIERS# }) =="
ok=0
bad=0
for tier in ${TIERS}; do
    case "${tier}" in
        sim-st) bin="Samples/bench-sim/lemon-bench-sim"; args="--n 10000 --frames 18000 --threads 1"
                gold="m7b-p1-sim-st.rpl"; needle="mismatches=0" ;;
        sim-mt) bin="Samples/bench-sim/lemon-bench-sim"; args="--n 10000 --frames 18000"
                gold="m7b-p1-sim-mt.rpl"; needle="mismatches=0" ;;
        script) bin="Samples/bench-script/lemon-bench-script"; args="--n 5000 --frames 18000 --threads 1"
                gold="m8b1-script.rp"; needle="bench-script PASS" ;;
        tilemap) bin="Samples/bench-td-flow/lemon-bench-td-flow"; args="--followers 1000 --frames 600 --threads 1"
                 gold="m14-b2-tilemap.rpl"; needle="mismatches=0" ;;
    esac
    if [ ! -x "${BUILD}/${bin}" ] || [ ! -f "tests/replay-golden/${gold}" ]; then
        echo "golden ${tier} FAIL (缺 ${BUILD}/${bin} 或 tests/replay-golden/${gold}——先构建 / 金档被删)"
        bad=$((bad+1)); continue
    fi
    t0="$(now_ms)"
    out="$("${PWD}/${BUILD}/${bin}" ${args} --replay "tests/replay-golden/${gold}" 2>&1)"; grc=$?
    dt=$(( $(now_ms) - t0 ))
    if [ ${grc} -eq 0 ] && echo "${out}" | grep -q "${needle}"; then
        detail="$(echo "${out}" | grep -o "mismatches=[0-9]*" | head -1)"
        echo "golden ${tier} OK${detail:+ (${detail})} ($(( dt / 1000 ))s)"
        ok=$((ok+1))
    else
        echo "golden ${tier} FAIL (rc=${grc}, $(( dt / 1000 ))s)"
        echo "${out}" | tail -3 | sed 's/^/       /'
        bad=$((bad+1))
    fi
done

echo "== golden replay: PASS=${ok} FAIL=${bad} =="
[ "${bad}" -eq 0 ]
