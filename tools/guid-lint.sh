#!/bin/bash
# guid-lint —— 手填 GUID 防线（M8.5 批⑤；ADR-020 D7 消费面收口）
#
# 为什么要有：`AssetRef`/`GuidLow32` 落地前，工程脚本各抄一份 hex→低 32 位换算、
# 并手写硬编码低 32 位常量。两份拷贝语义还不同（一份 16 位严格且坏串裸抛、一份
# 接受 ≥8 位），改 guid 忘改常量 = 静默错位（打错弹种/播错动画，不报错）。
# 收口后**唯一实现** = `Lemon.SDK` 的 `GuidLow32`；本脚本把"再抄一份"变成红灯。
#
# 用法：tools/guid-lint.sh [根目录]（缺省仓库根）
# 退出码：0 = 干净；1 = 有违规（逐条打印 file:line: 原因）
#
# 豁免：行尾加 `// guid-lint: allow`（有正当理由时写明理由）
set -u
ROOT="${1:-$(cd "$(dirname "${0}")/.." && pwd)}"
cd "${ROOT}" || exit 2

# 扫描面 = 用户/模板脚本（SDK 本体是实现，编辑器 C++ 无关）。
# 例外：`VsTemplateGen.cpp` 内嵌模板 C# 源码（raw string）——它是模板的**真源**，
# 只改生成产物会被下次 --gen-vs-template 覆盖回去，所以一并扫。
SCAN_DIRS="demo Templates"
SCAN_FILES="Editor/Templates/VsTemplateGen.cpp Editor/Templates/TdTemplateGen.cpp"
EXCLUDE='(/bin/|/obj/)'
ALLOW='guid-lint: allow'

viol=0
report() { # report <文件:行号> <原因> <原文>
    printf '  FAIL %s\n       %s\n       | %s\n' "${1}" "${2}" "${3}"
    viol=$((viol+1))
}

scan() { # scan <正则> <原因>
    local re="${1}" why="${2}" hit
    # -I 跳过二进制；--include 限定 C#；排除构建产物目录
    while IFS= read -r hit; do
        [ -z "${hit}" ] && continue
        case "${hit}" in *"${ALLOW}"*) continue ;; esac
        local file line text rest
        file="${hit%%:*}"          # 注意：local 同行多赋值时 RHS 先全部展开 →
        rest="${hit#*:}"           # 后续项读不到前项，必须逐行赋（2026-11-02 实测）
        line="${rest%%:*}"
        text="${rest#*:}"
        case "${file}" in *"/bin/"*|*"/obj/"*) continue ;; esac
        report "${file}:${line}" "${why}" "$(echo "${text}" | sed 's/^[[:space:]]*//')"
    done < <( { grep -rnIE "${re}" --include='*.cs' ${SCAN_DIRS} 2>/dev/null
               grep -HnIE "${re}" ${SCAN_FILES} 2>/dev/null; } )
}

echo "== guid-lint (手填 GUID 防线；扫描: ${SCAN_DIRS} + ${SCAN_FILES}) =="

# R1：本地 hex→低 32 位换算（收口前 4 处拷贝的形态）
scan 'static[[:space:]]+uint[[:space:]]+GuidLow32[[:space:]]*\(' \
     '本地 GuidLow32 拷贝——用 SDK 的 GuidLow32.OfHex / GuidLow32.Of'
# R2：绕过 SDK 的换算原语（限 hex 语境，避免误伤普通数字解析）
scan 'Convert\.ToUInt(32|64)[[:space:]]*\([^)]*hex' \
     'hex→整数换算走 GuidLow32.OfHex（坏串不抛）'
scan 'Substring[[:space:]]*\([[:space:]]*hex\.Length[[:space:]]*-[[:space:]]*8' \
     '手取末 8 位 = 低 32 位换算——走 GuidLow32.OfHex'
# R3：硬编码低 32 位常量（kFlySwordLow = 0x000000A1 一类）
scan 'const[[:space:]]+uint[[:space:]]+[A-Za-z_]*(Low|low)[A-Za-z0-9_]*[[:space:]]*=[[:space:]]*(0x[0-9A-Fa-f]+|[0-9]+u?)' \
     '硬编码低 32 位常量——改持 AssetRef（全量 guid），用时 GuidLow32.Of 换算'
# R4：名字不带 Low 的十进制低 32 位常量（旧 kHeroWalkClip = 536870913u 形态）——
# 靠行尾注释"低 32 位"识别（作者标注了语义即认领）
scan 'const[[:space:]]+uint[[:space:]]+[A-Za-z_][A-Za-z0-9_]*[[:space:]]*=[[:space:]]*[0-9]+u?[[:space:]]*;.*低[[:space:]]*32' \
     '硬编码低 32 位常量（十进制形态）——改持 AssetRef/Anim.ClipId 全量 hex'

# R5：零填充家族 GUID（M9 q2 实证：…00000001 家族里 arena.tileset 与 player.png 低 32 位
# 同值——编辑器旧卡片 ID 只喂低 32 位即撞）。硬扫面 = 生成器真源 + combat-test（首个走
# 名字哈希发号的工程）；存量工程（svr-test / vs-survivor / Templates）是零填充家族存量，
# 迁移归各自下次重生成，不在本规则首班车。发号口径 = gen-project.py 的 name_guid。
scan_family() {
    local re='"[0-9a-fA-F]{8}0{4}[0-9a-fA-F]{4}"' hit
    while IFS= read -r hit; do
        [ -z "${hit}" ] && continue
        case "${hit}" in *"${ALLOW}"*) continue ;; esac
        local file line text rest
        file="${hit%%:*}"
        rest="${hit#*:}"
        line="${rest%%:*}"
        text="${rest#*:}"
        report "${file}:${line}" \
            '零填充家族 GUID（低 32 位近乎全零）——异类型资产易同低 32 位；发号改名字哈希（gen-project.py 口径）' \
            "$(echo "${text}" | sed 's/^[[:space:]]*//')"
    done < <( { grep -rnIE "${re}" --include='*.py' demo 2>/dev/null
               grep -rnIE "${re}" demo/combat-test --exclude-dir=.lemon \
                    --exclude-dir=obj --exclude-dir=bin 2>/dev/null
               grep -HnIE "${re}" ${SCAN_FILES} 2>/dev/null; } )
}
scan_family

if [ "${viol}" -eq 0 ]; then
    n=$(find ${SCAN_DIRS} -name '*.cs' -not -path '*/bin/*' -not -path '*/obj/*' 2>/dev/null | wc -l | tr -d ' ')
    echo "  OK   guid-lint clean (${n} 个 C# 文件 + 模板生成器嵌入源，零手填 GUID 换算)"
    exit 0
fi
echo "  => ${viol} 处违规（手填 GUID 换算/常量应收敛到 Lemon.SDK 的 GuidLow32）"
exit 1
