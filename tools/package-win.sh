#!/bin/bash
# package-win.sh —— mac 宿主 → Windows 包 VM 农场编排器（M7b 段后支持批 S2 批①）
#
# 链路（批⑤ prlctl 自动化底座的编目化；每段产物 = 共享目录 marker 行）：
#   引擎工作树 tar + 游戏工程 tar + csproj 重锚 → Parallels 共享目录
#   → VM 内 schtasks SYSTEM 任务逐段跑（解包→win-share 构建→夹具→packager 出包+zip）
#   → 宿主轮询共享目录日志流式输出 → mac 侧 lemon-packager --nsi 出安装器 → 产物落 --out
#
# 用法：
#   tools/package-win.sh --project <游戏工程根> [--out <目录>] [--forms zip,nsi]
#                        [--vm "Windows 11"] [--share ~/lemon-vm-share]
#                        [--share-unc '\Mac\lemonshare'] [--cmake-vm <VM内cmake.exe路径>]
#                        [--build-timeout 2400] [--stage-timeout 900]
#                        [--dry-run] [--power-off]
#   --dry-run：只跑前置探测 + 打印执行计划（不 tar、不动 VM）；环境缺项报告为事实
#              （KEY=MISSING）不算失败——回归门禁与编辑器 chips 消费此口径
#
# 纪律（ci-daily/editor-regression 同源）：单一 RESULT 结论行 + rc 传播 + 失败响亮；
# VM 快照零接触（安装验证轮 = 批⑤ E2E 已收口，不在本链）；mac 分发 = 非目标（ADR-022 追记）。
set -u
cd "$(dirname "$0")/.."
REPO="$(pwd)"

VM_NAME="Windows 11"
SHARE_ROOT="$HOME/lemon-vm-share"
SHARE_UNC='\\Mac\lemonshare'
FORMS="zip,nsi"
GAME_DIR=""
OUT_DIR=""
CMAKE_VM='C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
BUILD_TIMEOUT=2400   # 冷构建上限（秒）——首次全量编 win 树可达数十分钟
STAGE_TIMEOUT=900    # extract/fixture/pkg 单段上限
DRYRUN=0
POWER_OFF=0

while [ $# -gt 0 ]; do
  case "$1" in
    --project)       GAME_DIR="$2"; shift 2 ;;
    --out)           OUT_DIR="$2"; shift 2 ;;
    --forms)         FORMS="$2"; shift 2 ;;
    --vm)            VM_NAME="$2"; shift 2 ;;
    --share)         SHARE_ROOT="$2"; shift 2 ;;
    --share-unc)     SHARE_UNC="$2"; shift 2 ;;
    --cmake-vm)      CMAKE_VM="$2"; shift 2 ;;
    --build-timeout) BUILD_TIMEOUT="$2"; shift 2 ;;
    --stage-timeout) STAGE_TIMEOUT="$2"; shift 2 ;;
    --dry-run)       DRYRUN=1; shift ;;
    --power-off)     POWER_OFF=1; shift ;;
    *) echo "未知参数 $1（--project/--out/--forms/--vm/--share/--share-unc/--cmake-vm/--build-timeout/--stage-timeout/--dry-run/--power-off）"; exit 2 ;;
  esac
done

PKG_SHARE="$SHARE_ROOT/editor-pkg"
PACKAGER="$REPO/build/mac/Tools/packager/lemon-packager"

echo "== package-win: repo=$REPO"
echo "== [probe] 前置探测"

have() { command -v "$1" >/dev/null 2>&1; }

P_PRLCTL=OK; have prlctl || P_PRLCTL=MISSING
P_VM=MISSING
if [ "$P_PRLCTL" = OK ]; then
  prlctl list -a 2>/dev/null | grep -F "$VM_NAME" >/dev/null && P_VM=OK
fi
P_PACKAGER=OK; [ -x "$PACKAGER" ] || P_PACKAGER=MISSING
P_MAKENSIS=OK
if have makensis && makensis -VERSION >/dev/null 2>&1; then P_MAKENSIS=OK; else P_MAKENSIS=MISSING; fi

echo "probe: prlctl=$P_PRLCTL vm($VM_NAME)=$P_VM packager=$P_PACKAGER makensis=$P_MAKENSIS"

# 游戏工程：project.lemon 必在；Game.csproj 按编辑器同款回退链定位
P_GAME=MISSING; CS_REL=""
if [ -n "$GAME_DIR" ] && [ -f "$GAME_DIR/project.lemon" ]; then
  P_GAME=OK
  for cand in "Assets/Scripts/Game.csproj" "Game/Game.csproj"; do
    if [ -f "$GAME_DIR/$cand" ]; then CS_REL="$cand"; break; fi
  done
  if [ -z "$CS_REL" ]; then
    CS_REL="$(find "$GAME_DIR" -maxdepth 3 -name Game.csproj 2>/dev/null | head -1)"
    [ -n "$CS_REL" ] && CS_REL="${CS_REL#"$GAME_DIR"/}"
  fi
  [ -z "$CS_REL" ] && { echo "probe: Game.csproj 未找到（工程=$GAME_DIR）——packager 经此工程 publish"; P_GAME=MISSING; }
