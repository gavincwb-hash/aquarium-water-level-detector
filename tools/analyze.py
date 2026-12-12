# -*- coding: utf-8 -*-
"""
鱼缸水位检测器 —— 三模式数据对比分析器

用法:
    python tools/analyze.py <csv> [<csv2> ...] [--expect 0-8]

    --expect 第一个稳定段对应的真实等级，默认 0（缺水）
             如果你第一段是 1 级，就写 --expect 1

做的事:
    1. 把每份 CSV 切成「稳定平台段」（水面停住那 10 秒）
    2. 每段给出 DO 电压 / AO 电压的中位数、标准差、DO判级、AO判级、融合判级
    3. 统计三路判定的一致率、噪声、互检告警次数
    4. 给了多份 CSV 时，用 A 的表去判 B 的电压 → 跨硬件免校准误差表
       （需要同目录下有 <csv>.meta.json，monitor.py 会自动生成）

只读文件，不改任何东西。
"""
import csv
import json
import os
import statistics
import sys

LV_N = 8


# ---------------------------------------------------------------- 固件算法复刻
def th(t, i):
    if i < 0:
        return 0
    if i >= LV_N:
        return t[LV_N]
    return (t[i] + t[i + 1]) // 2


def is_desc(t):
    if len(t) < LV_N + 1:
        return False
    return t[LV_N] < t[0]


def judge(t, mv):
    """按固件的 lvJudgeTbl 复刻：递增表用 >，递减表用 <。"""
    if not t or len(t) < LV_N + 1:
        return -1
    d = is_desc(t)
    idx = 0
    for i in range(LV_N):
        v = th(t, i)
        if (mv < v) if d else (mv > v):
            idx = i + 1
    return idx


