# -*- coding: utf-8 -*-
"""
鱼缸水位检测器 —— 高频采样记录器（v3.0.0 三模式版）

用法:
    python tools/monitor.py <输出.csv> [时长秒] [采样间隔秒] [测试标签]

例:
    python tools/monitor.py 三模式测试.csv 900 0.25 "AODO-第1套"
    python tools/monitor.py 三模式测试.csv 900          # 标签留空

默认 600 秒 / 0.25 秒一次（4Hz）。Ctrl+C 可随时中断，已写入的行不会丢。
固件切模式后不用停脚本 —— 每行都带当时的模式，事后按 mode 列分组即可。

CSV 字段:
    t        相对开始时刻（秒）
    tag      测试标签（命令行第 4 个参数，方便区分第几套硬件/哪一轮）
    domv     DO 引脚电压（mV）
    ao       AO 引脚电压（mV）
    lv       固件按「当前模式」判定的水位等级 0~8
    wet      有水/缺水
    mode     判定模式  0=DO  1=AO  2=AODO
    modename 同上，文字形式
    auto     1 = 自动识别模式，0 = 用户手动选的
    dolv     同一时刻 DO 通道独立判出的等级（-1 = 无表）
    aolv     同一时刻 AO 通道独立判出的等级（-1 = 无表）
    aodolv   融合等级（两路平均）
    mis      1 = 两路相差 >= 2 级（硬件异常告警）
    lvon     DO 标定表是否有效
    lvonalt  AO 标定表是否有效
    aoon     AO 是否检测到接线
"""
import csv
import json
import os
import sys
import time
import urllib.request

import os
HOST = os.environ.get("WATERLEVEL_HOST", "http://waterlevel.local")   # 或设环境变量 WATERLEVEL_HOST
MODES = {0: "DO", 1: "AO", 2: "AODO"}


def read_status(timeout=4):
    with urllib.request.urlopen(HOST + "/api/status", timeout=timeout) as r:
        return json.loads(r.read().decode("utf-8"))


def snapshot_tables(d, t):
    """标定表快照 —— 分析时要用「当时的表」去反算等级，表变了必须记下来。"""
    return {
        "t": round(t, 2),
        "mode": int(d.get("lvsrc", 0) or 0),
        "do": list(d.get("lvtbl") or []),
        "ao": list(d.get("lvtblao") or []),
        "do_ok": 1 if d.get("lvon") else 0,
        "ao_ok": 1 if d.get("lvonalt") else 0,
        "dry": d.get("lvdry", 0),
        "full": d.get("lvfull", 0),
    }


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "水位采样.csv"
    dur = float(sys.argv[2]) if len(sys.argv) > 2 else 600.0
    gap = float(sys.argv[3]) if len(sys.argv) > 3 else 0.25
    tag = sys.argv[4] if len(sys.argv) > 4 else ""

    fields = ["t", "tag", "domv", "ao", "lv", "wet",
              "mode", "modename", "auto", "dolv", "aolv", "aodolv", "mis",
              "lvon", "lvonalt", "aoon"]
    t0 = time.time()
    n = 0
    errs = 0
    tbls = []          # 标定表变化快照

    with open(out, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(fields)
        f.flush()
        print("记录中 -> %s   %.0fs @ %.2fs   标签=%s" % (out, dur, gap, tag or "(无)"))
        while True:
            t = time.time() - t0
            if t > dur:
                break
            try:
                d = read_status()
                m = int(d.get("lvsrc", 0) or 0)

                snap = snapshot_tables(d, t)
                if not tbls or (snap["do"] != tbls[-1]["do"] or snap["ao"] != tbls[-1]["ao"]):
                    tbls.append(snap)

                w.writerow([
                    "%.2f" % t,
                    tag,
                    d.get("domv", 0),
                    d.get("ao", 0),
                    d.get("lv", 0),
                    1 if d.get("wet") else 0,
                    m,
                    MODES.get(m, "DO"),
                    1 if d.get("lvauto") else 0,
                    d.get("lvdolv", -1),
                    d.get("lvaolv", -1),
                    d.get("lvaodo", -1),
                    1 if d.get("lvmis") else 0,
                    1 if d.get("lvon") else 0,
                    1 if d.get("lvonalt") else 0,
                    d.get("aoon", 0),
                ])
                n += 1
                if n % 20 == 0:
                    f.flush()
                    print("  %6.1fs  [%s]  DO=%4dmV AO=%4dmV  lv=%d  DO判=%d AO判=%d 融合=%d%s"
                          % (t, MODES.get(m, "DO"), d.get("domv", 0), d.get("ao", 0),
                             d.get("lv", 0), d.get("lvdolv", -1), d.get("lvaolv", -1),
                             d.get("lvaodo", -1), "  !!互检不一致" if d.get("lvmis") else ""))
            except Exception as e:
                errs += 1
                if errs <= 3:
                    print("  ! 读取失败: %s" % e)
            time.sleep(gap)

    # 标定表快照落到旁边，analyze.py 靠它反算等级
    meta = {"csv": os.path.basename(out), "tag": tag, "host": HOST,
            "duration": round(time.time() - t0, 1), "samples": n, "tables": tbls}
    with open(out + ".meta.json", "w", encoding="utf-8") as mf:
        json.dump(meta, mf, ensure_ascii=False, indent=1)

    print("完成：%d 个样本，%d 次读取失败 -> %s" % (n, errs, out))
    print("      标定表快照 -> %s.meta.json（%d 个版本）" % (out, len(tbls)))


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\n已中断")