fi
echo "probe: project=$P_GAME csproj=$CS_REL"

# 产物命名：project.lemon 的 name 字段（ASCII 化；非 ASCII 字符折叠为 _）
GAME_NAME=""
if [ "$P_GAME" = OK ]; then
  GAME_NAME="$(grep -m1 '"name"' "$GAME_DIR/project.lemon" \
    | sed -E 's/.*"name"[[:space:]]*:[[:space:]]*"([^"]+)".*/\1/')"
  GAME_NAME="$(printf '%s' "$GAME_NAME" | tr -c 'A-Za-z0-9._-' '_')"
  [ -n "$(printf '%s' "$GAME_NAME" | tr -d '_')" ] || GAME_NAME="$(basename "$GAME_DIR" | tr -c 'A-Za-z0-9._-' '_')"
  echo "probe: game_name=$GAME_NAME"
fi

if [ -z "$OUT_DIR" ]; then OUT_DIR="$GAME_DIR/.lemon/pkg"; fi

# 形态解析（nsi 依赖 makensis —— 缺则降级为 SKIP 并响亮提示，沿回归 nsi-template SKIP 先例）
WANT_ZIP=0; WANT_NSI=0
case ",$FORMS," in *,zip,*)  WANT_ZIP=1 ;; esac
case ",$FORMS," in *,nsi,*)  WANT_NSI=1 ;; esac
[ "$WANT_ZIP" = 1 ] || [ "$WANT_NSI" = 1 ] || { echo "RESULT package-win: forms 为空（--forms zip,nsi）=> FAIL"; exit 2; }
NSI_SKIP_NOTE=""
if [ "$WANT_NSI" = 1 ] && [ "$P_MAKENSIS" = MISSING ]; then
  NSI_SKIP_NOTE="（makensis 缺席：brew install nsis 后重试，本运行降级 SKIP）"
  WANT_NSI=0
fi
echo "plan: forms zip=$WANT_ZIP nsi=$WANT_NSI$NSI_SKIP_NOTE"
echo "plan: out=$OUT_DIR vm=$VM_NAME share=$PKG_SHARE"

# dry-run：报告即结论（真错误 = 参数/工程坏 才非零）
if [ "$DRYRUN" = 1 ]; then
  if [ "$P_GAME" != OK ]; then echo "RESULT package-win(dry-run): project 不可用 => FAIL"; exit 2; fi
  echo "RESULT package-win(dry-run): probe prlctl=$P_PRLCTL vm=$P_VM packager=$P_PACKAGER makensis=$P_MAKENSIS => OK"
  exit 0
fi

# ---- 以下真跑：环境缺项一律响亮 FAIL ----
fail() { echo "RESULT package-win: $1 => FAIL"; exit 1; }
[ "$P_PRLCTL" = OK ]       || fail "prlctl 不在 PATH（Parallels CLI）"
[ "$P_VM" = OK ]           || fail "VM 不可见：prlctl list 里找不到「$VM_NAME」（--vm 指定/确认 Parallels 在运行）"
[ "$P_PACKAGER" = OK ]     || fail "mac 侧 packager 缺席：$PACKAGER（先 cmake --build --preset mac）"
[ "$P_GAME" = OK ]         || fail "游戏工程不可用（--project 指向含 project.lemon 的根）"

ZIP_STATUS=SKIP; NSI_STATUS=SKIP
T0=$SECONDS
mkdir -p "$OUT_DIR"

# 运行目录（时间戳 slug；历史运行留存不清理——共享目录归用户管）
RUN_ID="$(date +%Y%m%d-%H%M%S)-$$"
RUN_DIR="$PKG_SHARE/$RUN_ID"
RUN_ID_SHORT="$(printf '%s' "$RUN_ID" | tr -c 'A-Za-z0-9' '_' )"
mkdir -p "$RUN_DIR/vm" "$RUN_DIR/logs"
UNC="$SHARE_UNC\\editor-pkg\\$RUN_ID"
UNC_FWD="$SHARE_ROOT/editor-pkg/$RUN_ID"

