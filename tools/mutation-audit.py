#!/usr/bin/env python3
"""mutation-audit —— 定点 mutation 体检（一次性质量审计工具，非常设门禁）

为什么要有：checks 数度量断言数量，覆盖度量分支到达；两者都答不了
"断言到底咬没咬住行为"。本工具对选定纯逻辑 .cpp 逐一注入算子变异
（<↔<=、==↔!=、&&↔||、+↔- …），重编单 TU 后跑 lemon-tests：
    任一断言红/超时/崩溃 = killed（该处行为被测试咬住）
    全绿                = survived（弱断言或等价变异 → 人工分诊）
    编译失败            = stillborn（不计入杀伤率）
配套口径与首轮结果见 docs/Reports/2026-11-08-mutation-audit.md。

用法（仓库根）：
  python3 tools/mutation-audit.py --list                          # 只列变异点
  python3 tools/mutation-audit.py --sample 5                      # 抽样试跑
  python3 tools/mutation-audit.py                                 # 全量（默认靶）
产物（--out，缺省 build/mutation/）：audit.json / survivors.md / RESULT 行

安全线：靶文件必须 git 干净（保护未提交工作）；退出前强制还原并重建验证绿。
定位方式：compile_commands.json 取该 TU 真实编译命令 → clang JSON AST dump，
只取主文件（.cpp）内 BinaryOperator 的内建算子——模板尖括号/字符串/注释天然
不误伤；算子 token 由 lhs 终点与 rhs 起点之间的源码切片精确定位。
局限（v1 口径，分诊时对照）：重载运算符（如 std::string 的 +）不入集；
只变异 .cpp 主文件，纯头实现（如 Pcg32）不在本工具面内。
"""
import argparse
import json
import os
import random
import shlex
import subprocess
import sys
import time

MUTATIONS = {  # BinaryOperator opcode → 变体（体检集：关系/逻辑/加减）
    "<": "<=", "<=": "<", ">": ">=", ">=": ">",
    "==": "!=", "!=": "==",
    "&&": "||", "||": "&&",
    "+": "-", "-": "+",
}
RELATIONAL = {"<", "<=", ">", ">=", "==", "!="}
LOGICAL = {"&&", "||"}
ARITHMETIC = {"+", "-"}


def default_sources():
    """默认靶 = 2026-11-08 体检批选定的纯逻辑高危面（详见报告）。"""
    return [
        "Engine/Assets/AnimAsset.cpp",      # ParseClipJson（评审 H2 解析下沉处）
        "Engine/Serialization/SceneArchive.cpp",  # .scene roundtrip 序列化
        "Engine/Physics2D/SpatialHash.cpp",  # 空间查询（命中序/过滤/幅值钳）
        "Engine/Core/FileOps.cpp",           # 路径规整（绝对路径红线单源）
        "Engine/Assets/AssetTypes.cpp",      # NUL 清除/编码护栏
        "Engine/ECS/StateHash.cpp",          # 回放哈希基（git 规范拼写 ECS）
        "Editor/Assets/AssetDatabase.cpp",   # Rescan 索引（b11c M35 同构面）
    ]


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def compile_command(ccdb, tu_abs):
    """从 compile_commands.json 取该 TU 的编译命令（剥 launcher/-o/-c/-M* 依赖旗标）。
    匹配大小写不敏感（CMake 写 ECS/ 而磁盘可能是 Ecs/——APFS 同一文件）。"""
    want = os.path.realpath(tu_abs).lower()
    for e in ccdb:
        if os.path.realpath(e["file"]).lower() != want:
            continue
        argv = e.get("arguments") or shlex.split(e["command"])
        if os.path.basename(argv[0]) == "ccache":
            argv = argv[1:]
        out, i = [], 0
        while i < len(argv):
            a = argv[i]
            if a in ("-o", "-MF", "-MT", "-MQ"):
                i += 2
                continue
            if a in ("-c", "-MMD", "-MD", "-MG"):
                i += 1
                continue
            out.append(a)
            i += 1
        return out
    return None


def walk_nodes(node):
    yield node
    for v in node.get("inner", []) or []:
        yield from walk_nodes(v)


def _in_main_file(loc):
    """Apple clang JSON AST 口径：主文件位点既无 'file' 也无 'includedFrom' 键
    （头文件/宏点位带其一，且 offset 属于那个头文件——绝不能拿来打补丁）。"""
    return "file" not in loc and "includedFrom" not in loc


