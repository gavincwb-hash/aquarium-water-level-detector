// 内建 Web 控制台（Vue 3，单文件，全部在 PROGMEM 里，不依赖外网）
#pragma once
#include <Arduino.h>

static const char INDEX_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0a0f1a">
<title>水位检测器 · 控制台</title>
<style>
:root{
  --bg:#0a0f1a; --card:#111a2b; --card2:#0d1524; --line:#1e2b42;
  --txt:#e6edf7; --sub:#8ba0bd; --acc:#22d3ee;
  --wet:#22c55e; --dry:#f43f5e; --warn:#f59e0b;
}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
[v-cloak]{display:none}
body{
  margin:0;background:radial-gradient(1200px 600px at 20% -10%,#12233d 0%,var(--bg) 55%);
  color:var(--txt);font:15px/1.55 -apple-system,BlinkMacSystemFont,"Segoe UI","PingFang SC","Microsoft YaHei",sans-serif;
  min-height:100vh;padding:18px 16px 40px;
}
.wrap{max-width:1080px;margin:0 auto}
header{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap;margin-bottom:18px}
.brand{display:flex;align-items:center;gap:12px}
.dot{width:10px;height:10px;border-radius:50%;background:#475569;box-shadow:0 0 0 4px rgba(71,85,105,.18)}
.dot.ok{background:var(--wet);box-shadow:0 0 0 4px rgba(34,197,94,.18)}
.dot.bad{background:var(--dry);box-shadow:0 0 0 4px rgba(244,63,94,.18)}
h1{font-size:18px;margin:0;letter-spacing:.2px}
.brand p{margin:2px 0 0;font-size:12px;color:var(--sub);font-variant-numeric:tabular-nums}
.actions{display:flex;gap:8px;align-items:center}
.pill{font-size:12px;padding:5px 11px;border-radius:99px;border:1px solid var(--line);background:var(--card);color:var(--sub);white-space:nowrap}
.pill.good{color:#86efac;border-color:rgba(34,197,94,.35);background:rgba(34,197,94,.10)}
.pill.bad{color:#fda4af;border-color:rgba(244,63,94,.35);background:rgba(244,63,94,.10)}
button{
  font:inherit;font-size:13px;padding:7px 14px;border-radius:9px;cursor:pointer;
  border:1px solid var(--line);background:var(--card);color:var(--txt);transition:.15s;
}
button:hover{background:#17233a;border-color:#2b3d5c}
button:active{transform:translateY(1px)}
button.primary{background:var(--acc);border-color:var(--acc);color:#04222b;font-weight:600}
button.primary:hover{filter:brightness(1.08)}
button.green{background:rgba(34,197,94,.15);border-color:rgba(34,197,94,.45);color:#86efac}
button.red{background:rgba(244,63,94,.13);border-color:rgba(244,63,94,.42);color:#fda4af}
button:disabled{opacity:.5;cursor:not-allowed}
.card{background:var(--card);border:1px solid var(--line);border-radius:16px;padding:18px}
.hero{display:grid;grid-template-columns:200px 1fr;gap:26px;align-items:center;margin-bottom:14px}
@media(max-width:640px){.hero{grid-template-columns:1fr;gap:16px}}

.tank{position:relative;height:216px;border-radius:14px;overflow:hidden;
  background:linear-gradient(180deg,#0b1526,#0e1a2e);
  border:2px solid #24354f;box-shadow:inset 0 0 40px rgba(0,0,0,.5)}
.water{position:absolute;left:0;right:0;bottom:0;
  background:linear-gradient(180deg,rgba(56,189,248,.75),rgba(14,116,144,.85));
  transition:height .65s cubic-bezier(.4,0,.2,1)}
.water::before{content:"";position:absolute;left:0;right:0;top:-2px;height:4px;
  background:rgba(186,230,253,.95);border-radius:99px;box-shadow:0 0 14px rgba(56,189,248,.8)}
.probe{position:absolute;left:50%;transform:translateX(-50%);top:6%;width:16px;height:42%;z-index:2}
.probe .head{height:26px;border-radius:4px;background:#334155;border:1px solid #475569}
.probe .rod{display:flex;gap:4px;justify-content:center;height:calc(100% - 26px)}
.probe .rod i{display:block;width:5px;border-radius:2px;background:linear-gradient(180deg,#d6cba8,#a89b76)}
.warn{position:absolute;left:0;right:0;top:52%;border-top:1px dashed rgba(245,158,11,.85);z-index:3}
.warn span{position:absolute;right:6px;top:-16px;font-size:10px;color:#fbbf24;letter-spacing:.5px}
.tank .cap{position:absolute;left:8px;bottom:6px;font-size:10px;color:rgba(255,255,255,.45);z-index:4}

.tag{font-size:11px;letter-spacing:2px;color:var(--sub);text-transform:uppercase}
.big{font-size:46px;font-weight:800;line-height:1.1;margin:2px 0 4px;letter-spacing:-1px}
.wet .big{color:var(--wet)}
.dry .big{color:var(--dry)}
.sub{font-size:13px;color:var(--sub);font-variant-numeric:tabular-nums}
.bar{height:10px;border-radius:99px;background:#0a1220;border:1px solid var(--line);overflow:hidden;margin:16px 0 8px}
.bar i{display:block;height:100%;border-radius:99px;transition:width .6s ease,background .3s}
.wet .bar i{background:linear-gradient(90deg,#16a34a,#4ade80)}
.dry .bar i{background:linear-gradient(90deg,#be123c,#fb7185)}
.rowline{display:flex;justify-content:space-between;font-size:12px;color:var(--sub);font-variant-numeric:tabular-nums}

.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:14px;margin-bottom:14px}
.grid h3,section>h3{margin:0 0 12px;font-size:12px;letter-spacing:1.5px;color:var(--sub);text-transform:uppercase;font-weight:600}
.kv{display:flex;justify-content:space-between;gap:10px;padding:5px 0;font-size:13px;border-bottom:1px dashed rgba(30,43,66,.7)}
.kv:last-child{border:0}
.kv span{color:var(--sub)}
.kv b{font-weight:600;font-variant-numeric:tabular-nums;text-align:right}
.mono{font-family:ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;font-size:12px}

canvas{width:100%;height:150px;display:block}
.charthead{display:flex;justify-content:space-between;align-items:center;margin-bottom:10px}
.charthead h3{margin:0}
.legend{display:flex;gap:14px;font-size:11px;color:var(--sub)}
.legend i{display:inline-block;width:8px;height:8px;border-radius:2px;margin-right:5px;vertical-align:middle}

label{display:block;font-size:12px;color:var(--sub);margin:0 0 6px}
input[type=text],input[type=password],input[type=number],select{
  width:100%;padding:10px 12px;border-radius:10px;border:1px solid var(--line);
  background:#0a1220;color:var(--txt);font:inherit;font-size:14px;outline:none;
}
input:focus,select:focus{border-color:var(--acc);box-shadow:0 0 0 3px rgba(34,211,238,.12)}
.field{margin-bottom:12px}
.inline{display:flex;gap:10px;flex-wrap:wrap}
.inline>*{flex:1;min-width:110px}
input[type=file]{width:100%;font-size:13px;color:var(--sub)}
input[type=file]::file-selector-button{
  font:inherit;font-size:13px;padding:8px 14px;margin-right:12px;border-radius:9px;cursor:pointer;
  border:1px solid var(--line);background:var(--card2);color:var(--txt);
}
.progress{height:8px;border-radius:99px;background:#0a1220;border:1px solid var(--line);overflow:hidden;margin-top:12px}
.progress i{display:block;height:100%;background:linear-gradient(90deg,#0891b2,#22d3ee);transition:width .2s}
.msg{font-size:12px;color:var(--sub);margin-top:8px;min-height:18px}
.msg.err{color:#fda4af}
.msg.ok{color:#86efac}
.hint{font-size:12px;color:var(--sub);margin-top:10px;line-height:1.75}
code{background:#0a1220;border:1px solid var(--line);border-radius:5px;padding:1px 6px;font-size:12px}
.note{background:rgba(245,158,11,.08);border:1px solid rgba(245,158,11,.28);border-radius:12px;padding:12px 14px;font-size:12px;color:#fcd34d;line-height:1.75;margin-top:12px}
.note b{color:#fbbf24}
footer{text-align:center;font-size:11px;color:#475569;margin-top:26px}
.lvbar{display:flex;gap:4px;margin:14px 0 2px}
.lvbar i{flex:1;height:16px;border-radius:4px;transition:background .3s}
.lvtable{width:100%;border-collapse:collapse;margin:10px 0 4px;font-size:12.5px}
.lvtable th,.lvtable td{padding:5px 8px;border-bottom:1px solid rgba(30,43,66,.9);text-align:left}
.lvtable th{color:var(--sub);font-weight:600;font-size:11px;letter-spacing:.5px}
.lvtable tr.cur td{background:rgba(34,211,238,.10);color:#67e8f9}
.c3{margin:6px 0 2px}
.c3row{display:flex;align-items:center;gap:10px;padding:9px 10px;border-radius:8px;
  border:1px solid rgba(34,211,238,.14);margin-bottom:7px;background:rgba(34,211,238,.03)}
.c3row.done{border-color:rgba(74,222,128,.45);background:rgba(74,222,128,.07)}
.c3n{width:20px;text-align:center;color:#67e8f9;font-size:15px;flex:none}
.c3row.done .c3n{color:#86efac}
.c3t{flex:1;min-width:0;line-height:1.45}
.c3t b{font-size:13.5px;color:#e2e8f0}
.c3t span{display:block;font-size:12px;color:#8ba0bd}
.c3v{font-family:ui-monospace,Menlo,Consolas,monospace;font-size:12.5px;
  color:#8ba0bd;white-space:nowrap;flex:none}
.c3row.done .c3v{color:#86efac}
.c3row button{width:74px;flex:none}
.c3prog{font-size:12.5px;color:#8ba0bd;margin:4px 0 2px}
.lv2p{border:1px solid rgba(34,211,238,.30);background:rgba(34,211,238,.06);
  border-radius:12px;padding:12px 14px;margin:14px 0 6px}
.lv2p h4{margin:0 0 8px;font-size:13px;color:#67e8f9;font-weight:600}
.lv2p h4 em{font-style:normal;font-weight:400;color:var(--sub);font-size:11.5px;margin-left:8px}
.lv2p .endp{display:flex;justify-content:space-between;font-size:12px;
  color:var(--sub);padding:3px 0;font-variant-numeric:tabular-nums}
.lv2p .endp b{color:var(--txt);font-family:ui-monospace,Menlo,Consolas,monospace}
.inline button:disabled{opacity:.38;cursor:not-allowed}
.srcbar{display:flex;gap:8px;margin:8px 0 12px}
.srcbar button{flex:1;padding:8px 10px;font-size:12.5px}
.modebar{display:flex;gap:6px;margin:10px 0 12px}
.modebar button{flex:1;padding:9px 4px;font-size:12.5px}
.modebar button.on{background:rgba(34,211,238,.16);border-color:rgba(34,211,238,.55);
  color:#67e8f9;font-weight:600}
.tabs{display:flex;gap:6px;margin:6px 0 8px}
.tabs button{padding:5px 16px;font-size:12px}
.tabs button.on{background:rgba(34,211,238,.16);border-color:rgba(34,211,238,.55);color:#67e8f9}
.lvbtns{display:grid;grid-template-columns:repeat(5,1fr);gap:8px;margin-top:12px}
.lvbtns button{padding:8px 4px;font-size:13px}
</style>
</head>
<body>
<div class="wrap" id="app" v-cloak>

  <header>
    <div class="brand">
      <div class="dot" :class="connected?'ok':'bad'"></div>
      <div>
        <h1>鱼缸水位检测器</h1>
        <p>{{ s ? s.chip : '连接中' }} · {{ s ? s.ip : '—' }} · {{ s ? s.host : '' }}.local</p>
      </div>
    </div>
    <div class="actions">
      <span class="pill" :class="wifiClass">{{ wifiText }}</span>
      <button @click="reboot">重启</button>
    </div>
  </header>

  <!-- ========== 主状态 ========== -->
  <section class="card hero" :class="lv>0?'wet':'dry'">
    <div class="tank">
      <div class="water" :style="{height:waterH+'%'}"></div>
      <div class="probe"><div class="head"></div><div class="rod"><i></i><i></i></div></div>
      <div class="warn" v-if="!lvon"><span>警戒水位</span></div>
      <div class="cap">探针尖端 = 1 级</div>
    </div>
    <div>
      <div class="tag">当前状态 · 板载灯 {{ lv>0 ? '绿色' : '红色' }}</div>
      <div class="big">{{ lvon ? (lv>0 ? lv + ' 级' : '缺水') : (wet ? '有水' : '缺水') }}</div>
      <div class="sub">
        DO = <b>{{ s ? s.domv : '—' }} mV</b> ·
        {{ lvon ? ('8 级标定 · 第 ' + lv + ' 档') : '未标定，二值判定' }}
      </div>
      <div class="lvbar">
        <i v-for="n in 8" :key="n" :style="{background: lv>=n ? lvColor : 'rgba(30,43,66,.9)'}"></i>
      </div>
      <div class="rowline" style="margin-top:10px">
        <span>{{ lvon ? '水位等级' : '水位指示（开关量）' }}</span>
        <b>{{ lvon ? lv + ' / 8' : level + '%' }}</b>
      </div>
      <div class="rowline" style="margin-top:6px" v-if="aoon">
        <span>尖端以上水深</span><b>{{ s ? s.mm : 0 }} mm / {{ s ? s.span : 0 }} mm</b>
      </div>
      <div class="rowline" style="margin-top:6px">
        <span>状态已保持</span><b>{{ dur(s ? s.since : 0) }}</b>
      </div>
    </div>
  </section>

  <!-- ========== 数据卡 ========== -->
  <section class="grid">
    <div class="card">
      <h3>网络</h3>
      <div class="kv"><span>模式</span><b>{{ s ? (s.mode==='ap'?'AP 热点':'STA 已连接') : '—' }}</b></div>
      <div class="kv"><span>SSID</span><b class="mono">{{ s ? s.ssid : '—' }}</b></div>
      <div class="kv"><span>IP</span><b class="mono">{{ s ? s.ip : '—' }}</b></div>
      <div class="kv"><span>信号</span><b>{{ s && s.rssi ? s.rssi+' dBm' : '—' }}</b></div>
      <div class="kv"><span>OTA</span><b style="color:#86efac">就绪</b></div>
    </div>

    <div class="card">
      <h3>板载信息</h3>
      <div class="kv"><span>固件</span><b class="mono">{{ s ? s.fw : '—' }}</b></div>
      <div class="kv"><span>芯片</span><b class="mono">{{ s ? s.chip : '—' }}</b></div>
      <div class="kv"><span>MAC</span><b class="mono">{{ s ? s.mac : '—' }}</b></div>
      <div class="kv"><span>Flash</span><b>{{ s ? (s.flash/1048576).toFixed(0)+' MB' : '—' }}</b></div>
      <div class="kv"><span>空闲堆</span><b>{{ s ? (s.heap/1024).toFixed(0)+' KB' : '—' }}</b></div>
      <div class="kv"><span>运行时长</span><b>{{ s ? dur(s.up) : '—' }}</b></div>
    </div>

    <div class="card">
      <h3>探针统计</h3>
      <div class="kv"><span>状态翻转</span><b>{{ s ? s.tr : '—' }} 次</b></div>
      <div class="kv"><span>累计有水</span><b>{{ s ? dur(s.wet_s) : '—' }}</b></div>
      <div class="kv"><span>累计缺水</span><b>{{ s ? dur(s.dry_s) : '—' }}</b></div>
      <div class="kv"><span>AO 电压</span><b class="mono">{{ aoon && s ? s.ao+' mV' : '未接线' }}</b></div>
      <div class="kv"><span>测量模式</span><b>{{ aoon ? '模拟量（连续）' : '开关量（0/100）' }}</b></div>
    </div>
  </section>

  <!-- ========== 图表 ========== -->
  <section class="card" style="margin-bottom:14px">
    <div class="charthead">
      <h3>最近 60 秒 · 水位等级</h3>
      <div class="legend">
        <span><i style="background:#22d3ee"></i>等级 0~8</span>
        <span><i style="background:#f43f5e"></i>缺水段</span>
        <span v-if="aoon"><i style="background:#a78bfa"></i>AO 电压</span>
        <span><i style="background:#f59e0b"></i>{{ lvmodeName }}</span>
        <button style="padding:3px 10px;font-size:11.5px" @click="exportCsv">导出 CSV</button>
      </div>
    </div>
    <canvas ref="cv"></canvas>
  </section>

  <!-- ========== 8 级水位标定 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>8 级水位标定</h3>
    <div class="kv"><span>判定模式</span>
      <b :style="{color: lvmodeColor}">{{ lvmodeName }}<span v-if="lvauto"
        style="color:var(--sub);font-weight:400"> · 自动</span></b></div>
    <div class="kv"><span>当前等级</span>
      <b class="mono" :style="{color: lvon ? '#67e8f9' : '#fbbf24'}">
        {{ lvon ? (lv + ' / 8') : '未标定，退回二值' }}</b></div>
    <div class="kv"><span>实时电压</span>
      <b class="mono">DO {{ s ? s.domv : '—' }} / AO {{ s ? s.ao : '—' }} mV</b></div>

    <div class="modebar">
      <button :class="{on: lvsrc===0}" @click="setLvSrc(0)">DO 模式</button>
      <button :class="{on: lvsrc===1}" @click="setLvSrc(1)">AO 模式</button>
      <button :class="{on: lvsrc===2}" @click="setLvSrc(2)">AODO 模式</button>
      <button :class="{on: lvauto}" @click="setLvAuto">自动</button>
    </div>

    <div class="kv"><span>三路判定</span>
      <b :style="{color: lvmis ? '#fda4af' : '#86efac'}">
        DO {{ lvdolv < 0 ? '—' : lvdolv }} · AO {{ lvaolv < 0 ? '—' : lvaolv }} ·
        融合 {{ lvaodo < 0 ? '—' : lvaodo }}<span v-if="lvmis">（差 {{ lvgap }} 级）</span>
      </b></div>
    <div class="note warn" v-if="lvover" style="margin-top:0">
      <b>超量程：</b>当前电压 {{ s.domv }} mV 已超过标定表里的 8 级点
      {{ lvTbl.length ? lvTbl[8] : '-' }} mV（多 {{ s.lvovery }} mV）。
      这张表是按<b>更小量程</b>的硬件标的，这套硬件还没到真正满水就顶格了。
      <b>继续加水到水面真正碰到金属顶端</b>，固件会把满水点自动往上推；
      或者点「开始新校准」手动标一次。
    </div>

    <div class="note warn" v-if="lvopen" style="margin-top:0">
      <b>检测到引脚读数贴到电源轨（&lt;50mV 或 &gt;3200mV）。</b>
      这是接线断开 / 插头松了 / 模块没供电的特征，<b>不是探针故障</b>。
      检查 DO(GPIO4) 和 AO(GPIO5) 两根线，插好后告警会自动消失。
    </div>
    <div class="note warn" v-if="lvmis && !lvopen" style="margin-top:0">
      <b>两路相差 {{ lvgap }} 级。</b> 正常应在 1 级以内。查一下：探针是不是接触不良、
      模块有没有坏、AO 或 DO 的线松了没有。水面波动也会短暂触发，持续超过 30 秒才需要处理。
    </div>
    <div class="msg" :class="lvSrcMsgType">{{ lvSrcMsg }}</div>

    <div class="tabs">
      <button :class="{on: lvTab===0}" @click="lvTab=0">DO 表</button>
      <button :class="{on: lvTab===1}" @click="lvTab=1">AO 表</button>
    </div>
    <table class="lvtable">
      <thead><tr><th>等级</th><th>标定电压</th><th>分界</th><th>来源</th></tr></thead>
      <tbody>
        <tr v-for="i in 9" :key="i" :class="{cur: (i-1)===lv}">
          <td>{{ i-1===0 ? '缺水' : (i-1)+' 级' }}</td>
          <td class="mono">{{ lvTbl[i-1] != null ? lvTbl[i-1]+' mV' : '—' }}</td>
          <td class="mono">{{ i-1===8 ? '—' : lvTh(i-1)+' mV' }}</td>
          <td><span :style="{color: lvMarked(i-1) ? '#86efac' : '#8ba0bd'}">
            {{ lvMarked(i-1) ? '实测' : '推算' }}</span></td>
        </tr>
      </tbody>
    </table>

    <div class="lv2p">
      <h4>快速校准<em>只作用于 DO 表；换模块 / 换探针用这个</em></h4>
      <div class="c3">
        <div class="c3row" :class="{done: lvMarked(0)}">
          <b class="c3n">①</b>
          <div class="c3t"><b>完全离水</b>
            <span>探针整根拿出水面，等 5 秒读数不动</span></div>
          <b class="c3v">{{ lvMarked(0) ? lvTbl[0] + ' mV' : '未标' }}</b>
          <button @click="lvSet(0)">标定</button>
        </div>
        <div class="c3row" :class="{done: lvMarked(1)}">
          <b class="c3n">②</b>
          <div class="c3t"><b>刚接触水（1 级）</b>
            <span>水面刚好碰到探针最低端、还没淹过第一条线</span></div>
          <b class="c3v">{{ lvMarked(1) ? lvTbl[1] + ' mV' : '未标' }}</b>
          <button @click="lvSet(1)">标定</button>
        </div>
        <div class="c3row" :class="{done: lvMarked(8)}">
          <b class="c3n">③</b>
          <div class="c3t"><b>满水（8 级）</b>
            <span>水面到最上面那条线</span></div>
          <b class="c3v">{{ lvMarked(8) ? lvTbl[8] + ' mV' : '未标' }}</b>
          <button @click="lvSet(8)">标定</button>
        </div>
      </div>
      <div class="c3prog">
        已完成 <b :style="{color: calDone>=2 ? '#86efac' : '#fbbf24'}">{{ calDone }}/3</b>
        <span v-if="calDone<2">　—— ① 和 ③ 是必标项，② 强烈建议</span>
        <span v-else-if="calDone===2">　—— 表已生效；补标 ② 会更准</span>
        <span v-else>　—— 三点齐全</span>
      </div>
      <div class="msg" :class="lv2pType">{{ lv2pMsg }}</div>

      <div style="border-top:1px solid rgba(34,211,238,.20);margin:14px 0 10px"></div>

      <div class="endp"><span>观测到的最低（稳定 10 秒）</span>
        <b :style="{color: obsminok ? '#86efac' : '#8ba0bd'}">
          {{ obsminok ? s.obsmin + ' mV' : '还没观测到' }}</b></div>
      <div class="endp"><span>观测到的最高（稳定 10 秒）</span>
        <b :style="{color: obsmaxok ? '#86efac' : '#8ba0bd'}">
          {{ obsmaxok ? s.obsmax + ' mV' : '还没观测到' }}</b></div>
      <div class="inline" style="margin-top:8px">
        <button :disabled="!obsready" @click="lvObs">用观测端点校准</button>
        <button @click="toggleAutoEp" :class="{primary: lvautoep}">
          {{ lvautoep ? '自动端点：开' : '自动端点：关' }}</button>
      </div>
      <div class="msg" :class="lvObsType">{{ lvObsMsg }}</div>
      <div class="note" style="margin-top:8px">
        水位在最低、最高各停 <b>10 秒</b>，固件就会认出这两个端点。
        「自动端点」开着时<b>只修超出旧表范围的那一端</b>：观测最高超过表里 8 级点就往上推满水点，
        观测最低低于表里缺水点就往下推缺水点，没超的那端不动。
        所以换新硬件后<b>从缺水一路加到真正满水</b>（中途看到 8 级也别停），表会一步步跟上。
      </div>
    </div>

    <div class="lvbtns">
      <button @click="lvSet(0)">缺水</button>
      <button v-for="k in 8" :key="k" @click="lvSet(k)">{{ k }} 级</button>
    </div>
    <div class="msg" :class="lvMsgType">{{ lvMsg }}</div>

    <div class="note">
      <b>标定方法：</b>点「开始新校准」清空标记，然后水面停在某一级横线，<b>等 10 秒</b>，
      再点对应按钮。表格「来源」列会显示每级是<b>实测</b>还是<b>推算</b>。<br>
      <b>不用九级全标</b>：标到 2 级以上，剩下的按四套硬件的实测曲线形状自动补全。
      想让误差最小就标 <b>缺水 + 8 级 + 中间任意一级</b>，三点就够。<br>
      <b>点一次会同时记下 DO 和 AO 两个通道</b>，所以一趟 1→8 的浇水就能把两张表一起喂满。<br>
      <b>三种模式：</b><b>DO</b> 只看数字脚；<b>AO</b> 只看模拟脚；<b>AODO</b> 两路各判一次再取平均，
      并且要求连续两次结果一致才切级（代替电压迟滞，抗水面抖动更稳）。<br>
      <b>换硬件时</b>不用重标九个点：空箱点一次、满水点一次，DO 表按原曲线形状等比缩放。
    </div>
    <div class="inline" style="margin-top:10px">
      <button class="primary" @click="lvMark">开始新校准</button>
      <button class="red" @click="lvClear">恢复出厂 DO 表</button>
      <button class="red" @click="lvClearAo">清空 AO 表</button>
      <button @click="poll">刷新读数</button>
    </div>
  </section>

  <!-- ========== 水位校准 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>水位校准（连续水位模式）</h3>

    <div class="kv"><span>AO 引脚（GPIO5）</span>
      <b :style="{color: aoon ? '#86efac' : '#fda4af'}">{{ aoon ? '已启用' : '未启用' }}</b></div>
    <div class="kv"><span>当前 AO 电压</span><b class="mono">{{ s ? s.ao : 0 }} mV</b></div>
    <div class="kv"><span>0% 校准点（离水）</span><b class="mono">{{ s && s.caldry ? s.caldry+' mV' : '未校准' }}</b></div>
    <div class="kv"><span>100% 校准点（全浸）</span><b class="mono">{{ s && s.calwet ? s.calwet+' mV' : '未校准' }}</b></div>

    <div class="inline" style="margin-top:14px">
      <button class="red"  @click="calib('dry')">把当前记为 0%（探针离水）</button>
      <button class="green" @click="calib('wet')">把当前记为 100%（探针全浸）</button>
    </div>
    <div class="inline" style="margin-top:10px">
      <button @click="toggleAo">{{ aoon ? '关闭模拟量模式' : '启用模拟量模式' }}</button>
      <button @click="calib('clear')">清除校准</button>
    </div>
    <div class="inline" style="margin-top:10px;align-items:flex-end">
      <div class="field" style="margin:0">
        <label>镀镍条有效长度（mm）</label>
        <input type="number" v-model.number="spanVal" min="5" max="500">
      </div>
      <button style="flex:0 0 120px" @click="saveSpan">保存长度</button>
    </div>

    <div class="note">
      <b>探针上的小孔不是 7 个电极。</b>
      那两条镀镍条上的圆点是冲孔，整条金属是<b>一个</b>电极，另一条是第二个电极。
      真正决定读数的是「两条金属被水淹了多长」——淹得越长，水的导电面积越大，电阻越小。
      <br><br>
      模块把这段电阻变成电压从 <code>AO</code> 输出，所以只要多接一根线
      <code>AO → GPIO5</code>，就能读出连续水位；只接 <code>DO</code> 就只有「有水 / 缺水」两档。
      <br><br>
      校准方法：探针拿在手里离水 → 点「0%」；把两条金属整根按进水里 → 点「100%」。两点定完，百分比就准了。
    </div>
    <div class="msg" :class="calMsgType">{{ calMsg }}</div>
  </section>

  <!-- ========== 软阈值校准 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>软阈值校准（推荐）</h3>
    <div class="kv"><span>当前 DO 引脚电压</span><b class="mono">{{ s ? s.domv : '—' }} mV</b></div>
    <div class="kv"><span>干燥时记录的电压</span><b class="mono">{{ s && s.smdry>0 ? s.smdry+' mV' : '未记录' }}</b></div>
    <div class="kv"><span>浸水时记录的电压</span><b class="mono">{{ s && s.smwet>0 ? s.smwet+' mV' : '未记录' }}</b></div>
    <div class="kv"><span>判定阈值</span><b class="mono" style="color:#fbbf24">{{ s ? s.smth : '—' }} mV</b></div>
    <div class="kv"><span>判断方式</span>
      <b :style="{color: soft ? '#86efac' : '#94a3b8'}">{{ soft ? '模拟电压阈值（绕开电位器）' : '数字电平（DO）' }}</b></div>

    <div class="inline" style="margin-top:14px">
      <button class="red" @click="softLearn('smdry')">此刻探针干燥 → 记录</button>
      <button class="green" @click="softLearn('smwet')">此刻探针浸水 → 记录</button>
    </div>
    <div class="inline" style="margin-top:10px">
      <button @click="toggleSoft">{{ soft ? '切回数字电平模式' : '启用软阈值模式' }}</button>
      <button @click="clearSoft">清除记录</button>
    </div>

    <div class="msg" :class="softMsgType">{{ softMsg }}</div>

    <div class="note">
      <b>为什么需要这个：</b> 比较器输出可能卡在临界区，既不是 0V 也不是 3.3V
      （本模块实测：干燥约 572mV、浸水约 847mV）。这种中间电压数字口一律读成低电平，
      所以「探针放不放水里都一样」。软阈值直接读这个电压做判断，<b>电位器完全不用调</b>。
    </div>
    <div class="hint">
      玩法：探针在空气里 → 点左边；把两条镀镍条按进水里 → 点右边。阈值自动取两者中值。
    </div>
  </section>

  <!-- ========== 供电方案 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>供电方案（自动识别）</h3>
    <div class="kv"><span>识别到的接线</span>
      <b :style="{color: pwrwire ? '#86efac' : (s && s.pwrft ? '#f87171' : '#fbbf24')}">{{ wireText }}</b></div>
    <div class="kv"><span>控制脚</span>
      <b class="mono">{{ pwrwire && s ? ('GPIO' + s.pwrpin) : '—（VCC 直连 3V3）' }}</b></div>
    <div class="kv"><span>当前模式</span>
      <b :style="{color: pwr ? '#86efac' : '#94a3b8'}">{{ pwr && s ? ('间歇 · 每 ' + fmtSec(s.pwrsec) + ' 检测一次') : '常电 · 24 小时持续通电' }}</b></div>
    <div class="kv"><span>下次检测</span>
      <b class="mono">{{ pwr && s ? (s.pwrleft >= 0 ? s.pwrleft + ' 秒后' : '即将') : '—' }}</b></div>
    <div class="kv"><span>上次检测</span>
      <b class="mono">{{ s && s.pwrlast > 0 ? s.pwrlast + ' 秒前' : '—' }}</b></div>

    <div class="inline" style="margin-top:14px">
      <button @click="setPwr(300)" :disabled="!pwrwire">5 分钟</button>
      <button @click="setPwr(1800)" :disabled="!pwrwire">30 分钟</button>
      <button @click="setPwr(3600)" :disabled="!pwrwire">1 小时</button>
    </div>
    <div class="inline" style="margin-top:10px">
      <button @click="setPwr(21600)" :disabled="!pwrwire">6 小时</button>
      <button @click="setPwr(86400)" :disabled="!pwrwire">1 天</button>
      <button v-if="pwr" class="red" @click="pwrOff">关闭（恢复常电）</button>
    </div>

    <div class="inline" style="margin-top:10px">
      <select v-model.number="pinSel">
        <option v-for="g in pinOpts" :key="g" :value="g">VCC 接在 GPIO{{ g }}</option>
      </select>
      <button @click="setPin" style="flex:0 0 96px">指定</button>
      <button @click="redetect" style="flex:0 0 118px">重新识别</button>
    </div>

    <div class="msg" :class="pwrMsgType">{{ pwrMsg }}</div>

    <div class="note" v-if="pwrwire">
      <b>可断电接法：VCC → GPIO{{ s ? s.pwrpin : 6 }}。</b>
      固件只在检测的那约 150ms 内给模块通电，其余时间探针完全不带电。
      想改回常电，把 <code>VCC</code> 接回 <code>3V3</code> 后点「重新识别」——<b>不用重新刷固件</b>。
    </div>
    <div class="note" v-else-if="s && s.pwrft">
      <b>没识别到供电。</b> 模块可能一点电都没有：检查 <code>VCC</code>（最下面那根）和
      <code>GND</code>（倒数第二根）是否插到底，或换两根新杜邦线。接好后点「重新识别」。
    </div>
    <div class="note" v-else>
      <b>当前是常电接法：VCC → 3V3。</b> 水位能正常检测，但模块无法断电。
      想让探针不长期带电，把 <code>VCC</code> 从 <code>3V3</code> 改接到 <code>GPIO6</code>
      （丝印 <code>6</code>，左排第 8 个），再点「重新识别」——<b>不用重新刷固件</b>。
    </div>

    <div class="hint">
      两种接法共用同一份固件，开机自动判断，换接法不必重刷。
      直流电解的腐蚀量与通电时间成正比：每小时检测一次，探针带电占比约 0.004%，
      镀镍条寿命可延长数千倍，代价是水位报警最多延迟一个检测间隔。
    </div>
  </section>

  <!-- ========== 探针极性 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>探针极性校准</h3>
    <div class="kv"><span>当前 DO 电平</span><b class="mono">{{ s ? s.raw : '—' }}</b></div>
    <div class="kv"><span>离水时记录的电平</span><b class="mono">{{ s && s.pdry>=0 ? s.pdry : '未记录' }}</b></div>
    <div class="kv"><span>浸水时记录的电平</span><b class="mono">{{ s && s.pwet>=0 ? s.pwet : '未记录' }}</b></div>
    <div class="kv"><span>判定方式</span>
      <b :style="{color: inv ? '#fbbf24' : '#86efac'}">{{ inv ? '浸水=高电平（本模块实测）' : '浸水=低电平（文档默认）' }}</b></div>

    <div class="inline" style="margin-top:14px">
      <button class="red" @click="polarLearn('polardry')">此刻探针离水 → 记录</button>
      <button class="green" @click="polarLearn('polarwet')">此刻探针浸水 → 记录</button>
    </div>
    <div class="inline" style="margin-top:10px">
      <button @click="toggleInvert">{{ inv ? '关掉反转' : '手动反转极性' }}</button>
      <button @click="clearPolar">清除记录</button>
    </div>

    <div class="msg" :class="polarMsgType">{{ polarMsg }}</div>

    <div class="note" v-if="polarConflict">
      <b>两次记录的电平一样，说明探针根本没有切换。</b>
      这不是软件能修的，按顺序查：<br>
      ① 蓝色电位器是不是拧到一头了 —— 反拧半圈再点一次；<br>
      ② 探针那根 2 芯线有没有插进模块左侧的端子；<br>
      ③ 两条镀镍条是不是碰在一起了（夹子夹到金属了）。
    </div>
    <div class="hint" v-else>
      玩法：探针拿在空中 → 点左边那个；把两条镀镍条整根按进水里 → 点右边那个。
      两次电平不一样，固件就自动记住「哪种电平算有水」，以后不用再管。
    </div>
  </section>

  <!-- ========== 硬件自检 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>硬件自检</h3>
    <div class="inline">
      <button class="green" @click="led(0,255,0)">板载灯 绿</button>
      <button class="red"   @click="led(255,0,0)">板载灯 红</button>
      <button @click="led(0,120,255)">板载灯 蓝</button>
      <button @click="led(0,0,0)">熄灭</button>
      <button @click="flash()">闪三下</button>
    </div>
    <div class="hint">
      默认规则：<b style="color:#86efac">有水 = 绿色常亮</b>，<b style="color:#fda4af">缺水 = 红色常亮</b>。<br>
      把探针从水里拿出来再放回去，上面的状态应该跟着切换、翻转次数 +1，板载灯在红/绿之间切换。<br>
      不切换就去拧模块上的蓝色电位器，直到出现「入水切换、出水复位」。
    </div>
  </section>

  <!-- ========== WiFi 设置 ========== -->
  <section class="card" style="margin-bottom:14px">
    <h3>WiFi 设置</h3>
    <div class="field">
      <label>扫描到的网络</label>
      <div class="inline">
        <select v-model="wifiForm.ssid">
          <option value="">— 选择或手动输入 —</option>
          <option v-for="n in nets" :key="n.s" :value="n.s">{{ n.s }} ({{ n.r }} dBm)</option>
        </select>
        <button @click="scan" :disabled="scanning" style="flex:0 0 110px">{{ scanning ? '扫描中…' : '扫描' }}</button>
      </div>
    </div>
    <div class="inline">
      <div class="field"><label>SSID</label><input type="text" v-model="wifiForm.ssid" placeholder="WiFi 名称"></div>
      <div class="field"><label>密码</label><input type="password" v-model="wifiForm.pass" placeholder="WiFi 密码"></div>
    </div>
    <button class="primary" @click="saveWifi">保存并重启</button>
    <div class="msg" :class="wifiMsgType">{{ wifiMsg }}</div>
  </section>

  <!-- ========== OTA ========== -->
  <section class="card">
    <h3>固件升级（OTA）</h3>
    <div class="field">
      <label>选择 firmware.bin</label>
      <input type="file" accept=".bin" @change="pick">
    </div>
    <button class="primary" @click="upload" :disabled="up.busy || !up.file">开始上传</button>
    <div class="progress" v-if="up.busy || up.pct"><i :style="{width:up.pct+'%'}"></i></div>
    <div class="msg" :class="up.cls">{{ up.msg }}</div>
    <div class="hint">
      浏览器上传走 <code>POST /update</code>，不需要连 USB。<br>
      命令行也行：<code>pio run -e ota -t upload</code>，目标 <code>{{ s ? s.host : 'waterlevel' }}.local</code>。
    </div>
  </section>

  <footer>
    ESP32-S3 SuperMini · LM393 / HW-080 · 固件 {{ s ? s.fw : '' }}
  </footer>
</div>

<script src="/vue.js"></script>
<script>
if(!window.Vue){
  document.body.innerHTML='<div style="padding:40px;color:#fda4af;font-family:sans-serif">Vue 资源加载失败，请刷新页面。</div>';
}
else Vue.createApp({
  data(){return{
    s:null, hist:{t:[],w:[],ao:[],lv:[],md:[],dl:[],al:[]}, connected:false,
    nets:[], scanning:false,
    wifiForm:{ssid:'',pass:''}, wifiMsg:'', wifiMsgType:'',
    calMsg:'', calMsgType:'', spanVal:40,
    polarMsg:'', polarMsgType:'',
    softMsg:'', softMsgType:'',
    pwrMsg:'', pwrMsgType:'', pinSel:6, pinOpts:[6,7,8,9,10,11,12,13],
    lvMsg:'', lvMsgType:'',
    lv2pMsg:'', lv2pType:'', lvSrcMsg:'', lvSrcMsgType:'', lvTab:0,
    lvObsMsg:'', lvObsType:'',
    up:{busy:false,pct:0,msg:'',cls:'',file:null}
  }},
  computed:{
    wet(){ return !!(this.s && this.s.wet); },
    aoon(){ return !!(this.s && this.s.aoon); },
    inv(){ return !!(this.s && this.s.inv); },
    soft(){ return !!(this.s && this.s.soft); },
    pwr(){ return !!(this.s && this.s.pwr); },
    lv(){ return this.s ? (this.s.lv||0) : 0; },
    lvon(){ return !!(this.s && this.s.lvon); },
    lvsrc(){ return this.s ? (this.s.lvsrc || 0) : 0; },
    lvauto(){ return !!(this.s && this.s.lvauto); },
    lvmodeName(){ return ['DO 模式','AO 模式','AODO 模式'][this.lvsrc] || 'DO 模式'; },
    lvmodeColor(){ return this.lvsrc===2 ? '#a78bfa' : (this.lvsrc===1 ? '#67e8f9' : '#86efac'); },
    lvmis(){ return !!(this.s && this.s.lvmis); },
    lvdolv(){ return (this.s && this.s.lvdolv != null) ? this.s.lvdolv : -1; },
    lvaolv(){ return (this.s && this.s.lvaolv != null) ? this.s.lvaolv : -1; },
    lvaodo(){ return (this.s && this.s.lvaodo != null) ? this.s.lvaodo : -1; },
    lvonalt(){ return !!(this.s && this.s.lvonalt); },
    lvmark(){ return this.s ? (this.s.lvmark || 0) : 0; },
    lvopen(){ return !!(this.s && this.s.lvopen); },
    lvautoep(){ return !!(this.s && this.s.lvautoep); },
    obsminok(){ return !!(this.s && this.s.obsminok); },
    obsmaxok(){ return !!(this.s && this.s.obsmaxok); },
    lvover(){ return !!(this.s && this.s.lvover); },
    calDone(){
      if(!this.s) return 0;
      return (this.lvMarked(0) ? 1 : 0) + (this.lvMarked(1) ? 1 : 0)
           + (this.lvMarked(8) ? 1 : 0);
    },
    obsready(){ return this.obsminok && this.obsmaxok && this.s
                && (this.s.obsmax - this.s.obsmin > 40); },
    lvgap(){ return this.s ? Math.abs((this.s.lvdolv||0) - (this.s.lvaolv||0)) : 0; },
    lvTbl(){
      if(!this.s) return [];
      return (this.lvTab===1 ? (this.s.lvtblao || []) : (this.s.lvtbl || []));
    },
    lvColor(){ return this.lv<=2 ? '#f97316' : (this.lv<=5 ? '#eab308' : '#22c55e'); },
    pwrwire(){ return !!(this.s && this.s.pwrwire); },
    wireText(){
      if(!this.s) return '识别中…';
      if(this.s.pwrft) return '未识别到供电（检查 VCC/GND）';
      return this.s.pwrwire ? 'VCC → GPIO（可断电）' : 'VCC → 3V3（常电）';
    },
    polarConflict(){ return !!(this.s && this.s.pdry>=0 && this.s.pwet>=0 && this.s.pdry===this.s.pwet); },
    level(){ return this.s ? this.s.lvl : 0; },
    waterH(){
      if(this.lvon) return 26 + this.lv * 7;         // 0 级=26%，8 级=82%
      if(this.aoon) return 48 + this.level * 0.30;   // 0% 时水面正好在尖端
      return this.wet ? 76 : 30;
    },
    wifiText(){
      if(!this.s) return '连接中';
      if(this.s.mode==='ap') return 'AP 热点模式';
      const r=this.s.rssi;
      if(!r) return '已连接';
      if(r>-60) return '信号极佳';
      if(r>-70) return '信号良好';
      if(r>-80) return '信号一般';
      return '信号较弱';
    },
    wifiClass(){
      if(!this.s) return '';
      if(this.s.mode==='ap') return 'bad';
      return (this.s.rssi||-99) > -75 ? 'good' : 'bad';
    }
  },
  watch:{
    's.span'(v){ if(v) this.spanVal = v; },
    's.pwrpin'(v){ if(v) this.pinSel = v; }
  },
  methods:{
    dur(sec){
      sec=Math.floor(sec||0);
      if(sec<60) return sec+' 秒';
      if(sec<3600) return Math.floor(sec/60)+' 分 '+(sec%60)+' 秒';
      if(sec<86400) return Math.floor(sec/3600)+' 时 '+Math.floor(sec%3600/60)+' 分';
      return Math.floor(sec/86400)+' 天 '+Math.floor(sec%86400/3600)+' 时';
    },
    async poll(){
      try{
        const r=await fetch('/api/status',{cache:'no-store'});
        this.s=await r.json(); this.connected=true;
      }catch(e){ this.connected=false; }
    },
    async pollHist(){
      try{
        const r=await fetch('/api/history',{cache:'no-store'});
        this.hist=await r.json(); this.draw();
      }catch(e){}
    },
    draw(){
      const cv=this.$refs.cv; if(!cv) return;
      const dpr=window.devicePixelRatio||1;
      const w=cv.clientWidth, h=150;
      if(cv.width!==w*dpr){ cv.width=w*dpr; cv.height=h*dpr; }
      const g=cv.getContext('2d');
      g.setTransform(dpr,0,0,dpr,0,0);
      g.clearRect(0,0,w,h);

      const hh=h-12, top=6;
      const Y=v=>top+(1-(Math.min(8,Math.max(0,v||0))/8))*hh;

      // 0~8 九条水平刻度线
      g.strokeStyle='rgba(30,43,66,.9)'; g.lineWidth=1;
      for(let i=0;i<=8;i++){
        const y=Math.round(Y(i))+.5;
        g.beginPath(); g.moveTo(0,y); g.lineTo(w,y); g.stroke();
      }
      g.fillStyle='rgba(148,163,184,.7)'; g.font='10px ui-monospace,monospace';
      for(let i=0;i<=8;i+=2){
        g.fillText(String(i), 2, Math.round(Y(i))-2);
      }

      const t=this.hist.t||[], lv=this.hist.lv||[], ao=this.hist.ao||[];
      if(t.length<2) return;
      const t0=t[0], t1=t[t.length-1]||t0+1;
      const span=Math.max(1,t1-t0);
      const X=v=>((v-t0)/span)*(w-2)+1;

      // 等级以下的面积（水位柱），0 级画一条红底
      for(let i=0;i<t.length-1;i++){
        const x0=X(t[i]), x1=X(t[i+1]);
        const v=lv[i]||0;
        if(v===0){
          g.fillStyle='rgba(244,63,94,.55)';
          g.fillRect(x0, h-8, Math.max(1,x1-x0), 3);
        }else{
          g.fillStyle='rgba(34,197,94,.12)';
          g.fillRect(x0, Y(v), Math.max(1,x1-x0), h-6-Y(v));
        }
      }

      // 阶梯线
      g.strokeStyle='#22d3ee'; g.lineWidth=2; g.lineJoin='miter'; g.beginPath();
      g.moveTo(X(t[0]), Y(lv[0]));
      for(let i=1;i<t.length;i++){
        g.lineTo(X(t[i]), Y(lv[i-1]));
        g.lineTo(X(t[i]), Y(lv[i]));
      }
      g.stroke();

      if(this.aoon && ao.length===t.length){
        g.strokeStyle='rgba(167,139,250,.9)'; g.lineWidth=1.5; g.beginPath();
        for(let i=0;i<t.length;i++){
          const y=h-6-(Math.min(3300,ao[i])/3300)*(h-12);
          i?g.lineTo(X(t[i]),y):g.moveTo(X(t[i]),y);
        }
        g.stroke();
      }
    },
    async calib(act){
      try{
        const r=await fetch('/api/calib?act='+act);
        const j=await r.json();
        this.calMsg = act==='clear' ? '校准已清除' : ('已记录 '+j.ao+' mV');
        this.calMsgType='ok';
        this.poll();
      }catch(e){ this.calMsg='操作失败'; this.calMsgType='err'; }
    },
    async polarLearn(act){
      try{
        const r = await fetch('/api/calib?act='+act);
        const j = await r.json();
        if(act==='polarwet'){
          if(j.polarok){
            this.polarMsg = '学习完成：' + (j.inv ? '检测到极性相反，已自动反转' : '极性正常，无需反转');
            this.polarMsgType = 'ok';
          }else{
            this.polarMsg = '两次记录的电平都是 ' + j.pdry + '，探针没有切换';
            this.polarMsgType = 'err';
          }
        }else{
          this.polarMsg = '已记录「离水」电平 = ' + j.pdry;
          this.polarMsgType = 'ok';
        }
        this.poll();
      }catch(e){ this.polarMsg='操作失败'; this.polarMsgType='err'; }
    },
    fmtSec(v){
      if(!v) return '—';
      if(v % 86400 === 0) return (v/86400) + ' 天';
      if(v % 3600 === 0) return (v/3600) + ' 小时';
      if(v % 60 === 0) return (v/60) + ' 分钟';
      return v + ' 秒';
    },
    lvTh(i){
      const t=this.lvTbl;
      if(t[i]==null || t[i+1]==null) return '—';
      return Math.round((t[i]+t[i+1])/2);
    },
    async setLvSrc(v){
      try{
        const r = await fetch('/api/calib?act=lvsrc&v='+v);
        const j = await r.json();
        this.lvSrcMsg = '已切到 ' + (['DO 模式','AO 模式','AODO 模式'][v] || 'DO 模式');
        if(v===1 && !this.aoon)
          this.lvSrcMsg += '　⚠ 固件没检测到 AO 接线（GPIO5），读数会一直是 0';
        if(v===1 && !j.lvonalt)
          this.lvSrcMsg += '　⚠ AO 表还是空的，先标一遍';
        if(v===2 && (!j.lvon || !j.lvonalt))
          this.lvSrcMsg += '　⚠ 两张表没齐，AODO 会退化成只有一张表在判';
        this.lvSrcMsgType = (v===0 ? j.lvon : (v===1 ? j.lvonalt : (j.lvon && j.lvonalt))) ? 'ok' : 'err';
        this.poll();
      }catch(e){ this.lvSrcMsg='切换失败'; this.lvSrcMsgType='err'; }
    },
    async setLvAuto(){
      try{
        const r = await fetch('/api/calib?act=lvsrc&auto=1');
        const j = await r.json();
        this.lvSrcMsg = '已交回自动识别 → 当前 ' + (['DO','AO','AODO'][j.lvsrc||0] || 'DO') + ' 模式';
        this.lvSrcMsgType = 'ok';
        this.poll();
      }catch(e){ this.lvSrcMsg='切换失败'; this.lvSrcMsgType='err'; }
    },
    async lvDry(){
      try{
        const r = await fetch('/api/calib?act=lvdry');
        const j = await r.json();
        this.lv2pMsg = '空箱点已记录 = ' + j.domv2 + ' mV。把水加到金属顶端，等 10 秒，再点 ②';
        this.lv2pType = 'ok';
        this.poll();
      }catch(e){ this.lv2pMsg='记录失败'; this.lv2pType='err'; }
    },
    async lvFull(){
      try{
        const r = await fetch('/api/calib?act=lvfull');
        const j = await r.json();
        if(j.lvon){
          this.lv2pMsg = '满水点 = ' + j.domv2 + ' mV，已按两点重算 8 级表';
          this.lv2pType = 'ok';
        }else{
          this.lv2pMsg = '还缺空箱点 —— 先点 ①';
          this.lv2pType = 'err';
        }
        this.poll();
      }catch(e){ this.lv2pMsg='操作失败'; this.lv2pType='err'; }
    },
    async lvSet(k){
      try{
        const r = await fetch('/api/calib?act=lvc&v='+k);
        const j = await r.json();
        const name = (k===0?'完全离水':(k===1?'刚接触水（1 级）':(k===8?'满水（8 级）':k+' 级')));
        if(j.lvon){
          this.lv2pMsg = '已标「' + name + '」 DO=' + j.domv2 + ' mV · 表已生效，'
                       + '中间各级按模板形状自动补全（表格「来源」列显示 推算）';
          this.lv2pType = 'ok';
        }else{
          this.lv2pMsg = '已记下「' + name + '」 DO=' + j.domv2 + ' mV，但表还没生效 ——'
                       + '还缺端点（① 完全离水 和 ③ 满水 两个都要标）';
          this.lv2pType = 'err';
        }
        this.lvMsg = this.lv2pMsg;
        this.lvMsgType = this.lv2pType;
        this.poll();
      }catch(e){ this.lvMsg='记录失败'; this.lvMsgType='err'; }
    },
    async lvClear(){
      try{
        await fetch('/api/calib?act=lvclear');
        this.lvMsg = '已恢复出厂 DO 标定表（本机实测值）';
        this.lvMsgType = 'ok';
        this.poll();
      }catch(e){ this.lvMsg='操作失败'; this.lvMsgType='err'; }
    },
    exportCsv(){
      const h=this.hist||{};
      const t=h.t||[], w=h.w||[], lv=h.lv||[], ao=h.ao||[];
      const md=h.md||[], dl=h.dl||[], al=h.al||[];
      if(!t.length){ this.lvMsg='还没有历史数据，等几秒再导出'; this.lvMsgType='err'; return; }
      const MN=['DO','AO','AODO'];
      const rows=['t,lv,wet,ao,mode,modename,dolv,aolv'];
      for(let i=0;i<t.length;i++){
        const m=parseInt(md[i]!=null?md[i]:this.lvsrc)||0;
        rows.push([t[i], lv[i], w[i], ao[i], m, MN[m]||'DO',
                   (dl[i]!=null?dl[i]:''), (al[i]!=null?al[i]:'')].join(','));
      }
      const blob=new Blob([rows.join('\n')],{type:'text/csv;charset=utf-8'});
      const a=document.createElement('a');
      const ts=new Date().toISOString().replace(/[:.]/g,'-').slice(0,19);
      a.href=URL.createObjectURL(blob);
      a.download='水位历史-'+ts+'.csv';
      document.body.appendChild(a); a.click(); a.remove();
      setTimeout(()=>URL.revokeObjectURL(a.href),4000);
      this.lvMsg='已导出最近 '+t.length+' 个采样点（每点带判定模式与 DO/AO 各自结果）';
      this.lvMsgType='ok';
    },
    lvMarked(k){
      const m = this.lvTab===1 ? (this.s ? (this.s.lvmarkao || 0) : 0) : this.lvmark;
      return (m >> k) & 1;
    },
    async lvMark(){
      try{
        await fetch('/api/calib?act=lvmark');
        this.lvMsg = '已开始新校准：标记清零。逐级点「缺水」「1 级」…，标 2 级以上会自动补全';
        this.lvMsgType = 'ok';
        this.poll();
      }catch(e){ this.lvMsg='操作失败'; this.lvMsgType='err'; }
    },
    async lvObs(){
      try{
        const r = await fetch('/api/calib?act=lvobs');
        const j = await r.json();
        this.lvObsMsg = j.lvon
          ? ('已用观测端点重算：空箱 ' + j.lvdry + ' mV / 满水 ' + j.lvfull + ' mV')
          : '观测端点还不全 —— 水位在最低和最高各停 30 秒以上';
        this.lvObsType = j.lvon ? 'ok' : 'err';
        this.poll();
      }catch(e){ this.lvObsMsg='操作失败'; this.lvObsType='err'; }
    },
    async toggleAutoEp(){
      try{
        await fetch('/api/calib?act=lvautoep&on=' + (this.lvautoep ? 0 : 1));
        this.lvObsMsg = this.lvautoep ? '已关闭自动端点校准' : '已开启自动端点校准';
        this.lvObsType = 'ok';
        this.poll();
      }catch(e){}
    },
    async lvClearAo(){
      try{
        await fetch('/api/calib?act=lvclear&m=1');
        this.lvMsg = '已清空 AO 标定表（AO / AODO 模式会暂时失效）';
        this.lvMsgType = 'ok';
        this.poll();
      }catch(e){ this.lvMsg='操作失败'; this.lvMsgType='err'; }
    },
    async setPwr(sec){
      if(!this.pwrwire){
        this.pwrMsg = '当前 VCC 接在 3V3，固件无法给模块断电 —— 先改接 GPIO 再点「重新识别」';
        this.pwrMsgType = 'err';
        return;
      }
      try{
        await fetch('/api/calib?act=pwr&on=1&sec=' + sec);
        this.pwrMsg = '已开启间歇供电，每 ' + this.fmtSec(sec) + ' 检测一次';
        this.pwrMsgType = 'ok';
        this.poll();
      }catch(e){ this.pwrMsg='操作失败'; this.pwrMsgType='err'; }
    },
    async redetect(){
      this.pwrMsg = '正在识别…'; this.pwrMsgType = '';
      try{
        await fetch('/api/calib?act=pwrdetect');
        await this.poll();
        if(this.s && this.s.pwrft){
          this.pwrMsg = '没识别到供电 —— 检查 VCC/GND 是否插到底';
          this.pwrMsgType = 'err';
        }else if(this.s && this.s.pwrwire){
          this.pwrMsg = '识别到 VCC 接在 GPIO' + this.s.pwrpin + '，可以断电检测';
          this.pwrMsgType = 'ok';
        }else{
          this.pwrMsg = '识别到 VCC 接 3V3（常电），间歇供电不可用';
          this.pwrMsgType = '';
        }
      }catch(e){ this.pwrMsg='识别失败'; this.pwrMsgType='err'; }
    },
    async setPin(){
      try{
        await fetch('/api/calib?act=pwrpin&v=' + this.pinSel);
        await this.poll();
        this.pwrMsg = '已手动指定 VCC 接在 GPIO' + this.pinSel;
        this.pwrMsgType = 'ok';
      }catch(e){ this.pwrMsg='操作失败'; this.pwrMsgType='err'; }
    },
    async pwrOff(){
      try{
        await fetch('/api/calib?act=pwr&on=0');
        this.pwrMsg = '已关闭间歇供电，模块恢复常电';
        this.pwrMsgType = 'ok';
        this.poll();
      }catch(e){}
    },
    async softLearn(act){
      try{
        const r = await fetch('/api/calib?act='+act);
        const j = await r.json();
        if(act==='smwet'){
          if(j.smdry>0 && j.smwet>0 && j.smdry!==j.smwet){
            this.softMsg = '校准完成：阈值 = ' + j.smth + ' mV（干燥 ' + j.smdry + ' / 浸水 ' + j.smwet + '）';
            this.softMsgType = 'ok';
          }else{
            this.softMsg = '还差一个点：请先记录干燥点，或两次电压相同（探针没切换）';
            this.softMsgType = 'err';
          }
        }else{
          this.softMsg = '已记录「干燥」电压 = ' + j.smdry + ' mV';
          this.softMsgType = 'ok';
        }
        this.poll();
      }catch(e){ this.softMsg='操作失败'; this.softMsgType='err'; }
    },
    async toggleSoft(){
      try{
        await fetch('/api/calib?act=soft&on=' + (this.soft ? 0 : 1));
        this.softMsg = this.soft ? '已切回数字电平模式' : '已启用软阈值模式';
        this.softMsgType = 'ok';
        this.poll();
      }catch(e){}
    },
    async clearSoft(){
      try{
        await fetch('/api/calib?act=smclear');
        this.softMsg = '软阈值记录已清除';
        this.softMsgType = 'ok';
        this.poll();
      }catch(e){}
    },
    async toggleInvert(){
      try{
        await fetch('/api/calib?act=inv&on=' + (this.inv ? 0 : 1));
        this.polarMsg = this.inv ? '已关掉反转' : '已手动反转极性';
        this.polarMsgType = 'ok';
        this.poll();
      }catch(e){}
    },
    async clearPolar(){
      try{
        await fetch('/api/calib?act=polarclear');
        this.polarMsg = '极性记录已清除';
        this.polarMsgType = 'ok';
        this.poll();
      }catch(e){}
    },
    async toggleAo(){
      const on = this.aoon ? 0 : 1;
      try{
        await fetch('/api/calib?act=ao&on='+on);
        this.calMsg = on ? '已启用模拟量模式，请接着做两点校准' : '已切回开关量模式';
        this.calMsgType='ok';
        this.poll();
      }catch(e){}
    },
    async saveSpan(){
      try{
        await fetch('/api/calib?act=span&v='+this.spanVal);
        this.calMsg='长度已保存：'+this.spanVal+' mm';
        this.calMsgType='ok';
        this.poll();
      }catch(e){}
    },
    async scan(){
      this.scanning=true;
      try{ const r=await fetch('/api/scan'); this.nets=await r.json(); }catch(e){}
      this.scanning=false;
    },
    async saveWifi(){
      if(!this.wifiForm.ssid){ this.wifiMsg='请先填 SSID'; this.wifiMsgType='err'; return; }
      this.wifiMsg='正在保存…'; this.wifiMsgType='';
      try{
        await fetch('/api/wifi',{method:'POST',
          headers:{'Content-Type':'application/x-www-form-urlencoded'},
          body:'ssid='+encodeURIComponent(this.wifiForm.ssid)+'&pass='+encodeURIComponent(this.wifiForm.pass)});
        this.wifiMsg='已保存，板子正在重启并连接…'; this.wifiMsgType='ok';
      }catch(e){ this.wifiMsg='保存失败'; this.wifiMsgType='err'; }
    },
    async led(r,g,b){ try{ await fetch('/api/led?r='+r+'&g='+g+'&b='+b); }catch(e){} },
    async flash(){
      for(let i=0;i<3;i++){
        await this.led(80,80,80); await new Promise(r=>setTimeout(r,140));
        await this.led(0,0,0);   await new Promise(r=>setTimeout(r,140));
      }
      await this.led(0,0,0);
    },
    async reboot(){
      if(!confirm('确定重启板子？')) return;
      try{ await fetch('/api/reboot'); }catch(e){}
      this.connected=false;
    },
    pick(e){ this.up.file=e.target.files[0]||null; this.up.msg=''; this.up.pct=0; },
    upload(){
      if(!this.up.file) return;
      const fd=new FormData(); fd.append('firmware', this.up.file, 'firmware.bin');
      const xhr=new XMLHttpRequest();
      this.up.busy=true; this.up.pct=0; this.up.msg='上传中…'; this.up.cls='';
      xhr.upload.onprogress=e=>{ if(e.lengthComputable) this.up.pct=Math.round(e.loaded/e.total*100); };
      xhr.onload=()=>{
        this.up.busy=false;
        if(xhr.status===200){
          this.up.pct=100; this.up.msg='升级完成，板子重启中…'; this.up.cls='ok';
          setTimeout(()=>location.reload(), 12000);
        }else{
          this.up.msg='失败：'+(xhr.responseText||xhr.status); this.up.cls='err';
        }
      };
      xhr.onerror=()=>{ this.up.busy=false; this.up.msg='网络错误'; this.up.cls='err'; };
      xhr.open('POST','/update'); xhr.send(fd);
    }
  },
  mounted(){
    this.poll(); this.pollHist();
    setInterval(()=>this.poll(), 500);
    setInterval(()=>this.pollHist(), 1000);
    window.addEventListener('resize', ()=>this.draw());
  }
}).mount('#app');
</script>
</body>
</html>)rawliteral";
