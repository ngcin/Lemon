#!/usr/bin/env python3
"""把 manifest 分配的 spriteId 回写进 prefab（渲染真值同步）。

为什么需要：渲染提取只认 SpriteRenderer.spriteId；场景实体在进 Play 时经
ResolveSpriteRefs 按 spriteGuid 归一化，而 **prefab 孵化的实体不走该遍历**——
spriteId 必须直接落在 prefab JSON 里（svr-test 同款：编辑器保存路径写回 id，
guid 留 0）。本工具从 `.lemon/manifest.json` 按 spriteGuid 反查 id 回写。

何时重跑：manifest 重建（删 `.lemon/manifest.json`）会重排 spriteId 分配——
之后跑一次本工具即可；改动 prefab 引用的素材后同理。
用法：python3 -I tools/sync-prefab-sprites.py
"""
import glob
import json
import os

root = os.path.normpath(os.path.join(os.path.dirname(__file__), ".."))
manifest = json.load(open(os.path.join(root, ".lemon", "manifest.json")))
by_guid = {a["guid"]: a for a in manifest["assets"] if a.get("type") == "sprite"}

fixed = 0
for p in glob.glob(os.path.join(root, "Prefabs", "*.prefab")):
    d = json.load(open(p))
    for e in d["entities"]:
        sr = e.get("components", {}).get("SpriteRenderer")
        if not sr:
            continue
        g = sr.get("spriteGuid", 0)
        entry = by_guid.get(g)
        if entry and entry.get("spriteId", 0) > 0 and sr.get("spriteId") != entry["spriteId"]:
            sr["spriteId"] = entry["spriteId"]
            fixed += 1
    json.dump(d, open(p, "w"), indent=2)
    open(p, "a").write("\n")
print(f"prefab spriteId synced: {fixed}")