def collect_sites(ast, src_bytes, ops):
    """主文件内 BinaryOperator 算子位点：offset/line/opcode（切片定位算子 token）。"""
    sites, seen = [], set()
    for n in walk_nodes(ast):
        if n.get("kind") != "BinaryOperator" or n.get("opcode") not in ops:
            continue
        rng = n.get("range") or {}
        inner = n.get("inner") or []
        if len(inner) != 2:
            continue
        lhs_end = inner[0].get("range", {}).get("end", {})
        rhs_beg = inner[1].get("range", {}).get("begin", {})
        if not (_in_main_file(lhs_end) and _in_main_file(rhs_beg)):
            continue
        try:
            lo = lhs_end["offset"] + lhs_end["tokLen"]
            hi = rhs_beg["offset"]
        except KeyError:
            continue
        if not (0 <= lo < hi <= len(src_bytes)) or hi - lo > 16:
            continue  # 切片异常（复杂表达式）→ 放弃该点，宁缺毋滥
        op = n["opcode"]
        idx = src_bytes[lo:hi].find(op.encode())
        if idx < 0:
            continue
        off = lo + idx
        if off in seen:
            continue
        seen.add(off)
        sites.append({"offset": off, "line": src_bytes[:off].count(b"\n") + 1, "opcode": op})
    return sites