echo "== [prep] 生成 VM 侧脚本 + csproj 重锚"
# 模板占位符替换（tools/vm/*.tmpl —— 占位符：@SHARE_UNC@ @CMAKE_EXE@ @CSREL@ @CSDIR@）
CSREL_BS="$(printf '%s' "$CS_REL" | tr '/' '\\')"
CSDIR_BS="$(dirname "$CS_REL" | tr '/' '\\')"
# sed 替换 rhs 转义：反斜杠翻倍 + 分隔符/& 转义（UNC 路径 \2026… 会被 BSD sed
# 当反向引用 \2——坑⑬，本机实抓）
sed_rhs() { printf '%s' "$1" | sed -e 's/\\/\\\\/g' -e 's/[&|]/\\&/g'; }
UNC_SED="$(sed_rhs "$UNC")"; CMAKE_SED="$(sed_rhs "$CMAKE_VM")"
CSREL_SED="$(sed_rhs "$CSREL_BS")"; CSDIR_SED="$(sed_rhs "$CSDIR_BS")"
gen() { sed -e "s|@SHARE_UNC@|$UNC_SED|g" -e "s|@CMAKE_EXE@|$CMAKE_SED|g" \
             -e "s|@CSREL@|$CSREL_SED|g" -e "s|@CSDIR@|$CSDIR_SED|g" \
             "tools/vm/$1.tmpl" > "$RUN_DIR/vm/${1%.tmpl}"; }
gen env.cmd; gen extract.cmd; gen build.cmd; gen fixture.cmd; gen pkg.cmd

# csproj 重锚（批⑤ win-Game.csproj 技巧泛化）：HintPath 的 mac 引擎构建路径前缀
# <repo>/build/mac → C:\lemon-build\win（win-share 预设 binaryDir）+ 仅 <HintPath>
# 段内斜杠归一为反斜杠（与批⑤ 已验证重锚版同形；perl 精确界定，防误伤闭合标签）
REPO="$REPO" perl -pe '
  s{\Q$ENV{REPO}\E/build/mac}{C:\\lemon-build\\win}g;
  s{(<HintPath>)(.*?)(</HintPath>)}{ my $c = $2; $c =~ tr{/}{\\}; "$1$c$3" }ge;
' "$GAME_DIR/$CS_REL" > "$RUN_DIR/vm/Game.csproj"
if grep -q "$REPO/build/mac" "$RUN_DIR/vm/Game.csproj"; then
  echo "WARN: 重锚后仍残留 mac 构建路径引用（csproj 内可能有非常规写法）——夹具 dotnet build 面将响亮暴露"
fi

echo "== [tar] 引擎工作树 + 游戏工程"
tar -czf "$RUN_DIR/engine-src.tar.gz" \
  --exclude '.git' --exclude 'build' --exclude '.cpm-cache' --exclude '.lemon' \
  --exclude '.ccache' --exclude '.DS_Store' --exclude '_.*' -C "$REPO" .
tar -czf "$RUN_DIR/game.tar.gz" \
  --exclude '.git' --exclude '.lemon' --exclude 'bin' --exclude 'obj' \
  --exclude '.DS_Store' --exclude '_.*' -C "$GAME_DIR" .
