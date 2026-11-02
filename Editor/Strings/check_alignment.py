#!/usr/bin/env python3
"""i18n 翻译文件对齐校验：en/ 与 zh-CN/ 各模块 json 的 key 集合必须一致，
且同一模块两语言的 key 一一对应。退出码非零 = 有漂移（可挂 CI/冒烟）。

review 2026-11-02 F13 追加：代码消费键必须存在——扫描 Editor/ 源码里
tr("…") / trFmt("…" 字面量，键不在任一模块并集 = 改名漏改语言包（本轮
insp.animset_none→clipset_none 实抓）。只抓字面量（动态拼键不在防线内）。"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
MISSING = 0
UNION = set()
for module in sorted(p.name for p in (ROOT / "en").glob("*.json")):
    en = json.loads((ROOT / "en" / module).read_text(encoding="utf-8"))
    UNION |= set(en)
    zh_path = ROOT / "zh-CN" / module
    if not zh_path.exists():
        print(f"[FAIL] zh-CN 缺模块文件 {module}")
        MISSING += 1
        continue
    zh = json.loads(zh_path.read_text(encoding="utf-8"))
    only_en = sorted(set(en) - set(zh))
    only_zh = sorted(set(zh) - set(en))
    for k in only_en:
        print(f"[FAIL] {module}: en 有 zh-CN 无：{k}")
    for k in only_zh:
        print(f"[FAIL] {module}: zh-CN 有 en 无：{k}")
    MISSING += len(only_en) + len(only_zh)
    print(f"[ok] {module}: {len(en)} keys 对齐" if not (only_en or only_zh) else "")
for module in sorted(p.name for p in (ROOT / "zh-CN").glob("*.json")):
    if not (ROOT / "en" / module).exists():
        print(f"[FAIL] en 缺模块文件 {module}")
        MISSING += 1

# 代码消费键必须存在于语言包并集（F13：两语言互相 aligned 但都缺代码消费的键
# = 死键+裸键名双病，原对齐检查拦不住）
CONSUMER = re.compile(r"\b(?:loc::)?(?:tr|trFmt)\(\s*\"([^\"]+)\"")
src_root = ROOT.parent
consumed = set()
for src in sorted(list(src_root.rglob("*.cpp")) + list(src_root.rglob("*.h"))):
    if "Strings" in src.parts or "thirdparty" in src.parts:
        continue
    consumed |= set(CONSUMER.findall(src.read_text(encoding="utf-8", errors="replace")))
for key in sorted(consumed - UNION):
    print(f"[FAIL] 代码消费键未定义（en/zh-CN 均缺）：{key}")
    MISSING += 1
print(f"[ok] 代码消费键 {len(consumed & UNION)}/{len(consumed)} 有定义"
      if consumed <= UNION else "")
sys.exit(1 if MISSING else 0)
