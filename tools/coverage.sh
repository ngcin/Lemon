#!/bin/bash
# coverage —— lemon-tests 分支覆盖体检（llvm-cov 源级插桩，mac-cov preset）
#
# 为什么要有：单测 checks 数（35,364）度量的是断言数量而非代码覆盖——
# 下限绊线防"测试被删"，防不了"分支从未被测"。2026-11-08 定点质量体检批
# （分支 test/cov-mutation-audit）首建覆盖度量；本脚本 = 可复现的测量命令。
#
# 用法：tools/coverage.sh [--min-branch N] [--html] [--no-build]
#   --min-branch N   分支覆盖率下限绊线（百分比，缺省 55.0 = 2026-11-08 基线取整）
#   --html           额外产出 build/mac-cov/cov-html/（逐行渲染，体检分诊用）
#   --no-build       跳过构建（仅重跑测量；改了测试/引擎源后不要用）
# 退出码：0 = 测量完成且不低于绊线；1 = 低于绊线；2 = 环境/构建失败
#
# 产物（build/mac-cov/）：
#   lemon-tests.profraw → lemon-tests.profdata（合并档）
#   cov-report.txt      —— llvm-cov report 全表（Engine/ + Editor/ 源，分支列）
#   cov-summary.txt     —— 本脚本结论行（汇总数字以它为准）
# 口径：只统计 Engine/ 与 Editor/ 自有源（thirdparty/_deps/spike 排除）；
#   渲染 RHI 等 GPU 面 TU 虽被链接但单测不执行 → 计入分母（如实呈现，不粉饰）。
set -u
ROOT="$(cd "$(dirname "${0}")/.." && pwd)"
BUILD="${ROOT}/build/mac-cov"
BIN="${BUILD}/tests/lemon-tests"
MIN_BRANCH="55.0"
DO_HTML=0
DO_BUILD=1
while [ $# -gt 0 ]; do
    case "$1" in
        --min-branch) MIN_BRANCH="$2"; shift 2 ;;
        --html) DO_HTML=1; shift ;;
        --no-build) DO_BUILD=0; shift ;;
        *) echo "unknown flag: $1" >&2; exit 2 ;;
    esac
done

LLVM_PROFDATA="$(xcrun --find llvm-profdata)" || exit 2
LLVM_COV="$(xcrun --find llvm-cov)" || exit 2

# 本机坑（AGENTS「本机坑」段）：全新 configure 不带 CPM_SOURCE_CACHE 会在线
# clone 撞代理挂死——预热缓存是既定前提，缺了就红灯而不是等网络
if [ -d "${HOME}/.cache/Lemon-CPM" ]; then
    export CPM_SOURCE_CACHE="${HOME}/.cache/Lemon-CPM"
else
    echo "missing ~/.cache/Lemon-CPM —— 先用 mac preset 预热 CPM 缓存" >&2; exit 2
fi

# 1) 配置 + 构建（首次自动 configure；只构建 lemon-tests 及其依赖）
if [ ! -f "${BUILD}/CMakeCache.txt" ]; then
    echo "== configure mac-cov (首次) =="
    (cd "${ROOT}" && cmake --preset mac-cov) || exit 2
fi
if [ "${DO_BUILD}" = 1 ]; then
    echo "== build lemon-tests (mac-cov) =="
    (cd "${ROOT}" && cmake --build --preset mac-cov --target lemon-tests) || exit 2
fi
[ -x "${BIN}" ] || { echo "missing ${BIN}" >&2; exit 2; }

# 2) 跑测采 profile（正常退出才落 .profraw；单测失败即停——红基线无测量意义）
rm -f "${BUILD}"/*.profraw "${BUILD}/lemon-tests.profdata"
echo "== run lemon-tests (profiling) =="
LLVM_PROFILE_FILE="${BUILD}/lemon-tests.profraw" "${BIN}" > "${BUILD}/cov-run.log" 2>&1
rc=$?
tail -1 "${BUILD}/cov-run.log"
[ $rc -ne 0 ] && { echo "lemon-tests FAILED (rc=$rc) —— 红基线，先修测试再谈覆盖" >&2; exit 2; }

# 3) 合并 + 报表（源过滤：只算自有 Engine/ + Editor/ 源）
"${LLVM_PROFDATA}" merge -sparse "${BUILD}/lemon-tests.profraw" -o "${BUILD}/lemon-tests.profdata" || exit 2
IGNORE='(thirdparty|/_deps/|/spike/|compile_commands|build/mac-cov)'
"${LLVM_COV}" report "${BIN}" -instr-profile="${BUILD}/lemon-tests.profdata" \
    -ignore-filename-regex="${IGNORE}" \
    --show-branch-summary \
    "${ROOT}/Engine" "${ROOT}/Editor" > "${BUILD}/cov-report.txt" || exit 2

# 4) 解析第一张表的 TOTAL 行 → 汇总（llvm-cov 表头列名含空格、按源过滤参数
#    分段出多张表且 TOTAL 重复——固定 13 列按位取 + 形状断言防格式漂移）
python3 - "$BUILD/cov-report.txt" "$MIN_BRANCH" <<'PY'
import sys
path, floor = sys.argv[1], float(sys.argv[2])
lines = open(path).read().splitlines()
hdr_i = next(i for i, l in enumerate(lines) if l.lstrip().startswith("Filename"))
row = next(l for l in lines[hdr_i:] if l.lstrip().startswith("TOTAL")).split()
assert len(row) == 13 and row[3].endswith("%"), f"TOTAL 行形状异常: {row}"
#        Filename Regions MReg Cover Func MFunc Exec Lines MLines Cover Branch MBranch Cover
tl, ml = int(row[7]), int(row[8])
bp, mb = int(row[10]), int(row[11])
line_pct = 100.0 * (tl - ml) / tl if tl else 0.0
branch_pct = 100.0 * (bp - mb) / bp if bp else 0.0
verdict = "PASS" if branch_pct >= floor else "FAIL"
print(f"[lemon][info] coverage: lines {line_pct:.1f}% ({tl-ml}/{tl}) | "
      f"branches {branch_pct:.1f}% ({bp-mb}/{bp}) | floor {floor:.1f}% {verdict}")
sys.exit(0 if verdict == "PASS" else 1)
PY
rc=$?

# 5) 可选 HTML（分诊逐行看）
if [ "${DO_HTML}" = 1 ]; then
    echo "== html → ${BUILD}/cov-html/ =="
    "${LLVM_COV}" show "${BIN}" -instr-profile="${BUILD}/lemon-tests.profdata" \
        -ignore-filename-regex="${IGNORE}" \
        --show-branch-counts --format=html -output-dir="${BUILD}/cov-html" \
        "${ROOT}/Engine" "${ROOT}/Editor" > /dev/null 2>&1 || exit 2
fi
exit $rc