ls -lh "$RUN_DIR"/*.tar.gz | awk '{print "tar:", $9, $5}'

echo "== [vm] 就绪检查"
prlctl list -a | grep -F "$VM_NAME" | grep -q running || {
  echo "vm: 未运行 → prlctl start（等 GuestTools…）"
  prlctl start "$VM_NAME" || fail "prlctl start 失败"
}
GUEST=1
for i in $(seq 1 60); do
  if prlctl exec "$VM_NAME" cmd /c echo GUEST-OK >/dev/null 2>&1; then GUEST=0; break; fi
  sleep 5
done
[ "$GUEST" = 0 ] || fail "VM GuestTools 未就绪（5 分钟超时）"
echo "vm: GuestTools 就绪"

# run_vm_stage <任务名> <vm命令> <宿主日志> <OK marker> <FAIL egrep> <超时秒>
follow_log() { # <maclog> <okre> <failre> <timeout>
  local log="$1" okre="$2" failre="$3" timeout="$4" last=0 now=0 n=0
  while :; do
    if [ -f "$log" ]; then
      now=$(wc -l < "$log")
      if [ "$now" -gt "$last" ]; then
        sed -n "$((last+1)),${now}p" "$log"
        last=$now
      fi
      if tail -5 "$log" | grep -qE "$okre"; then return 0; fi
      if tail -5 "$log" | grep -qE "$failre"; then return 1; fi
    fi
    n=$((n+2))
    [ "$n" -ge "$timeout" ] && { echo "TIMEOUT(${timeout}s)：$log 尾部——"; tail -30 "$log" 2>/dev/null; return 1; }
    sleep 2
  done
}
run_vm_stage() { # <task> <cmd> <log> <okre> <failre> <timeout>
  local task="lemon_pkg_${RUN_ID_SHORT}_$1" cmd="$2" log="$3" okre="$4" failre="$5" to="$6" rc=1
  prlctl exec "$VM_NAME" schtasks /End   /TN "$task" >/dev/null 2>&1
  prlctl exec "$VM_NAME" schtasks /Delete /TN "$task" >/dev/null 2>&1
  prlctl exec "$VM_NAME" schtasks /Create /TN "$task" /TR "$cmd" /SC ONCE /ST 00:00 /RU SYSTEM /RL HIGHEST /F >/dev/null \
    || { echo "STAGE-FAIL($1): schtasks /Create 失败"; return 1; }
  prlctl exec "$VM_NAME" schtasks /Run /TN "$task" >/dev/null \
    || { echo "STAGE-FAIL($1): schtasks /Run 失败"; return 1; }
  follow_log "$UNC_FWD/logs/$log" "$okre" "$failre" "$to"; rc=$?
  prlctl exec "$VM_NAME" schtasks /Delete /TN "$task" >/dev/null 2>&1
  [ "$rc" = 0 ] && echo "== [stage:$1] OK ($((SECONDS-T0))s 累计)" || echo "== [stage:$1] FAIL"
  return "$rc"
}

run_vm_stage extract "$UNC\\vm\\extract.cmd" extract.log 'EXTRACT-OK' 'EXTRACT-.*FAIL' "$STAGE_TIMEOUT" \
  || fail "extract 段失败（见上方 extract.log 尾部）"
run_vm_stage build   "$UNC\\vm\\build.cmd"   build.log   'BUILD-OK'   'CONFIGURE-FAIL|BUILD-FAIL' "$BUILD_TIMEOUT" \
  || fail "build 段失败（见上方 build.log 尾部）"
run_vm_stage fixture "$UNC\\vm\\fixture.cmd" fixture.log 'FIXTURE-OK' 'FIXTURE-.*FAIL' "$STAGE_TIMEOUT" \
  || fail "fixture 段失败（见上方 fixture.log 尾部）"
run_vm_stage pkg     "$UNC\\vm\\pkg.cmd"     pkg.log     'PKG-OK'     'PKG-FAIL|PKG-NO-SELFCHECK-OK' "$STAGE_TIMEOUT" \
  || fail "pkg 段失败（见上方 pkg.log 尾部）"

# 产物目录命名（zip 根 / setup 文件名 = game name；同卷 rename 零拷贝）
mv "$UNC_FWD/pkg" "$UNC_FWD/$GAME_NAME" || fail "pkg 目录重命名失败"

if [ "$WANT_ZIP" = 1 ]; then
  # mac 宿主归档（批③ mac 口径 zip -r -q -X 同款）——win 侧 packager --zip 需
  # cd /d 到出包目录，cmd 硬限制 UNC 不可作当前目录（坑⑱）→ zip 面恒在宿主
  echo "== [zip] mac 侧归档（批③ 同款 zip -r -q -X）"
  if (cd "$UNC_FWD" && zip -r -q -X "$OUT_DIR/$GAME_NAME.zip" "$GAME_NAME") &&
     [ -s "$OUT_DIR/$GAME_NAME.zip" ]; then
    ZIP_STATUS=OK
  else
    echo "zip 归档失败"; ZIP_STATUS=FAIL
  fi
fi

if [ "$WANT_NSI" = 1 ]; then
  echo "== [nsi] mac 侧 makensis 出安装器（批④⑤ 跨宿主链）"
  if "$PACKAGER" --nsi "$UNC_FWD/$GAME_NAME"; then
    if [ -s "$UNC_FWD/$GAME_NAME-setup.exe" ]; then
      cp "$UNC_FWD/$GAME_NAME-setup.exe" "$OUT_DIR/$GAME_NAME-setup.exe" && NSI_STATUS=OK
    fi
    [ "$NSI_STATUS" = OK ] || { echo "setup.exe 缺席——NSI 形态 FAIL"; NSI_STATUS=FAIL; }
  else
    echo "packager --nsi 失败——NSI 形态 FAIL"; NSI_STATUS=FAIL
  fi
fi

[ "$POWER_OFF" = 1 ] && prlctl stop "$VM_NAME" >/dev/null 2>&1

RC=0
{ [ "$WANT_ZIP" = 0 ] || [ "$ZIP_STATUS" = OK ]; } || RC=1
{ [ "$WANT_NSI" = 0 ] || [ "$NSI_STATUS" = OK ]; } || RC=1
echo "artifacts: $(ls -lh "$OUT_DIR" 2>/dev/null | grep -F "$GAME_NAME" | awk '{print $9, $5}' | tr '\n' ' ')"
echo "RESULT package-win: zip=$ZIP_STATUS nsi=$NSI_STATUS run=$RUN_ID elapsed=$((SECONDS-T0))s => $([ "$RC" = 0 ] && echo OK || echo FAIL)"
exit "$RC"