# ---------------------------------------------------------------- 读数据
def load(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        for r in csv.DictReader(f):
            try:
                rows.append({
                    "t": float(r["t"]),
                    "domv": float(r["domv"]),
                    "ao": float(r["ao"]),
                    "lv": int(float(r["lv"])),
                    "wet": int(float(r["wet"])),
                    "mode": int(float(r.get("mode", r.get("lvsrc", 0)) or 0)),
                    "dolv": int(float(r.get("dolv", -1))),
                    "aolv": int(float(r.get("aolv", -1))),
                    "aodolv": int(float(r.get("aodolv", -1))),
                    "mis": int(float(r.get("mis", 0) or 0)),
                    "tag": r.get("tag", ""),
                })
            except (ValueError, KeyError):
                continue
    meta = None
    mp = path + ".meta.json"
    if os.path.exists(mp):
        with open(mp, encoding="utf-8") as f:
            meta = json.load(f)
    return rows, meta


# ---------------------------------------------------------------- 切平台段
def split_by_spread(block, max_spread, min_n):
    """一段 dolv 相同的样本里，如果 domv 漂得太多，说明跨了两个水位，再切。"""
    out, cur = [], []
    for r in block:
        if not cur:
            cur = [r]
            continue
        vals = [x["domv"] for x in cur] + [r["domv"]]
        if max(vals) - min(vals) > max_spread:
            if len(cur) >= min_n:
                out.append(cur)
            cur = [r]
        else:
            cur.append(r)
    if len(cur) >= min_n:
        out.append(cur)
    return out


def segment(rows, min_n=8, max_spread=14):
    """按 dolv（DO 通道自己的判定）连续段切，再用 domv 跨度兜底细分。
    模式切换本身也是一个分界 —— 否则「原地切模式」会把三段粘成一段。"""
    segs, i, n = [], 0, len(rows)
    while i < n:
        j = i
        while (j + 1 < n and rows[j + 1]["dolv"] == rows[i]["dolv"]
               and rows[j + 1]["mode"] == rows[i]["mode"]):
            j += 1
        block = rows[i:j + 1]
        if len(block) >= min_n:
            segs.extend(split_by_spread(block, max_spread, min_n))
        i = j + 1
    return segs


def summarize(seg):
    d = [r["domv"] for r in seg]
    a = [r["ao"] for r in seg]
    return {
        "n": len(seg),
        "t0": seg[0]["t"], "t1": seg[-1]["t"],
        "dur": seg[-1]["t"] - seg[0]["t"],
        "domv": statistics.median(d),
        "ao": statistics.median(a),
        "dstd": statistics.pstdev(d) if len(d) > 1 else 0.0,
        "astd": statistics.pstdev(a) if len(a) > 1 else 0.0,
        "lv": statistics.median([r["lv"] for r in seg]),
        "dolv": statistics.median([r["dolv"] for r in seg]),
        "aolv": statistics.median([r["aolv"] for r in seg]),
        "aodolv": statistics.median([r["aodolv"] for r in seg]),
        "mis": sum(r["mis"] for r in seg),
        "mode": seg[0]["mode"],
        "wet": 1 if sum(r["wet"] for r in seg) * 2 >= len(seg) else 0,
    }


# ---------------------------------------------------------------- 报告
MODES = {0: "DO", 1: "AO", 2: "AODO"}


def report(path, expect):
    rows, meta = load(path)
    if not rows:
        print("!! %s 没有有效数据" % path)
        return None

    tag = next((r["tag"] for r in rows if r["tag"]), "") or os.path.basename(path)
    print("=" * 78)
    print("文件: %s" % path)
    print("标签: %s   样本: %d   时长: %.0f 秒" % (tag, len(rows), rows[-1]["t"] - rows[0]["t"]))

    # 模式分布
    cnt = {}
    for r in rows:
        cnt[r["mode"]] = cnt.get(r["mode"], 0) + 1
    print("模式分布: " + "  ".join("%s=%d" % (MODES.get(k, k), v) for k, v in sorted(cnt.items())))

    # 噪声与互检
    allmis = sum(r["mis"] for r in rows)
    print("互检告警: %d / %d 个样本（%.1f%%）" % (allmis, len(rows), 100.0 * allmis / len(rows)))

    segs = [summarize(s) for s in segment(rows)]
    segs.sort(key=lambda s: s["t0"])
    if not segs:
        print("!! 没有检测到稳定平台段（每级停留是否 >= 2 秒？）")
        return None

    assign_real(segs, expect)

    print("\n稳定平台段（%d 段）:" % len(segs))
    print("  #   时间(s)     时长  DO中位±σ        AO中位±σ        真实 DO判 AO判 融合  模式")
    print("  " + "-" * 92)
    for k, s in enumerate(segs):
        rl = "%2d" % s["real"] if s["real"] is not None else " ?"
        print("  %-3d %5.1f-%5.1f %5.1fs %6.1f±%4.1f   %6.1f±%5.1f   %s   %2d   %2d   %2d   %s"
              % (k + 1, s["t0"], s["t1"], s["dur"], s["domv"], s["dstd"],
                 s["ao"], s["astd"], rl, s["dolv"], s["aolv"], s["aodolv"],
                 MODES.get(s["mode"], "?")))

    # 三路误差
    print("\n三路判定误差（相对真实等级）:")
    for name, key in (("DO", "dolv"), ("AO", "aolv"), ("融合", "aodolv")):
        errs = [s[key] - s["real"] for s in segs
                if s[key] >= 0 and s["real"] is not None]
        if not errs:
            continue
        print("  %-4s  最大 %+d 级   平均 %+.2f 级   完全正确 %d/%d"
              % (name, max(errs, key=abs), sum(errs) / len(errs),
                 sum(1 for e in errs if e == 0), len(errs)))

    # 同一段内两路分歧
    print("\n同一水位下两路分歧:")
    any_gap = False
    for s in segs:
        if s["dolv"] >= 0 and s["aolv"] >= 0:
            gap = abs(s["dolv"] - s["aolv"])
            if gap >= 2:
                any_gap = True
                print("  真实 %s 级:  DO 判 %2d / AO 判 %2d   <-- 差 %d 级"
                      % (s["real"], s["dolv"], s["aolv"], gap))
    if not any_gap:
        print("  全部段两路相差 <= 1 级，没有互检告警")

    # 同一水位、不同模式的横向对比
    by_level = {}
    for s in segs:
        if s["real"] is not None:
            by_level.setdefault(s["real"], []).append(s)
    multi = {k: v for k, v in by_level.items() if len(v) > 1}
    if multi:
        print("\n同一水位下三种模式横向对比:")
        print("  真实  模式     DO电压   AO电压   DO判 AO判 融合")
        print("  " + "-" * 48)
        for lvl in sorted(multi):
            for s in multi[lvl]:
                print("  %2d    %-6s %7.1f %8.1f    %2d   %2d   %2d"
                      % (lvl, MODES.get(s["mode"], "?"), s["domv"], s["ao"],
                         s["dolv"], s["aolv"], s["aodolv"]))

    return {"path": path, "tag": tag, "segs": segs, "meta": meta}


def cluster_levels(segs, tol=6.0):
    """把 DO 电压相差 < tol mV 的段合并成同一个水位（同一级被拆成几段的常见情况）。"""
    order = sorted(segs, key=lambda s: s["domv"])
    clusters, cur = [], []
    for s in order:
        if cur and s["domv"] - cur[-1]["domv"] > tol:
            clusters.append(cur)
            cur = []
        cur.append(s)
    if cur:
        clusters.append(cur)
    return clusters


def assign_real(segs, expect):
    """
    推「真实等级」。
    1) wet=0 的段一律是缺水档（每趟浇水前后都会出现一次，不能当成两级）
    2) 剩下的按「连续同一模式」切块，块内把 DO 电压相近的段合并成同一级，按电压升序编号
    3) 块太短（<5 级）说明不是完整一趟（比如原地切模式），改用参考块的就近匹配
    """
    for s in segs:
        s["real"] = None

    wet_segs = [s for s in segs if s["wet"]]
    dry_segs = [s for s in segs if not s["wet"]]
    for s in dry_segs:
        s["real"] = expect
    if dry_segs:
        print("缺水档（wet=0）%d 段，统一记为 %d 级" % (len(dry_segs), expect))

    blocks, cur = [], []
    for s in wet_segs:
        if cur and s["mode"] != cur[-1]["mode"]:
            blocks.append(cur)
            cur = []
        cur.append(s)
    if cur:
        blocks.append(cur)

    ladders = {}
    for bi, b in enumerate(blocks):
        cls = cluster_levels(b)
        if len(cls) >= 5:
            ladder = []
            for rank, cl in enumerate(cls):
                for s in cl:
                    s["real"] = expect + 1 + rank
                ladder.append((sum(x["domv"] for x in cl) / len(cl), expect + 1 + rank))
            ladders[bi] = ladder

    if not ladders:
        print("!! 没有任何一块构成完整的一趟（每块 >= 5 级），真实等级无法推断")
        return

    ref_bi = max(ladders, key=lambda k: len(ladders[k]))
    ref = ladders[ref_bi]

    for bi, b in enumerate(blocks):
        if bi in ladders:
            continue
        for s in b:
            s["real"] = min(ref, key=lambda p: abs(p[0] - s["domv"]))[1]

    if len(ladders) > 1:
        print("\n各趟（模式）之间同一级的 DO 电压对比 —— 差值大说明每趟水位/探头位置不一致:")
        print("  级  " + "  ".join("%-9s" % MODES.get(blocks[bi][0]["mode"], "?")
                                  for bi in sorted(ladders)))
        all_lv = sorted({lv for lad in ladders.values() for _, lv in lad})
        for lv in all_lv:
            vals = []
            for bi in sorted(ladders):
                hit = [v for v, l in ladders[bi] if l == lv]
                vals.append(hit[0] if hit else None)
            line = "  %2d  " % lv + "  ".join("%-9s" % ("—" if v is None else "%.0f" % v)
                                              for v in vals)
            ok = [v for v in vals if v is not None]
            if len(ok) > 1:
                line += "   跨趟极差 %.0f mV" % (max(ok) - min(ok))
            print(line)


def cross(a, b):
    """用 A 的表去判 B 的电压 -> 跨硬件免校准误差"""
    if not a or not b:
        return
    ta = a["meta"]["tables"][0] if a["meta"] and a["meta"].get("tables") else None
    if not ta:
        print("\n(A 没有 meta.json，跳过跨硬件对比)")
        return
    print("\n" + "=" * 78)
    print("跨硬件免校准：用「%s」的表 判「%s」的电压" % (a["tag"], b["tag"]))
    print("  DO 表 = %s" % ta.get("do"))
    print("  AO 表 = %s" % ta.get("ao"))
    print("\n  真实  DO电压  DO判  误差   AO电压  AO判  误差")
    print("  " + "-" * 54)
    for s in b["segs"]:
        pd = judge(ta.get("do") or [], s["domv"])
        pa = judge(ta.get("ao") or [], s["ao"])
        ed = pd - s["real"] if pd >= 0 else 0
        ea = pa - s["real"] if pa >= 0 else 0
        print("  %2d   %6.1f   %2d   %+3d   %7.1f   %2d   %+3d"
              % (s["real"], s["domv"], pd, ed, s["ao"], pa, ea))
    ds = [judge(ta.get("do") or [], s["domv"]) - s["real"] for s in b["segs"]]
    as_ = [judge(ta.get("ao") or [], s["ao"]) - s["real"] for s in b["segs"]]
    print("\n  DO 最大误差 %+d 级    AO 最大误差 %+d 级"
          % (max(ds, key=abs), max(as_, key=abs)))


def main():
    args = [x for x in sys.argv[1:] if not x.startswith("--")]
    expect = 0
    for x in sys.argv[1:]:
        if x.startswith("--expect"):
            expect = int(x.split("=")[1]) if "=" in x else int(sys.argv[sys.argv.index(x) + 1])
    if not args:
        print(__doc__)
        return
    res = [report(p, expect) for p in args]
    res = [r for r in res if r]
    for i in range(len(res) - 1):
        cross(res[i], res[i + 1])


if __name__ == "__main__":
    main()