def main():
    ap = argparse.ArgumentParser(description="定点 mutation 体检（非常设门禁）")
    ap.add_argument("--build-dir", default="build/mac")
    ap.add_argument("--target", default="lemon-tests")
    ap.add_argument("--bin", default=None, help="缺省 <build-dir>/tests/lemon-tests")
    ap.add_argument("--sources", nargs="*", default=None)
    ap.add_argument("--ops", default="all", help="all|relational,logical,arithmetic")
    ap.add_argument("--sample", type=int, default=0, help=">0 = 随机抽样 N 个位点试跑")
    ap.add_argument("--seed", type=int, default=20261108)
    ap.add_argument("--timeout", type=float, default=120.0)
    ap.add_argument("--out", default="build/mutation")
    ap.add_argument("--list", action="store_true", help="只列变异点不跑")
    ap.add_argument("--resume", action="store_true",
                    help="续跑：跳过 out/audit.jsonl 里已有结论的位点")
    args = ap.parse_args()

    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    build = os.path.join(root, args.build_dir)
    binpath = os.path.join(root, args.bin) if args.bin else os.path.join(build, "tests", "lemon-tests")
    ccdb_path = os.path.join(build, "compile_commands.json")
    for p in (ccdb_path, binpath):
        if not os.path.exists(p):
            sys.exit(f"missing {p} —— 先完整构建一次 {args.build_dir}")

    opset = set(MUTATIONS)
    if args.ops != "all":
        opset = set()
        for g in args.ops.split(","):
            opset |= {"relational": RELATIONAL, "logical": LOGICAL,
                      "arithmetic": ARITHMETIC}[g.strip()]

    srcs = [os.path.join(root, s) for s in (args.sources or default_sources())]
    for s in srcs:
        if not os.path.exists(s):
            sys.exit(f"missing source {s}")
    dirty = run(["git", "-C", root, "status", "--porcelain", "--"] + srcs)
    if dirty.stdout.strip():
        sys.exit("靶文件有未提交改动，拒绝开工（体检后自动还原依赖 git 干净态）:\n" + dirty.stdout)

    ccdb = json.load(open(ccdb_path))
    originals, all_sites = {}, []
    for s in srcs:
        argv = compile_command(ccdb, os.path.realpath(s))
        if argv is None:
            sys.exit(f"compile_commands.json 无此 TU: {s}")
        # argv 已剥 -o/-c/-M*，末位即源文件路径；旗标后置 clang 照收
        ast_cmd = argv + ["-fsyntax-only", "-Xclang", "-ast-dump=json"]
        r = run(ast_cmd, cwd=root)
        if r.returncode != 0:
            sys.exit(f"ast-dump 失败 {s}:\n{r.stderr[-2000:]}")
        raw = open(s, "rb").read()
        originals[s] = raw
        sites = collect_sites(json.loads(r.stdout), raw, opset)
        for st in sites:
            st["file"] = s
        all_sites += sites
        print(f"[sites] {os.path.relpath(s, root)}: {len(sites)}")

    if args.sample > 0:
        random.Random(args.seed).shuffle(all_sites)
        all_sites = all_sites[: args.sample]
    if args.list:
        print(f"total sites: {len(all_sites)} (ops: {sorted(opset)})")
        return

    # 基线：必须全绿才开跑
    r = run(["ninja", "-C", build, args.target])
    if r.returncode != 0:
        sys.exit("baseline build FAILED:\n" + r.stderr[-2000:])
    r = run([binpath], cwd=root, timeout=args.timeout)
    if r.returncode != 0:
        sys.exit("baseline tests NOT green —— 先修红再体检")
    print(f"baseline green ({len(all_sites)} mutants to run)")

    os.makedirs(os.path.join(root, args.out), exist_ok=True)
    jsonl_path = os.path.join(root, args.out, "audit.jsonl")
    done = set()  # (file, offset, op) 已有结论的位点 —— 崩溃续跑不重复计费
    if args.resume and os.path.exists(jsonl_path):
        for line in open(jsonl_path):
            try:
                r = json.loads(line)
                done.add((r["file"], r["offset"], r["op"]))
            except (json.JSONDecodeError, KeyError):
                pass
        print(f"resume: {len(done)} 个位点已有结论，跳过")
    jsonl = open(jsonl_path, "a")
    results = []
    t0 = time.time()
    try:
        for i, st in enumerate(all_sites, 1):
            rel = os.path.relpath(st["file"], root)
            if (rel, st["offset"], st["opcode"]) in done:
                continue
            s, off, op = st["file"], st["offset"], st["opcode"]
            raw = originals[s]
            # 防线（2026-11-08 事故结案）：补丁前核对靶文件 == 开工时快照。
            # 体检期间外部（用户/另一会话）改文件 → 偏移全体失效 + 还原会冲掉
            # 外部改动——立即中止保护现场，绝不带病续跑。
            cur = open(s, "rb").read()
            if cur != raw:
                sys.exit(f"ABORT: {rel} 在体检期间被外部修改（快照 != 现场）。"
                         f"保护现场中止，未写入任何补丁；请重跑（--resume 保留已有结论）。")
            mut = MUTATIONS[op].encode()
            with open(s, "wb") as f:  # 注入变异
                f.write(raw[:off] + mut + raw[off + len(op):])
            rec = {"file": rel, "offset": off, "line": st["line"],
                   "op": op, "mut": mut.decode(), "verdict": "?", "detail": ""}
            ts = time.time()
            b = run(["ninja", "-C", build, args.target])
            if b.returncode != 0:
                err = (b.stderr or "").strip().splitlines() or ["<no stderr>"]
                rec["verdict"], rec["detail"] = "stillborn", err[-1][:200]
            else:
                try:
                    t = subprocess.run([binpath], cwd=root, capture_output=True, text=True,
                                       timeout=args.timeout)
                    rec["verdict"] = "survived" if t.returncode == 0 else "killed"
                    if t.returncode != 0:
                        out = (t.stdout + t.stderr).strip().splitlines() or ["<rc!=0, no output>"]
                        rec["detail"] = out[-1][:200]
                except subprocess.TimeoutExpired:
                    rec["verdict"], rec["detail"] = "killed", "timeout"
            results.append(rec)
            jsonl.write(json.dumps(rec) + "\n")
            jsonl.flush()
            with open(s, "wb") as f:  # 测完立即还原——外部改动曝光窗缩到单变异体
                f.write(raw)
            print(f"[{i}/{len(all_sites)}] {rec['verdict']:9s} "
                  f"{rec['file']}:{rec['line']} {rec['op']}→{rec['mut']} "
                  f"({time.time()-ts:.1f}s)", flush=True)
    except KeyboardInterrupt:
        print("\n中断：还原全部靶文件…")
    finally:
        jsonl.close()
        for s, raw in originals.items():  # 铁律：无条件还原
            with open(s, "wb") as f:
                f.write(raw)
        run(["ninja", "-C", build, args.target])
        g = run([binpath], cwd=root, timeout=args.timeout)
        print("restore + rebuild + verify:", "GREEN" if g.returncode == 0 else "RED!")

    # 汇总读全量 jsonl（含 --resume 续跑前的历史结论）
    results = [json.loads(l) for l in open(jsonl_path)]
    n = {v: sum(1 for r in results if r["verdict"] == v)
         for v in ("killed", "survived", "stillborn")}
    scored = n["killed"] + n["survived"]
    ratio = 100.0 * n["killed"] / scored if scored else 0.0
    outdir = os.path.join(root, args.out)
    json.dump({"results": results, "summary": n, "kill_ratio": round(ratio, 1),
               "elapsed_s": round(time.time() - t0, 1)},
              open(os.path.join(outdir, "audit.json"), "w"), indent=1)
    with open(os.path.join(outdir, "survivors.md"), "w") as f:
        f.write("# mutation 幸存者清单（弱断言候选 / 等价变异，人工分诊）\n\n")
        for r in results:
            if r["verdict"] != "survived":
                continue
            f.write(f"- `{r['file']}:{r['line']}` `{r['op']}`→`{r['mut']}`\n")
            lines = originals[os.path.join(root, r["file"])].decode(errors="replace").splitlines()
            if 0 < r["line"] <= len(lines):
                f.write(f"  ```cpp\n  {lines[r['line']-1].strip()}\n  ```\n")
    print(f"RESULT: sites={len(results)} killed={n['killed']} survived={n['survived']} "
          f"stillborn={n['stillborn']} | kill-ratio {ratio:.1f}% "
          f"| elapsed {time.time()-t0:.0f}s | artifacts → {args.out}/")


if __name__ == "__main__":
    main()
