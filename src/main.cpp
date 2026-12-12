// ============================================================================
//  鱼缸水位检测器 · ESP32-S3 SuperMini
//  ---------------------------------------------------------------------------
//  LED 规则：有水 = 绿色常亮，缺水 = 红色常亮
//  水位：DO(数字) 只能判有水/没水；接上 AO(模拟) 就能读出「浸了多少」的连续水位
//        AO 需要一根跳线：模块 AO -> GPIO5，然后在网页里做两点校准
//
//  WiFi OTA：ArduinoOTA(espota) + 浏览器上传 /update
//  内建 Vue 3 控制台：全部打进固件，不依赖外网 CDN
// ============================================================================
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include "web_ui.h"

#ifndef FW_VERSION
#define FW_VERSION "1.3.0"
#endif

// ---------------------------------------------------------------- 引脚
static const int PIN_DO  = 4;    // LM393 DO -> GPIO4（必接）
static const int PIN_AO  = 5;    // LM393 AO -> GPIO5（可选，接上才有连续水位）
static const int PIN_RGB = 48;   // SuperMini 板载 WS2812
static const int PIN_PWR_DEF = 6;   // 模块 VCC 控制脚默认值（自动识别后按实测更新）

// 候选电源脚：VCC 接到其中任意一个都能被自动识别，不用改固件
static const int PWR_CANDS[] = {6, 7, 8, 9, 10, 11, 12, 13};
static const int PWR_NCAND  = 8;

static const char *HOSTNAME = "waterlevel";
static const char *AP_SSID  = "WaterLevel-Setup";
static const char *AP_PASS  = "waterlevel";
static const char *OTA_PASS = "waterlevel";

// ---------------------------------------------------------------- 内嵌 Vue
extern const uint8_t vue_js_gz_start[] asm("_binary_data_vue_js_gz_start");
extern const uint8_t vue_js_gz_end[]   asm("_binary_data_vue_js_gz_end");

// ---------------------------------------------------------------- 状态
WebServer   server(80);
Preferences prefs;
bool        apMode = false;

String cfgSsid, cfgPass;

int      rawNow    = HIGH;
int      rawStable = HIGH;
bool     wet       = false;
bool     probeInvert = false;   // DO 极性反了（干=低）时置 1
int8_t   polarDry  = -1;        // 学习到的「离水」电平
int8_t   polarWet  = -1;        // 学习到的「浸水」电平
uint32_t watchUntil = 0;        // 串口 watch 模式截止时间
uint32_t dbounceAt = 0;
uint32_t changeAt  = 0;
uint32_t trCount   = 0;
uint32_t wetSecs   = 0;
uint32_t drySecs   = 0;

// ---- 软阈值模式：比较器的 DO 数字输出可能卡在临界区（既不是 0 也不是 3.3V），
//      这时 digitalRead 永远读到 LOW。改为直接 ADC 读 DO 引脚的电压，用软件阈值判断。
bool     softMode = true;   // 默认开启
uint16_t softDry  = 0;      // 校准点：干燥时的 DO 电压
uint16_t softWet  = 0;      // 校准点：浸水时的 DO 电压
uint16_t softTh   = 705;    // 判定阈值（两点自动取中值）
bool     softHigh = true;   // true = 浸水电压更高
uint16_t doMv     = 0;      // DO 引脚当前电压
uint32_t adcAt    = 0;

// ---- 8 级水位标定 -----------------------------------------------------------
//  DO 引脚电压随浸入深度单调上升，用 9 个标定点（0=缺水, 1..8=各级）把电压分档。
//  分界点取相邻两级的中点，跨级带 2mV 迟滞，避免在边界上反复跳。
static const int LV_N = 8;
// 标定模板 = 四套硬件（2026-12-11 实测）归一化曲线的「中位数形状」，
// 再缩放到 571~725（154mV）这个名义跨度上。
// 归一化位置比例：0, .232, .436, .550, .664, .771, .845, .919, 1.0
// 用它做两点校准，四套硬件的残余误差全部压到 ±1 级以内（旧模板是 +2）。
static const uint16_t LV_DEF[LV_N + 1] = {571, 607, 638, 656, 673, 690, 701, 713, 725};
uint16_t lvMvDo[LV_N + 1];     // 实际标定表（NVS 可覆盖）
bool     lvOnDo  = false;      // 表是否有效（9 个点齐全且单调递增）
int8_t   lvCur = 0;          // 当前等级 0..8
static const uint16_t LV_HYS = 2;   // 跨级迟滞（mV）
bool     lvDescDo = false;            // true = 电压随水位「下降」（AO 可能是这个方向）
bool     lvDescAo = false;         // 另一张表的方向
int8_t   lvDoLevel = -1;            // DO 通道独立判出的等级（-1 = 该通道无有效表）
int8_t   lvAoLevel = -1;            // AO 通道独立判出的等级
int8_t   lvAoDoLevel = -1;          // AODO 融合等级（两路取平均）
uint8_t  lvHold = 0;                // 融合模式的连续确认计数
bool     lvMismatch = false;        // 两路差 >= 2 级 -> 判为硬件异常
// 两点快速校准：只记「空箱」和「满水」两个端点，按 LV_DEF 的形状等比缩放整张表。
// 同型号探针/模块之间曲线形状接近，差异主要是一个线性缩放，两点就够。
uint16_t lvDryRef  = 0;      // 空箱（缺水）实测电压
uint16_t lvFullRef = 0;      // 满水（金属顶端）实测电压

// ---- 部分标定：哪些级是用户「亲自标过」的 ----------------------------------
//  bit l = 1 表示第 l 级实测过；0 表示是按 LV_DEF 形状推算出来的。
//  0x1FF = 九级齐全。用户只要标 >=2 级（最好含端点），其余自动补。
uint16_t lvMarkDo = 0x1FF;
uint16_t lvMarkAo = 0x1FF;

// ---- 自动端点跟踪：把「稳定停留」过的最低/最高电压记下来，当空箱/满水候选 --
//  判定条件：连续 30 秒内波动 <= 4mV 才算「稳定停留」，且读数不能贴电源轨。
uint16_t obsMin = 0, obsMax = 0;
bool     obsMinOk = false, obsMaxOk = false;
bool     lvAutoEp = true;     // 自动端点校准开关（默认开）
bool     lvOpen   = false;
bool     lvOver   = false;   // 电压越过表的 8 级点：表偏小，水还没到真正满水
int16_t  lvOverMv = 0;    // 读数贴电源轨 -> 引脚悬空/接线断开

// ---- 8 级判定来源 -----------------------------------------------------------
//  0 = DO（GPIO4）：LM393 数字脚，比较器输出卡在中间电压，靠读模拟量分档。
//      读数受「电位器位置 + LM393 输出级 + 板上上拉/LED 网络」影响，
//      换同型号模块跨度能差 36%（2026-12-11 实测 154mV -> 210mV）。
//  1 = AO（GPIO5）：模块的模拟输出，= VCC 经「探针电阻 + 固定分压电阻」分压。
//      与电位器、比较器、上拉网络全都无关，跨单元重复性理应好得多。
//  两种来源量程完全不同，各存一张 9 点表，切换时两张表互换。
uint8_t  lvSrc    = 0;
uint16_t lvMvAo[LV_N + 1];   // 非当前来源的那张表（恒为 1-lvSrc）
bool     lvOnAo  = false;
bool     lvAuto   = true;     // true = 按接线自动选来源；手动点过按钮就置 false
uint32_t aoDetectAt = 0;      // 上次 AO 接线检测时刻
int      aoR0 = 0;            // 检测时：高阻读数
int      aoR1 = 0;            // 检测时：内部上拉后的读数
int      aoDelta = 0;         // 上拉后的数字电平（1=悬空或被拉高，0=被外部钳低）
int      aoDelta2 = 0;        // 同上拉测试下的模拟读数（备用判据）
static uint8_t aoSame = 0;    // 连续相同的检测结果计数（防抖）

// ---- 间歇供电：探针只在检测的那一瞬间带电，其余时间完全断电，
//      把直流电解的占空比从 100% 压到 0.0x%，显著延长镀镍条寿命。
bool     pwrCycle    = false;   // 是否启用间歇供电
uint32_t pwrInterval = 3600;    // 检测间隔（秒），默认 1 小时
uint32_t pwrNextAt   = 0;       // 下次检测时刻
uint32_t pwrOnAt     = 0;       // 本次上电时刻
bool     pwrOn       = false;   // 当前是否处于上电采样窗口
uint32_t lastProbeAt = 0;       // 上次完成检测的时刻

// ---- 供电方案自动识别 --------------------------------------------------------
//  方案 A：模块 VCC -> 3V3   模块永远带电，固件无法断电
//  方案 B：模块 VCC -> GPIO  固件可以只在检测的瞬间通电
//  两种接法共用同一份固件，开机自动判断，换接法不用重新刷固件。
int  pwrPin   = PIN_PWR_DEF;    // 实际控制脚（自动识别后可能是 6/7/8…）
bool pwrWired = false;          // true = VCC 接在 GPIO 上，固件可以断电
bool pwrAuto  = true;           // true = 开机自动识别
bool pwrFault = false;          // true = 既没识别到常电，也没识别到控制脚
static const uint32_t PWR_SETTLE_MS = 150;   // 上电后稳定多久再采样

uint16_t aoMv  = 0;
bool     aoOn  = false;    // AO 是否接到 GPIO5
uint16_t calDry = 0;       // 探针离水时的 AO 电压（校准点 0%）
uint16_t calWet = 0;       // 探针全浸时的 AO 电压（校准点 100%）
uint16_t spanMm = 40;      // 两条镀镍条的有效长度，用来把百分比换算成毫米

// LED 覆盖（自检用，5 秒后恢复红/绿）
uint8_t  ledR = 0, ledG = 0, ledB = 0;
uint32_t ledOverrideUntil = 0;

// 历史曲线：120 点 × 500ms = 60 秒
static const int HIST_N     = 120;
static const uint32_t SAMPLE_MS   = 500;
static const uint32_t DEBOUNCE_MS = 120;

struct Pt { uint32_t t; uint8_t w; uint8_t lv; uint16_t ao;
            uint8_t md; int8_t dl; int8_t al; };   // 本点的模式 + DO/AO 各自判定
Pt       hist[HIST_N];
int      histHead  = 0;
int      histCount = 0;
uint32_t sampleAt  = 0;

// ---------------------------------------------------------------- LED
static void ledWrite(uint8_t r, uint8_t g, uint8_t b) {
  ledR = r; ledG = g; ledB = b;
  neopixelWrite(PIN_RGB, r, g, b);
}

// 有水=绿，缺水=红
static void ledApply() {
  if (millis() < ledOverrideUntil) { neopixelWrite(PIN_RGB, ledR, ledG, ledB); return; }
  if (wet) ledWrite(0, 255, 0);        // 有水 = 绿色常亮
  else     ledWrite(255, 0, 0);        // 缺水 = 红色常亮
}

// ---------------------------------------------------------------- 探针
// DO 极性可能是「湿=低」也可能是「湿=高」，取决于模块批次和电位器位置，
// 所以统一走这个函数，probeInvert 由两点学习或手动开关决定。
static bool wetFromRaw(int raw) {
  bool low = (raw == LOW);
  return probeInvert ? !low : low;
}

// 取 n 次 ADC 读数中位数，压掉噪声与水面波动
static uint16_t adcMedian(uint8_t n) {
  if (n < 1) n = 1;
  if (n > 9) n = 9;
  uint16_t s[9];
  for (uint8_t i = 0; i < n; i++) s[i] = (uint16_t)analogReadMilliVolts(PIN_DO);
  for (uint8_t i = 0; i + 1 < n; i++)
    for (uint8_t j = i + 1; j < n; j++)
      if (s[j] < s[i]) { uint16_t t = s[i]; s[i] = s[j]; s[j] = t; }
  return s[n / 2];
}

// 21 次采样排序后取中间 11 个求平均：抖动从 ±4mV 压到 ±0.5mV
static uint16_t adcAvgPin(int pin, uint8_t n, uint8_t trim) {
  uint16_t s[21];
  if (n > 21) n = 21;
  if (n < 3)  n = 3;
  for (uint8_t i = 0; i < n; i++) s[i] = (uint16_t)analogReadMilliVolts(pin);
  for (uint8_t i = 0; i + 1 < n; i++)
    for (uint8_t j = i + 1; j < n; j++)
      if (s[j] < s[i]) { uint16_t t = s[i]; s[i] = s[j]; s[j] = t; }
  uint32_t sum = 0; uint8_t cnt = 0;
  for (uint8_t i = trim; i < n - trim; i++) { sum += s[i]; cnt++; }
  return cnt ? (uint16_t)(sum / cnt) : s[n / 2];
}

static uint16_t adcAvg(uint8_t n, uint8_t trim) { return adcAvgPin(PIN_DO, n, trim); }

// 两个通道各读一次（记录标定点用，避免用到 200ms 前的旧值）
static uint16_t lvReadDo() { return adcAvgPin(PIN_DO, 21, 5); }
static uint16_t lvReadAo() { return adcAvgPin(PIN_AO, 21, 5); }

// 第 i 级与第 i+1 级的分界电压（i = 0..LV_N-1）
static uint16_t lvThTbl(const uint16_t *t, int i) {
  if (i < 0) return 0;
  if (i >= LV_N) return t[LV_N];
  return (uint16_t)(((uint32_t)t[i] + t[i + 1]) / 2);
}

// 表是不是单调递减（电压随水位下降）
static bool lvIsDescTbl(const uint16_t *t) {
  bool inc = true, dec = true;
  for (int i = 0; i < LV_N; i++) {
    if (t[i + 1] <= t[i] + 2) inc = false;
    if (t[i + 1] + 2 >= t[i]) dec = false;
  }
  return !inc && dec;
}

// 用任意一张表判级（不改 lvCur、不带迟滞）
static int lvJudgeTbl(const uint16_t *t, bool desc, uint16_t mv) {
  int idx = 0;
  for (int i = 0; i < LV_N; i++) {
    uint16_t th = lvThTbl(t, i);
    if (desc ? (mv < th) : (mv > th)) idx = i + 1;
  }
  return idx;
}

// 递增、递减都算有效；两者都不成立才判无效。方向写进 descOut。
static bool lvTableOkTbl(const uint16_t *t, bool *descOut) {
  for (int i = 0; i <= LV_N; i++) if (t[i] < 15) return false;
  bool inc = true, dec = true;
  for (int i = 0; i < LV_N; i++) {
    if (t[i + 1] <= t[i] + 2) inc = false;
    if (t[i + 1] + 2 >= t[i]) dec = false;
  }
  if (!inc && !dec) return false;
  *descOut = dec;
  return true;
}

// 用「已实测的点」+ LV_DEF 的曲线形状，把没标的级补出来。
// mark 的 bit l = 1 表示第 l 级实测过。
// 两个已标点之间按 LV_DEF 的形状比例插值；只有一侧有标点时按全局斜率外推。
static void lvFill(uint16_t *t, uint16_t mark) {
  if (mark == 0 || mark == 0x1FF) return;       // 没标过 / 全标了，不动
  int first = -1, last = -1;
  for (int i = 0; i <= LV_N; i++) {
    if (mark & (1 << i)) { if (first < 0) first = i; last = i; }
  }
  if (first < 0 || first == last) return;       // 只有一个点，没法插值

  int32_t kNum = (int32_t)t[last] - (int32_t)t[first];
  int32_t kDen = (int32_t)LV_DEF[last] - (int32_t)LV_DEF[first];
  if (kDen == 0) return;

  for (int l = 0; l <= LV_N; l++) {
    if (mark & (1 << l)) continue;
    int lo = -1, hi = -1;
    for (int i = l - 1; i >= 0; i--) if (mark & (1 << i)) { lo = i; break; }
    for (int i = l + 1; i <= LV_N; i++) if (mark & (1 << i)) { hi = i; break; }

    if (lo >= 0 && hi >= 0) {                   // 夹在两个已标点之间：形状插值
      int32_t d0 = LV_DEF[lo], d1 = LV_DEF[hi];
      if (d1 == d0) { t[l] = t[lo]; continue; }
      t[l] = (uint16_t)((int32_t)t[lo] +
             ((int32_t)t[hi] - (int32_t)t[lo]) * ((int32_t)LV_DEF[l] - d0) / (d1 - d0));
    } else if (lo >= 0) {                       // 只有下方点：按全局斜率往上外推
      t[l] = (uint16_t)((int32_t)t[lo] +
             ((int32_t)LV_DEF[l] - (int32_t)LV_DEF[lo]) * kNum / kDen);
    } else {                                    // 只有上方点：往下外推
      t[l] = (uint16_t)((int32_t)t[hi] -
             ((int32_t)LV_DEF[hi] - (int32_t)LV_DEF[l]) * kNum / kDen);
    }
  }
}

// 当前模式是否具备判级条件
static bool lvActiveOk() {
  if (lvOpen) return false;
  if (lvSrc == 0) return lvOnDo;
  if (lvSrc == 1) return lvOnAo && aoOn;
  return lvOnDo && lvOnAo && aoOn;
}

// 三路判定：DO / AO / 融合，结果同时给出，供互检和 UI 对比
static void lvJudgeAll(uint16_t mvDo, uint16_t mvAo) {
  lvDoLevel   = lvOnDo ? (int8_t)lvJudgeTbl(lvMvDo, lvDescDo, mvDo) : -1;
  lvAoLevel   = (lvOnAo && aoOn) ? (int8_t)lvJudgeTbl(lvMvAo, lvDescAo, mvAo) : -1;
  lvAoDoLevel = (lvDoLevel >= 0 && lvAoLevel >= 0)
                ? (int8_t)(((int)lvDoLevel + (int)lvAoLevel + 1) / 2) : -1;
  // 读数贴电源轨 = 引脚悬空/线断了，不是探针故障。换硬件、拔插头时必然出现，
  // 不能拿它报「互检不一致」，否则每次换模块都要误报一次。
  bool openDo = (mvDo < 50) || (mvDo > 3200);
  bool openAo = aoOn && ((mvAo < 50) || (mvAo > 3200));
  lvOpen = openDo || openAo;
  lvOver   = !lvOpen && lvOnDo && ((int)mvDo > (int)lvMvDo[LV_N] + 2);
  lvOverMv = (int16_t)((int)mvDo - (int)lvMvDo[LV_N]);
  lvMismatch  = !lvOpen && (lvDoLevel >= 0 && lvAoLevel >= 0)
                && (abs((int)lvDoLevel - (int)lvAoLevel) >= 2);
}

// 按当前模式定级，返回 true 表示等级变了
static bool lvUpdate(uint16_t mvDo, uint16_t mvAo) {
  lvJudgeAll(mvDo, mvAo);
  if (!lvActiveOk()) return false;

  int idx;
  if      (lvSrc == 0) idx = lvDoLevel;
  else if (lvSrc == 1) idx = lvAoLevel;
  else                 idx = lvAoDoLevel;
  if (idx < 0 || idx == lvCur) { lvHold = 0; return false; }

  if (lvSrc == 2) {                       // 融合模式：连续两次一致才切，代替电压迟滞
    if (++lvHold < 2) return false;
    lvHold = 0;
    lvCur  = (int8_t)idx;
    return true;
  }

  const uint16_t *t = (lvSrc == 0) ? lvMvDo : lvMvAo;
  bool     desc = (lvSrc == 0) ? lvDescDo : lvDescAo;
  uint16_t mv   = (lvSrc == 0) ? mvDo : mvAo;
  int32_t  th   = (int32_t)lvThTbl(t, idx > lvCur ? idx - 1 : idx);
  int32_t  tt   = th + ((idx > lvCur) ? (desc ? -(int32_t)LV_HYS : (int32_t)LV_HYS)
                                      : (desc ?  (int32_t)LV_HYS : -(int32_t)LV_HYS));
  bool ok = (idx > lvCur) ? (desc ? ((int32_t)mv < tt) : ((int32_t)mv > tt))
                          : (desc ? ((int32_t)mv > tt) : ((int32_t)mv < tt));
  if (!ok) return false;
  lvCur = (int8_t)idx;
  return true;
}

// 两点校准只作用于 DO 表（LV_DEF 的形状就是 DO 的递增曲线）
static bool lvRescale(uint16_t dry, uint16_t full) {
  if (dry < 15 || full < 15) return false;
  if (full <= dry + 20) return false;              // 跨度太小，拒绝
  int32_t span0 = (int32_t)LV_DEF[LV_N] - (int32_t)LV_DEF[0];
  for (int i = 0; i <= LV_N; i++) {
    int32_t v = (int32_t)dry +
                ((int32_t)LV_DEF[i] - (int32_t)LV_DEF[0]) * (int32_t)(full - dry) / span0;
    lvMvDo[i] = (uint16_t)v;
  }
  lvOnDo = lvTableOkTbl(lvMvDo, &lvDescDo);
  lvMarkDo = (1 << 0) | (1 << LV_N);      // 只有两个端点是实测的，其余是推算
  prefs.begin("wifi", false);             // 标记也要落盘，否则重启后「来源」列全变推算
  prefs.putUShort("lvmark", lvMarkDo);
  prefs.end();
  lvCur  = 0;
  lvHold = 0;
  lvUpdate(lvReadDo(), lvReadAo());
  wet = lvActiveOk() ? (lvCur > 0) : wet;
  return lvOnDo;
}

// 切模式：0 = DO，1 = AO，2 = AODO
static void lvSetSrc(uint8_t src) {
  if (src > 2) src = 0;
  lvSrc  = src;
  lvCur  = 0;
  lvHold = 0;
  lvUpdate(lvReadDo(), lvReadAo());
  wet = lvActiveOk() ? (lvCur > 0) : wet;
}

// 模式名（串口 / JSON / UI 共用）
static const char *lvModeName(uint8_t m) {
  return (m == 1) ? "AO" : (m == 2 ? "AODO" : "DO");
}

// 间歇供电只有在「VCC 接 GPIO」的接法下才有意义
static bool pwrActive() { return pwrCycle && pwrWired; }

// 三模式自动选择（只在 lvAuto 为真时生效；用户手动点过就锁住不动）
//   没接 AO              -> DO 模式（只有一条数据可用）
//   接了 AO 且两张表齐全 -> AODO 模式（两路同时判 + 互检）
//   接了 AO 但缺一张表   -> 有哪张用哪张
static void aoAutoPick() {
  if (!lvAuto) return;
  uint8_t want;
  if (!aoOn)                 want = 0;
  else if (lvOnDo && lvOnAo) want = 2;
  else if (lvOnAo)           want = 1;
  else                       want = 0;
  if (want == lvSrc) return;
  lvSetSrc(want);
  prefs.begin("wifi", false);
  prefs.putUChar("lvsrc", lvSrc);
  prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
  prefs.putBool("lvon", lvOnDo);
  prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
  prefs.putBool("lvonalt", lvOnAo);
  prefs.end();
  Serial.printf("[lv] 自动选择判定模式 -> %s\n", lvModeName(lvSrc));
}

// 读 n 次取中位数（AO 检测用）
static uint16_t aoMed(uint8_t n) {
  uint16_t s[9];
  if (n > 9) n = 9;
  for (uint8_t i = 0; i < n; i++) s[i] = (uint16_t)analogReadMilliVolts(PIN_AO);
  for (uint8_t i = 0; i + 1 < n; i++)
    for (uint8_t j = i + 1; j < n; j++)
      if (s[j] < s[i]) { uint16_t t = s[i]; s[i] = s[j]; s[j] = t; }
  return s[n / 2];
}

// 判断 AO 有没有接线 —— 用「内部上拉注入」法，不靠电压大小。
//   悬空脚：45k 上拉直接把它顶到接近 3.3V，抬升 > 1.5V
//   接了线：模块的固定分压电阻（约 10k）把它钳住，上拉只能抬高几百 mV
// 这样即使 AO 在干态就是 0V（模块把探针接在上臂），也不会误判成没接。
static void aoDetect(bool verbose) {
  if (pwrActive() && !pwrOn) return;          // 间歇供电的断电窗口里读到的 0 是假的

  pinMode(PIN_AO, INPUT);
  for (int i = 0; i < 8; i++) analogReadMilliVolts(PIN_AO);   // 预热，丢掉开机前几次无效值
  delay(3);
  uint16_t r0 = aoMed(7);

  // 注意：analogReadMilliVolts() 内部会重新 attach 引脚、把上拉清掉，
  // 所以上拉测试只能用 digitalRead，不能用模拟读数。
  pinMode(PIN_AO, INPUT_PULLUP);
  delay(25);
  int pu = digitalRead(PIN_AO);
  uint16_t r1 = (uint16_t)analogReadMilliVolts(PIN_AO);   // 仅供诊断

  pinMode(PIN_AO, INPUT);                     // 复原成高阻，别影响正常采样
  delay(2);

  aoR0     = (int)r0;
  aoR1     = (int)r1;
  aoDelta  = pu;
  aoDelta2 = (int)r1;

  // 判据：
  //   上拉后仍读到 LOW  -> 有低阻的东西把脚钳住 -> AO 一定接了线
  //   上拉后读到 HIGH   -> 要么悬空，要么被模块驱动在高位（>2.4V）
  //                        这时看模拟读数：>2000mV 才算「驱动在高位」
  bool ok = (pu == LOW) || (r0 > 2000);

  if (ok == aoOn) {
    aoSame = 0;
    if (verbose)
      Serial.printf("[ao] %s 高阻=%umV 上拉电平=%d 上拉后=%umV\n",
                    aoOn ? "已接线" : "未接线", r0, pu, r1);
    return;
  }
  if (!verbose && ++aoSame < 2) return;       // 周期检测要连续两次一致才改，防抖
  aoSame = 0;
  aoOn = ok;
  prefs.begin("wifi", false);
  prefs.putBool("ao", aoOn);
  prefs.end();
  Serial.printf("[ao] %s  高阻=%umV 上拉电平=%d 上拉后=%umV\n",
                aoOn ? "识别到 AO 已接线（GPIO5）" : "AO 已断开", r0, pu, r1);
  aoAutoPick();
}


// 所有候选脚设为高阻，避免固件自己去拉某根线
static void pwrAllHighZ() {
  for (int i = 0; i < PWR_NCAND; i++) {
    int g = PWR_CANDS[i];
    if (g == PIN_DO || g == PIN_AO) continue;
    pinMode(g, INPUT);
  }
}

static int pwrLastMv = -1;   // 识别时读到的 DO 电压，供界面显示

// 判定逻辑：
//   ① 全部高阻时模块就已经有输出  -> VCC 接在 3V3（常电）
//   ② 某个脚拉高后 DO 电压才起来  -> VCC 接在那个 GPIO 上（可断电）
//   ③ 两者都不成立                -> 模块没供电 / VCC 或 GND 没接好
static bool pwrDetect(bool verbose) {
  pwrAllHighZ();
  delay(150);
  uint16_t mvIdle  = adcMedian(5);
  bool     already = (mvIdle > 120);

  int      found   = -1;
  uint16_t foundMv = 0;

  for (int i = 0; i < PWR_NCAND; i++) {
    int g = PWR_CANDS[i];
    if (g == PIN_DO || g == PIN_AO) continue;
    pinMode(g, OUTPUT);
    digitalWrite(g, HIGH);
    delay(280);
    uint16_t mv = adcMedian(5);
    digitalWrite(g, LOW);
    pinMode(g, INPUT);
    delay(70);
    if (mv > 200 && mv > (uint16_t)(mvIdle + 120)) { found = g; foundMv = mv; break; }
  }

  if (found >= 0) {
    pwrPin   = found;
    pwrWired = true;
    pwrFault = false;
    pwrLastMv = (int)foundMv;
  } else if (already) {
    pwrWired  = false;
    pwrFault  = false;
    pwrLastMv = (int)mvIdle;
  } else {
    pwrWired  = false;
    pwrFault  = true;
    pwrLastMv = (int)mvIdle;
  }

  if (verbose) {
    if (pwrWired)
      Serial.printf("[pwr] 识别到 VCC 接在 GPIO%d（可断电）DO=%umV\n", pwrPin, foundMv);
    else if (pwrFault)
      Serial.printf("[pwr] ! 未识别到供电 DO=%umV —— 检查 VCC/GND 是否插好\n", mvIdle);
    else
      Serial.printf("[pwr] 识别到 VCC 接 3V3（常电，无法断电）DO=%umV\n", mvIdle);
  }
  return pwrWired;
}

// 按当前方案把控制脚摆到正确状态
static void pwrPinInit() {
  if (!pwrWired) { pinMode(pwrPin, INPUT); return; }   // 常电接法：控制脚高阻，不碰任何线
  pinMode(pwrPin, OUTPUT);
  digitalWrite(pwrPin, pwrActive() ? LOW : HIGH);
}

// ---- 自动端点跟踪 ----------------------------------------------------------
// 每 10 秒结算一次：这 10 秒里电压波动 <= 6mV，就认为「水位停住了」，
// 把这段的平均电压拿去更新「见过的最低 / 最高稳定电压」。
// 窗口取 10 秒是因为用户实测的节奏就是「每级停 10 秒左右」——
// 窗口开 30 秒会把相邻两级粘进同一个窗口，永远识别不出平台。
// 阈值 6mV：adcAvg(21,5) 之后 DO 噪声 sd 约 0.5mV，10 秒窗口极差 2~3mV，6mV 有余量；
// 而灌水时电压每秒变化 5mV 以上，10 秒窗口极差远超 6mV，不会误判成平台。
// 这不是为了判断水位，是为了给「自动端点校准」找端点。
static uint16_t winMin = 0xFFFF, winMax = 0;
static uint32_t winSum = 0, winCnt = 0;
static uint32_t winAt  = 0;

static void obsAutoApply();

static void obsTrack(uint32_t now, uint16_t mv) {
  if (mv < winMin) winMin = mv;
  if (mv > winMax) winMax = mv;
  winSum += mv; winCnt++;
  if (now - winAt < 10000) return;
  if (winCnt >= 8 && winMin > 100 && winMax < 3200 &&
      (uint16_t)(winMax - winMin) <= 6) {
    uint16_t w = (uint16_t)(winSum / winCnt);   // 用均值，避免把噪声当端点差
    if (!obsMinOk || w < obsMin) { obsMin = w; obsMinOk = true; }
    if (!obsMaxOk || w > obsMax) { obsMax = w; obsMaxOk = true; }
  }
  winMin = 0xFFFF; winMax = 0; winSum = 0; winCnt = 0; winAt = now;
  obsAutoApply();
}

// 引脚悬空（拔模块）时窗口里会混进 0 / 3300mV，直接丢掉这个窗口
static void obsResetWin(uint32_t now) {
  winMin = 0xFFFF; winMax = 0; winSum = 0; winCnt = 0; winAt = now;
}

// 自动端点校准：**单侧超出才修**，不动没超的那一端。
//   观测到的最低电压 <= 表里缺水点 +8mV  -> 认为它就是这套硬件的缺水点
//   观测到的最高电压 >= 表里 8 级点 +4mV  -> 认为表偏小，用它当新的满水点
// 为什么不是「跨度够大就两端一起换」：用户经常在「看到 8 级」时就停止加水，
// 此时 obsMax 只有真实满水的七八成，两端一起换会把表压得更扁。
// 单侧修正 + 渐进逼近：每观测到一个更高的稳定电压就把满水点往上推一次，
// 用户继续加水就会一步步收敛到真值，不会一次定死。
static void obsAutoApply() {
  if (!lvAutoEp || !obsMinOk || !obsMaxOk) return;
  if (obsMax <= obsMin) return;
  uint16_t span = (uint16_t)(obsMax - obsMin);
  if (span < 40 || span > 400) return;

  uint16_t newDry  = lvMvDo[0];
  uint16_t newFull = lvMvDo[LV_N];
  bool hitDry  = ((int)obsMin <= (int)lvMvDo[0] + 8);
  bool hitFull = ((int)obsMax >= (int)lvMvDo[LV_N] + 4);
  if (hitDry)  newDry  = obsMin;
  if (hitFull) newFull = obsMax;
  if (!hitDry && !hitFull) return;
  if (newFull <= newDry + 20) return;

  // 死区 3mV：停在同一水位时电压抖动 1~2mV 不该反复重算表
  int dMin = (int)newDry  - (int)lvDryRef;
  int dMax = (int)newFull - (int)lvFullRef;
  if (dMin > -3 && dMin < 3 && dMax > -3 && dMax < 3) return;

  lvDryRef  = newDry;
  lvFullRef = newFull;
  lvRescale(newDry, newFull);
  prefs.begin("wifi", false);
  prefs.putUShort("lvdry", lvDryRef);
  prefs.putUShort("lvfull", lvFullRef);
  prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
  prefs.putBool("lvon", lvOnDo);
  prefs.end();
  Serial.printf("[lv] 自动端点校准：空箱=%umV 满水=%umV（跨度 %u，%s）\n",
                newDry, newFull, (uint16_t)(newFull - newDry),
                hitFull ? (hitDry ? "两端都动" : "只推满水端") : "只推缺水端");
}

// 采样一次并更新 wet / 等级 / 跳变计数
static void applySample(uint32_t now) {
  doMv = adcAvg(21, 5);

  // 三模式统一入口：lvUpdate 内部先跑 lvJudgeAll（DO / AO / 融合三路都算出来），
  // 再按 lvSrc 挑一路做迟滞定级。DO 表与 AO 表永远各归各，不再互换。
  bool chg = lvUpdate(doMv, aoMv);
  bool w;
  if (lvOpen)            w = wet;                       // 引脚断开：保持上次状态
  else if (lvActiveOk()) w = (lvCur > 0);
  else                   w = (softHigh ? (doMv > softTh) : (doMv < softTh));
  if (w != wet || chg) { wet = w; trCount++; changeAt = now; }

  if (!lvOpen) obsTrack(now, doMv);
  else         obsResetWin(now);
}

// 间歇供电状态机：上电 -> 等 150ms -> 采样 -> 断电 -> 等下一个间隔
static void pwrTick() {
  uint32_t now = millis();
  if (!pwrWired) return;                 // 常电接法：没有开关可控

  if (!pwrOn) {
    if ((int32_t)(now - pwrNextAt) >= 0) {
      pinMode(pwrPin, OUTPUT);
      digitalWrite(pwrPin, HIGH);
      pwrOn   = true;
      pwrOnAt = now;
    }
    return;
  }

  if (now - pwrOnAt < PWR_SETTLE_MS) return;

  applySample(now);                    // 上电稳定后采样

  digitalWrite(pwrPin, LOW);           // 采完立刻断电
  pwrOn       = false;
  lastProbeAt = now;
  pwrNextAt   = now + pwrInterval * 1000UL;
}

static void probeTick() {
  uint32_t now = millis();

  if (pwrActive()) { pwrTick(); return; }   // 间歇模式接管，避免断电时读到假 0

  {
    // AO 无条件采样：接没接线都读，线一插上立刻就有数据，不用等识别结果。
    // 取 5 次中位数，压掉水的波动和 ADC 噪声。
    // 必须排在 applySample 之前 —— AO 判定要用这一次的新值。
    uint16_t s[5];
    for (int i = 0; i < 5; i++) s[i] = (uint16_t)analogReadMilliVolts(PIN_AO);
    for (int i = 0; i < 4; i++)
      for (int j = i + 1; j < 5; j++)
        if (s[j] < s[i]) { uint16_t t = s[i]; s[i] = s[j]; s[j] = t; }
    aoMv = s[2];
  }

  if (softMode) {
    // 每 200ms 采样一次：21 读排序取中间 11 个平均，抖动压到 ±0.5mV
    if (now - adcAt >= 200) {
      adcAt = now;
      applySample(now);
    }
  } else {
    int v = digitalRead(PIN_DO);
    if (v != rawNow) { rawNow = v; dbounceAt = now; }
    if (rawStable != rawNow && now - dbounceAt >= DEBOUNCE_MS) {
      rawStable = rawNow;
      bool w = wetFromRaw(rawStable);
      if (w != wet) { wet = w; trCount++; changeAt = now; }
    }
  }
}

static void pushSample() {
  hist[histHead].t  = millis() / 1000;
  hist[histHead].w  = wet ? 1 : 0;
  hist[histHead].lv = (uint8_t)(lvCur < 0 ? 0 : lvCur);
  hist[histHead].ao = aoOn ? aoMv : 0;
  hist[histHead].md = lvSrc;
  hist[histHead].dl = lvDoLevel;
  hist[histHead].al = lvAoLevel;
  histHead = (histHead + 1) % HIST_N;
  if (histCount < HIST_N) histCount++;
}

// 水位百分比
//   AO 模式：用两点校准把电压线性映射到 0~100%（电压越低 = 浸得越深）
//   DO 模式：只能给 0 或 100
static int levelPct() {
  if (aoOn) {
    // 两个校准点可能前高后低，也可能前低后高，这里用带符号的差值同时支持两种
    long d = (long)calDry - (long)calWet;
    if (d > 20 || d < -20) {
      long p = ((long)calDry - (long)aoMv) * 100L / d;
      return (int)constrain(p, 0, 100);
    }
  }
  if (lvOnDo) return (int)lvCur * 100 / LV_N;
  return wet ? 100 : 0;
}

static int levelMm() {
  return (int)((long)levelPct() * spanMm / 100L);
}

// ---------------------------------------------------------------- WiFi
static void startAP() {
  apMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.softAPsetHostname(HOSTNAME);
  Serial.printf("[wifi] AP 已启动  SSID=%s  IP=%s\n", AP_SSID,
                WiFi.softAPIP().toString().c_str());
}

static bool connectSTA(uint32_t timeoutMs) {
  if (!cfgSsid.length()) return false;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.begin(cfgSsid.c_str(), cfgPass.c_str());

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < timeoutMs) {
    delay(100);
    uint8_t b = (uint8_t)((millis() / 12) % 60);   // 连接时蓝灯呼吸
    neopixelWrite(PIN_RGB, 0, 0, b);
  }
  return WiFi.status() == WL_CONNECTED;
}

// ---------------------------------------------------------------- 接口
static void handleStatus() {
  char mac[20];
  uint8_t m[6];
  WiFi.macAddress(m);
  snprintf(mac, sizeof(mac), "%02X:%02X:%02X:%02X:%02X:%02X",
           m[0], m[1], m[2], m[3], m[4], m[5]);

  String ip   = apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
  String ssid = apMode ? String(AP_SSID) : WiFi.SSID();

  char tbl[80], tblAo[80];
  int  tp = 0;
  tp += snprintf(tbl + tp, sizeof(tbl) - tp, "[");
  for (int i = 0; i <= LV_N && tp < (int)sizeof(tbl); i++)
    tp += snprintf(tbl + tp, sizeof(tbl) - tp, i ? ",%u" : "%u", lvMvDo[i]);
  snprintf(tbl + tp, sizeof(tbl) - tp, "]");
  int ta = 0;
  ta += snprintf(tblAo + ta, sizeof(tblAo) - ta, "[");
  for (int i = 0; i <= LV_N && ta < (int)sizeof(tblAo); i++)
    ta += snprintf(tblAo + ta, sizeof(tblAo) - ta, i ? ",%u" : "%u", lvMvAo[i]);
  snprintf(tblAo + ta, sizeof(tblAo) - ta, "]");

  char buf[1900];
  snprintf(buf, sizeof(buf),
    "{\"fw\":\"%s\",\"up\":%lu,\"chip\":\"%s\",\"mac\":\"%s\","
    "\"heap\":%lu,\"flash\":%lu,\"cpu\":%lu,"
    "\"ssid\":\"%s\",\"rssi\":%d,\"ip\":\"%s\",\"mode\":\"%s\",\"host\":\"%s\","
    "\"wet\":%d,\"raw\":%d,\"ao\":%u,\"aoon\":%d,\"lvl\":%d,\"mm\":%d,"
    "\"caldry\":%u,\"calwet\":%u,\"span\":%u,\"inv\":%d,\"pdry\":%d,\"pwet\":%d,"
    "\"tr\":%lu,\"wet_s\":%lu,\"dry_s\":%lu,\"since\":%lu,"
    "\"soft\":%d,\"domv\":%u,\"smth\":%u,\"smdry\":%u,\"smwet\":%u,"
    "\"lv\":%d,\"lvon\":%d,\"lvtbl\":%s,\"lvdry\":%u,\"lvfull\":%u,\"lvsrc\":%d,\"lvdesc\":%d,"
    "\"lvdolv\":%d,\"lvaolv\":%d,\"lvmis\":%d,"
    "\"lvonalt\":%d,\"lvtblao\":%s,\"lvdescao\":%d,"
    "\"lvaodo\":%d,\"lvauto\":%d,\"lvmode\":\"%s\","
    "\"lvmark\":%u,\"lvmarkao\":%u,\"lvopen\":%d,\"lvautoep\":%d,"
    "\"obsmin\":%u,\"obsmax\":%u,\"obsminok\":%d,\"obsmaxok\":%d,"
    "\"lvover\":%d,\"lvovery\":%d,"
    "\"aor0\":%d,\"aor1\":%d,\"aopu\":%d,\"aod\":%d,"
    "\"pwr\":%d,\"pwrsec\":%lu,\"pwrleft\":%ld,\"pwrlast\":%lu,"
    "\"pwrwire\":%d,\"pwrpin\":%d,\"pwrauto\":%d,\"pwrft\":%d,"
    "\"led\":\"%u,%u,%u\",\"ota\":1}",
    FW_VERSION,
    (unsigned long)(millis() / 1000),
    ESP.getChipModel(), mac,
    (unsigned long)ESP.getFreeHeap(),
    (unsigned long)ESP.getFlashChipSize(),
    (unsigned long)getCpuFrequencyMhz(),
    ssid.c_str(),
    apMode ? 0 : WiFi.RSSI(),
    ip.c_str(),
    apMode ? "ap" : "sta",
    HOSTNAME,
    wet ? 1 : 0, rawStable, aoMv, aoOn ? 1 : 0, levelPct(), levelMm(),
    calDry, calWet, spanMm, probeInvert ? 1 : 0, polarDry, polarWet,
    (unsigned long)trCount,
    (unsigned long)wetSecs, (unsigned long)drySecs,
    (unsigned long)((millis() - changeAt) / 1000),
    softMode ? 1 : 0, doMv, softTh, softDry, softWet,
    lvCur, lvOnDo ? 1 : 0, tbl, lvDryRef, lvFullRef, (int)lvSrc, lvDescDo ? 1 : 0,
    lvDoLevel, lvAoLevel, lvMismatch ? 1 : 0,
    lvOnAo ? 1 : 0, tblAo, lvDescAo ? 1 : 0,
    lvAoDoLevel, lvAuto ? 1 : 0, lvModeName(lvSrc),
    lvMarkDo, lvMarkAo, lvOpen ? 1 : 0, lvAutoEp ? 1 : 0,
    obsMin, obsMax, obsMinOk ? 1 : 0, obsMaxOk ? 1 : 0,
    lvOver ? 1 : 0, (int)lvOverMv,
    aoR0, aoR1, aoDelta, aoDelta2,
    pwrActive() ? 1 : 0, (unsigned long)pwrInterval,
    pwrActive() ? (long)(((int32_t)(pwrNextAt - millis()) > 0)
                         ? (int32_t)(pwrNextAt - millis()) / 1000 : 0) : -1L,
    (unsigned long)(lastProbeAt / 1000),
    pwrWired ? 1 : 0, pwrPin, pwrAuto ? 1 : 0, pwrFault ? 1 : 0,
    ledR, ledG, ledB);

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", buf);
}

static void handleHistory() {
  String j;
  j.reserve(2600);
  j += "{\"t\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += hist[idx].t;
  }
  j += "],\"w\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += hist[idx].w;
  }
  j += "],\"lv\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += hist[idx].lv;
  }
  j += "],\"ao\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += hist[idx].ao;
  }
  // 每个采样点当时的判定模式与三路结果，供 Agent 事后分析
  j += "],\"md\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += (char)('0' + (hist[idx].md % 3));
  }
  j += "],\"dl\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += hist[idx].dl;
  }
  j += "],\"al\":[";
  for (int i = 0; i < histCount; i++) {
    int idx = (histHead - histCount + i + HIST_N * 2) % HIST_N;
    if (i) j += ',';
    j += hist[idx].al;
  }
  j += "]}";

  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

static void handleScan() {
  int n = WiFi.scanNetworks();
  String j = "[";
  for (int i = 0; i < n; i++) {
    if (i) j += ',';
    String ssid = WiFi.SSID(i);
    ssid.replace("\\", "\\\\");
    ssid.replace("\"", "\\\"");
    j += "{\"s\":\"" + ssid + "\",\"r\":" + String(WiFi.RSSI(i)) + "}";
  }
  j += "]";
  WiFi.scanDelete();
  server.send(200, "application/json", j);
}

static void handleWifiSave() {
  String s = server.arg("ssid");
  String p = server.arg("pass");
  if (s.length()) {
    prefs.begin("wifi", false);
    prefs.putString("ssid", s);
    prefs.putString("pass", p);
    prefs.end();
  }
  server.send(200, "application/json", "{\"ok\":1}");
  delay(600);
  ESP.restart();
}

static void handleLed() {
  uint8_t r = server.hasArg("r") ? (uint8_t)server.arg("r").toInt() : 0;
  uint8_t g = server.hasArg("g") ? (uint8_t)server.arg("g").toInt() : 0;
  uint8_t b = server.hasArg("b") ? (uint8_t)server.arg("b").toInt() : 0;
  ledOverrideUntil = millis() + 5000;
  ledWrite(r, g, b);
  server.send(200, "application/json", "{\"ok\":1}");
}

// 两点校准后自动算阈值：取干燥/浸水中值，并判断哪一端电压更高
static void recomputeSoftTh() {
  if (softDry > 30 && softWet > 30 && softDry != softWet) {
    softTh   = (uint16_t)(((uint32_t)softDry + (uint32_t)softWet) / 2);
    softHigh = (softWet > softDry);
    prefs.putUShort("smth", softTh);
    prefs.putBool("smhigh", softHigh);
  }
}

// 校准 / 配置
static void handleCalib() {
  String act = server.arg("act");
  char tbl[80], tblAo[80];
  prefs.begin("wifi", false);

  if (act == "dry") {
    calDry = aoMv;
    prefs.putUShort("caldry", calDry);
  } else if (act == "wet") {
    calWet = aoMv;
    prefs.putUShort("calwet", calWet);
  } else if (act == "clear") {
    calDry = 0; calWet = 0;
    prefs.putUShort("caldry", 0);
    prefs.putUShort("calwet", 0);
  } else if (act == "ao") {
    aoOn = server.arg("on").toInt() != 0;
    prefs.putBool("ao", aoOn);
  } else if (act == "span") {
    long v = server.arg("v").toInt();
    spanMm = (uint16_t)constrain(v, 5, 500);
    prefs.putUShort("span", spanMm);
  } else if (act == "inv") {
    probeInvert = server.arg("on").toInt() != 0;
    prefs.putBool("invert", probeInvert);
    wet = wetFromRaw(rawStable);
  } else if (act == "soft") {
    softMode = server.arg("on").toInt() != 0;
    prefs.putBool("soft", softMode);
  } else if (act == "smdry") {
    softDry = doMv;
    prefs.putUShort("smdry", softDry);
    recomputeSoftTh();
  } else if (act == "smwet") {
    softWet = doMv;
    prefs.putUShort("smwet", softWet);
    recomputeSoftTh();
  } else if (act == "smclear") {
    softDry = 0; softWet = 0;
    prefs.putUShort("smdry", 0);
    prefs.putUShort("smwet", 0);
  } else if (act == "pwr") {
    pwrCycle = server.arg("on").toInt() != 0;
    if (server.hasArg("sec")) {
      long v = server.arg("sec").toInt();
      pwrInterval = (uint32_t)constrain(v, 10, 86400);
    }
    prefs.putBool("pwr", pwrCycle);
    prefs.putULong("pwrsec", pwrInterval);
    if (pwrActive()) pwrNextAt = millis();   // 立即检测一次
    pwrPinInit();                            // 关闭时恢复常电
  } else if (act == "lvc") {
    // 一次把两个通道都记下来：DO 进 DO 表、AO 进 AO 表。
    // 这样一趟 1->8 的浇水测试就能同时喂饱 DO / AO / AODO 三种模式的数据。
    int n = server.arg("v").toInt();
    if (n >= 0 && n <= LV_N) {
      uint16_t mvD = lvReadDo();
      uint16_t mvA = aoOn ? lvReadAo() : 0;
      bool dD = false, dA = false;
      doMv = mvD;
      if (aoOn) aoMv = mvA;
      // ---- 三点法 ----
      //   ① 完全离水（0 级）  ② 刚接触水（1 级）  ③ 满水（8 级）
      // 端点 0 和 8 必须都有，表才算数：单靠「0 和 1」两点外推出来的表是错的。
      // 1 级那一点是可选但强烈建议的 —— 四套硬件的 1 级归一化位置从 .110 到 .415，
      // 差 3 倍，这正是模板最不确定的地方；标了它，2~7 级就被压在 1~8 之间按形状分布。
      // 点「① 完全离水」就等于开始一次全新校准：先把旧标记全清掉，
      // 否则残留的旧「8 级」标记会和这次的新值混在一起算出一张错表。
      if (n == 0) { lvMarkDo = 0; lvMarkAo = 0; }
      lvMvDo[n] = mvD;
      lvMarkDo |= (1 << n);
      lvMvAo[n] = mvA;
      lvMarkAo |= (1 << n);
      bool endsDo = (lvMarkDo & 1) && (lvMarkDo & (1 << LV_N));
      bool endsAo = (lvMarkAo & 1) && (lvMarkAo & (1 << LV_N));
      if (endsDo) {
        lvFill(lvMvDo, lvMarkDo);
        lvOnDo = lvTableOkTbl(lvMvDo, &dD); lvDescDo = dD;
        lvDryRef = lvMvDo[0]; lvFullRef = lvMvDo[LV_N];
      }
      if (aoOn && endsAo) {
        lvFill(lvMvAo, lvMarkAo);
        lvOnAo = lvTableOkTbl(lvMvAo, &dA); lvDescAo = dA;
      }
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      if (aoOn) {
        prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
        prefs.putBool("lvonalt", lvOnAo);
      }
      lvCur = 0; lvHold = 0;
      lvUpdate(doMv, aoMv);
      wet = lvActiveOk() ? (lvCur > 0) : wet;
      Serial.printf("[lv] 第 %d 级  DO=%umV(%s)  AO=%umV(%s)  端点 %s\n",
                    n, mvD, lvOnDo ? "表完整" : "表未完整",
                    mvA, aoOn ? (lvOnAo ? "表完整" : "表未完整") : "未接",
                    endsDo ? "齐" : "缺（要标 0 和 8）");
    }
  } else if (act == "lvdry") {
    lvDryRef = lvReadDo();
    doMv = lvDryRef;
    prefs.putUShort("lvdry", lvDryRef);
    Serial.printf("[lv] 空箱点 = %umV（AO 同步 %umV；把水加到金属顶端后再点满水）\n",
                  lvDryRef, aoOn ? lvReadAo() : 0);
  } else if (act == "lvfull") {
    lvFullRef = lvReadDo();
    doMv = lvFullRef;
    prefs.putUShort("lvfull", lvFullRef);
    if (lvDryRef > 100) {
      lvRescale(lvDryRef, lvFullRef);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      Serial.printf("[lv] 满水点 = %umV，已按两点重算标定表\n", lvFullRef);
    } else {
      Serial.println("[lv] 还缺空箱点 —— 先记录空箱再记满水");
    }
  } else if (act == "lv2p") {
    uint16_t d = (uint16_t)server.arg("dry").toInt();
    uint16_t f = (uint16_t)server.arg("full").toInt();
    if (lvRescale(d, f)) {
      lvDryRef = d; lvFullRef = f;
      prefs.putUShort("lvdry", d);
      prefs.putUShort("lvfull", f);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      Serial.printf("[lv] 两点校准: 空箱=%u 满水=%u\n", d, f);
    } else {
      Serial.println("[lv] 两点无效（跨度太小或数值不合理）");
    }
  } else if (act == "aodetect") {
    aoDetect(true);
  } else if (act == "lvtbl") {
    // m=0 写 DO 表（默认），m=1 写 AO 表
    int m = server.arg("m").toInt() ? 1 : 0;
    uint16_t *t = m ? lvMvAo : lvMvDo;
    String v = server.arg("v");
    int i = 0, p = 0;
    while (i <= LV_N && p < (int)v.length()) {
      int q = v.indexOf(',', p);
      if (q < 0) q = (int)v.length();
      t[i++] = (uint16_t)v.substring(p, q).toInt();
      p = q + 1;
    }
    if (i == LV_N + 1) {
      bool d = false;
      bool ok = lvTableOkTbl(t, &d);
      if (m) { lvOnAo = ok; lvDescAo = d; lvMarkAo = 0x1FF; }
      else   { lvOnDo = ok; lvDescDo = d; lvMarkDo = 0x1FF; }
      prefs.putUShort(m ? "lvmarkao" : "lvmark", 0x1FF);
      prefs.putBytes(m ? "lvalt" : "lvtbl", t, sizeof(lvMvDo));
      prefs.putBool(m ? "lvonalt" : "lvon", ok);
      lvCur = 0; lvHold = 0;
      lvUpdate(lvReadDo(), lvReadAo());
      wet = lvActiveOk() ? (lvCur > 0) : wet;
      Serial.printf("[lv] 写入 %s 标定表 %s，方向=%s\n",
                    lvModeName((uint8_t)m), ok ? "有效" : "无效（非单调）",
                    d ? "递减" : "递增");
    } else {
      Serial.printf("[lv] lvtbl 需要 9 个数，收到 %d 个\n", i);
    }
  } else if (act == "lvsrc") {
    // 手动选模式（v=0/1/2）；带 auto=1 则交回自动识别
    if (server.hasArg("auto") && server.arg("auto").toInt()) {
      lvAuto = true;
      prefs.putBool("lvauto", true);
      aoAutoPick();
      Serial.printf("[lv] 恢复自动模式 -> %s\n", lvModeName(lvSrc));
    } else {
      lvAuto = false;
      prefs.putBool("lvauto", false);
      lvSetSrc((uint8_t)server.arg("v").toInt());
      prefs.putUChar("lvsrc", lvSrc);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
      prefs.putBool("lvonalt", lvOnAo);
      Serial.printf("[lv] 判定模式 -> %s  (DO表%s / AO表%s)\n",
                    lvModeName(lvSrc), lvOnDo ? "有效" : "无效",
                    lvOnAo ? "有效" : "无效");
    }
  } else if (act == "lvclear") {
    // m=0 恢复 DO 出厂表，m=1 清空 AO 表
    int m = server.arg("m").toInt() ? 1 : 0;
    if (m) {
      for (int i = 0; i <= LV_N; i++) lvMvAo[i] = 0;
      lvOnAo = false;
      lvMarkAo = 0;
      prefs.putUShort("lvmarkao", 0);
      prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
      prefs.putBool("lvonalt", false);
    } else {
      for (int i = 0; i <= LV_N; i++) lvMvDo[i] = LV_DEF[i];
      lvOnDo = lvTableOkTbl(lvMvDo, &lvDescDo);
      lvMarkDo = 0x1FF;
      lvDryRef = 0; lvFullRef = 0;
      prefs.putUShort("lvmark", 0x1FF);
      prefs.putUShort("lvdry", 0);
      prefs.putUShort("lvfull", 0);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
    }
    lvCur = 0; lvHold = 0;
    lvUpdate(lvReadDo(), lvReadAo());
    wet = lvActiveOk() ? (lvCur > 0) : wet;
    Serial.printf("[lv] 已清除 %s 标定表\n", lvModeName((uint8_t)m));
  } else if (act == "lvmark") {
    // 开始一次全新的标定：把「已实测」标记清零，表暂时失效，等用户逐级点标定按钮。
    // 标到 2 级以上就会按模板形状自动补全，不必九级全标。
    lvMarkDo = 0; lvMarkAo = 0;
    lvOnDo = false; lvOnAo = false;
    lvDryRef = 0; lvFullRef = 0;
    obsMinOk = false; obsMaxOk = false;
    prefs.putUShort("lvmark", 0);
    prefs.putUShort("lvmarkao", 0);
    prefs.putBool("lvon", false);
    prefs.putBool("lvonalt", false);
    prefs.putUShort("lvdry", 0);
    prefs.putUShort("lvfull", 0);
    lvCur = 0; lvHold = 0;
    wet = wetFromRaw(digitalRead(PIN_DO));
    Serial.println("[lv] 新校准开始：标记已清零。逐级点「标定」，标 2 级以上自动补全");
  } else if (act == "lvautoep") {
    lvAutoEp = server.arg("on").toInt() != 0;
    prefs.putBool("lvautoep", lvAutoEp);
    obsMinOk = false; obsMaxOk = false;
    Serial.printf("[lv] 自动端点校准 -> %s\n", lvAutoEp ? "开" : "关");
  } else if (act == "lvobs") {
    // 手动用「观测到的端点」校准（不做跨度下限检查，用户自己负责）
    if (obsMinOk && obsMaxOk && obsMax > obsMin + 40) {
      lvDryRef = obsMin; lvFullRef = obsMax;
      lvRescale(obsMin, obsMax);
      prefs.putUShort("lvdry", lvDryRef);
      prefs.putUShort("lvfull", lvFullRef);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      Serial.printf("[lv] 按观测端点校准：空箱=%u 满水=%u\n", obsMin, obsMax);
    } else {
      Serial.println("[lv] 观测端点还不全 —— 让水位在最低和最高各停 10 秒以上");
    }
  } else if (act == "pwrdetect") {
    pwrDetect(true);
    pwrPinInit();
    if (pwrActive()) pwrNextAt = millis();
  } else if (act == "pwrauto") {
    pwrAuto = server.arg("on").toInt() != 0;
    prefs.putBool("pwrauto", pwrAuto);
    if (pwrAuto) {
      pwrDetect(true);
      pwrPinInit();
      if (pwrActive()) pwrNextAt = millis();
    }
  } else if (act == "pwrpin") {
    long v = server.arg("v").toInt();
    if (v >= 0 && v <= 48) {
      pwrPin   = (int)v;
      pwrWired = true;
      pwrAuto  = false;
      pwrFault = false;
      prefs.putInt("pwrpin", pwrPin);
      prefs.putBool("pwrauto", false);
      pwrPinInit();
      if (pwrActive()) pwrNextAt = millis();
      Serial.printf("[pwr] 手动指定 VCC 接在 GPIO%d\n", pwrPin);
    }
  } else if (act == "pwrwire") {
    pwrWired = server.arg("v").toInt() != 0;
    pwrAuto  = false;
    pwrFault = false;
    prefs.putBool("pwrauto", false);
    pwrPinInit();
  } else if (act == "polarclear") {
    polarDry = -1; polarWet = -1;
    prefs.putChar("pdry", -1);
    prefs.putChar("pwet", -1);
  } else if (act == "polardry") {
    polarDry = (int8_t)rawStable;
    prefs.putChar("pdry", polarDry);
  } else if (act == "polarwet") {
    polarWet = (int8_t)rawStable;
    prefs.putChar("pwet", polarWet);
    if (polarDry >= 0 && polarDry != polarWet) {
      probeInvert = (polarWet == HIGH);
      prefs.putBool("invert", probeInvert);
      wet = wetFromRaw(rawStable);
    }
  }
  prefs.end();

  bool polarOk = (polarDry >= 0 && polarWet >= 0 && polarDry != polarWet);

  int tp = 0;
  tp += snprintf(tbl + tp, sizeof(tbl) - tp, "[");
  for (int i = 0; i <= LV_N && tp < (int)sizeof(tbl); i++)
    tp += snprintf(tbl + tp, sizeof(tbl) - tp, i ? ",%u" : "%u", lvMvDo[i]);
  snprintf(tbl + tp, sizeof(tbl) - tp, "]");
  int ta = 0;
  ta += snprintf(tblAo + ta, sizeof(tblAo) - ta, "[");
  for (int i = 0; i <= LV_N && ta < (int)sizeof(tblAo); i++)
    ta += snprintf(tblAo + ta, sizeof(tblAo) - ta, i ? ",%u" : "%u", lvMvAo[i]);
  snprintf(tblAo + ta, sizeof(tblAo) - ta, "]");

  char buf[1000];
  snprintf(buf, sizeof(buf),
           "{\"ok\":1,\"aoon\":%d,\"ao\":%u,\"caldry\":%u,\"calwet\":%u,\"span\":%u,"
           "\"inv\":%d,\"pdry\":%d,\"pwet\":%d,\"polarok\":%d,"
           "\"soft\":%d,\"smdry\":%u,\"smwet\":%u,\"smth\":%u,\"domv\":%u,"
           "\"pwr\":%d,\"pwrsec\":%lu,\"pwrwire\":%d,\"pwrpin\":%d,\"pwrft\":%d,"
           "\"domv2\":%d,\"lv\":%d,\"lvon\":%d,\"lvtbl\":%s,"
           "\"lvdry\":%u,\"lvfull\":%u,\"lvsrc\":%d,"
           "\"lvonalt\":%d,\"lvtblao\":%s,\"lvaodo\":%d,\"lvauto\":%d,"
           "\"lvdolv\":%d,\"lvaolv\":%d,\"lvmis\":%d,"
           "\"lvmark\":%u,\"lvmarkao\":%u,\"lvopen\":%d,\"lvautoep\":%d,"
           "\"obsmin\":%u,\"obsmax\":%u,\"obsminok\":%d,\"obsmaxok\":%d,"
           "\"lvover\":%d,\"lvovery\":%d}",
           aoOn ? 1 : 0, aoMv, calDry, calWet, spanMm,
           probeInvert ? 1 : 0, polarDry, polarWet, polarOk ? 1 : 0,
           softMode ? 1 : 0, softDry, softWet, softTh, doMv,
           pwrActive() ? 1 : 0, (unsigned long)pwrInterval,
           pwrWired ? 1 : 0, pwrPin, pwrFault ? 1 : 0,
           doMv, lvCur, lvOnDo ? 1 : 0, tbl, lvDryRef, lvFullRef, (int)lvSrc,
           lvOnAo ? 1 : 0, tblAo, lvAoDoLevel, lvAuto ? 1 : 0,
           lvDoLevel, lvAoLevel, lvMismatch ? 1 : 0,
           lvMarkDo, lvMarkAo, lvOpen ? 1 : 0, lvAutoEp ? 1 : 0,
           obsMin, obsMax, obsMinOk ? 1 : 0, obsMaxOk ? 1 : 0,
           lvOver ? 1 : 0, (int)lvOverMv);
  server.send(200, "application/json", buf);
}

// 引脚诊断：分别在上拉 / 浮空 / 下拉 三种模式下读 GPIO4，
// 用三种模式的读数差异判断外部到底是「硬接地」「模块输出低」还是「没接上」。
static void handlePin() {
  pinMode(PIN_DO, INPUT_PULLUP);    delay(3);
  int      pu = digitalRead(PIN_DO);
  uint16_t mv = (uint16_t)analogReadMilliVolts(PIN_DO);

  pinMode(PIN_DO, INPUT);           delay(3);
  int fl = digitalRead(PIN_DO);

  pinMode(PIN_DO, INPUT_PULLDOWN);  delay(3);
  int pd = digitalRead(PIN_DO);

  pinMode(PIN_DO, INPUT_PULLUP);    delay(3);
  int back = digitalRead(PIN_DO);

  const char *verdict;
  if (pu == LOW && fl == LOW && pd == LOW) {
    verdict = "外部硬拉低：DO 线可能接在 GND 上，或模块输出恒为低";
  } else if (pu == HIGH && fl == HIGH) {
    verdict = "外部高阻：DO 线可能没插上/断线，模块没有驱动这条线";
  } else if (pu != fl) {
    verdict = "外部有驱动但电平不稳：检查接触与电位器";
  } else {
    verdict = "正常：外部驱动与上拉一致";
  }

  char buf[300];
  snprintf(buf, sizeof(buf),
           "{\"ok\":1,\"pullup\":%d,\"float\":%d,\"pulldown\":%d,\"back\":%d,"
           "\"mv\":%u,\"verdict\":\"%s\"}",
           pu, fl, pd, back, mv, verdict);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", buf);
}

// 电源脚自动扫描：逐个把候选 GPIO 拉高 300ms，看 DO 引脚电压是否被拉起来。
// 哪个 GPIO 能让 domv 从 ~0 跳到几百 mV 以上，模块 VCC 就接在哪个脚上。
static void handleScanPwr() {
  pwrAllHighZ();
  delay(150);
  uint16_t idle = adcMedian(3);

  String j = "{\"ok\":1,\"idle\":" + String(idle) + ",\"r\":[";
  bool first = true;
  for (int i = 0; i < PWR_NCAND; i++) {
    int g = PWR_CANDS[i];
    if (g == PIN_DO || g == PIN_AO) continue;
    pinMode(g, OUTPUT);
    digitalWrite(g, HIGH);
    delay(300);
    uint16_t mv = adcMedian(3);
    digitalWrite(g, LOW);
    pinMode(g, INPUT);
    delay(60);
    if (!first) j += ',';
    first = false;
    j += "{\"g\":" + String(g) + ",\"mv\":" + String(mv) + "}";
  }
  j += "],\"pin\":" + String(pwrPin) + ",\"wire\":" + String(pwrWired ? 1 : 0) + "}";
  pwrPinInit();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

static void handleReboot() {
  server.send(200, "application/json", "{\"ok\":1}");
  delay(300);
  ESP.restart();
}

static void handleVue() {
  size_t len = (size_t)(vue_js_gz_end - vue_js_gz_start);
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "public, max-age=604800");
  server.send_P(200, "application/javascript", (PGM_P)vue_js_gz_start, len);
}

// ---------------------------------------------------------------- Web OTA
static void handleUpdateDone() {
  bool ok = !Update.hasError();
  server.sendHeader("Connection", "close");
  server.send(200, "text/plain", ok ? "OK" : "FAIL");
  if (ok) { delay(400); ESP.restart(); }
}

static void handleUpdateUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    Serial.printf("[ota] 开始接收: %s (%u bytes)\n", up.filename.c_str(), up.totalSize);
    ledOverrideUntil = millis() + 120000;
    ledWrite(0, 40, 120);
    uint32_t maxSize = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
    if (!Update.begin(maxSize)) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) Update.printError(Serial);
  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) Serial.printf("[ota] 完成 %u bytes\n", up.totalSize);
    else Update.printError(Serial);
  }
}

// ---------------------------------------------------------------- 串口命令行
static const char *authName(wifi_auth_mode_t m) {
  switch (m) {
    case WIFI_AUTH_OPEN:            return "OPEN";
    case WIFI_AUTH_WEP:             return "WEP";
    case WIFI_AUTH_WPA_PSK:         return "WPA";
    case WIFI_AUTH_WPA2_PSK:        return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK:    return "WPA/WPA2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-ENT";
    case WIFI_AUTH_WPA3_PSK:        return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK:   return "WPA2/WPA3";
    default:                        return "?";
  }
}

static void cmdScan() {
  Serial.println("[scan] 正在扫描 2.4GHz…");
  int n = WiFi.scanNetworks();
  Serial.printf("[scan] 共 %d 个 AP\n", n);
  Serial.println("  #  SSID                           RSSI   CH  AUTH");
  for (int i = 0; i < n; i++) {
    Serial.printf("  %2d  %-30s %4d  %2d  %s\n", i + 1,
                  WiFi.SSID(i).c_str(), WiFi.RSSI(i),
                  WiFi.channel(i), authName(WiFi.encryptionType(i)));
  }
  WiFi.scanDelete();
}

static void cmdStatus() {
  Serial.printf("[stat] fw=%s  uptime=%lus  heap=%lu\n", FW_VERSION,
                (unsigned long)(millis() / 1000), (unsigned long)ESP.getFreeHeap());
  Serial.printf("[stat] wifi=%s  ssid=%s  ip=%s  rssi=%d\n",
                apMode ? "AP" : (WiFi.status() == WL_CONNECTED ? "STA" : "DOWN"),
                (apMode ? String(AP_SSID) : WiFi.SSID()).c_str(),
                (apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString()).c_str(),
                apMode ? 0 : WiFi.RSSI());
  Serial.printf("[stat] wet=%d raw=%d ao=%umV aoon=%d level=%d%% (%dmm)\n",
                wet ? 1 : 0, rawStable, aoMv, aoOn ? 1 : 0, levelPct(), levelMm());
  Serial.printf("[stat] invert=%d  polarDry=%d  polarWet=%d\n",
                probeInvert ? 1 : 0, polarDry, polarWet);
  Serial.printf("[stat] transitions=%lu  wet=%lus  dry=%lus\n",
                (unsigned long)trCount, (unsigned long)wetSecs, (unsigned long)drySecs);
}

static void cmdWifi(const String &rest) {
  int sp = rest.indexOf(' ');
  if (sp <= 0) {
    Serial.println("[wifi] 用法: wifi <ssid> <password>");
    return;
  }
  String s = rest.substring(0, sp);
  String p = rest.substring(sp + 1);
  p.trim();
  prefs.begin("wifi", false);
  prefs.putString("ssid", s);
  prefs.putString("pass", p);
  prefs.end();
  Serial.printf("[wifi] 已保存 ssid=\"%s\" pass=%d 位，2 秒后重启…\n", s.c_str(), p.length());
  delay(2000);
  ESP.restart();
}

static void processCmd(String line) {
  line.trim();
  if (!line.length()) return;
  String lower = line;
  lower.toLowerCase();

  if (lower == "help" || lower == "?") {
    Serial.println("命令：");
    Serial.println("  scan                  扫描 2.4GHz 热点");
    Serial.println("  wifi <ssid> <pass>    保存 WiFi 并重启");
    Serial.println("  status                打印当前状态");
    Serial.println("  invert                反转 DO 极性（干湿判断反了就用这个）");
    Serial.println("  watch                 连续 6 秒打印 DO 电平，用来调电位器");
    Serial.println("  probe                 5 秒探针活性自检（判断 DO 有没有信号）");
    Serial.println("  pwr <秒>              间歇供电：每 N 秒才给探针通电一次（10~86400）");
    Serial.println("  pwr off               关闭间歇供电，模块恢复常电");
    Serial.println("  lv                    打印 8 级标定表与当前等级");
    Serial.println("  lv <0-8>              把当前电压记录为第 N 级（0=缺水）");
    Serial.println("  lvclear               恢复出厂标定表");
    Serial.println("  lvsrc 0|1             8 级判定来源：0=DO(GPIO4)  1=AO(GPIO5)");
    Serial.println("  aodetect              重新检测 AO 有没有接在 GPIO5");
    Serial.println("  lvdry                 记录空箱点（两点快速校准第 1 步）");
    Serial.println("  lvfull                记录满水点并立即重算（第 2 步）");
    Serial.println("  detect                重新识别供电接法（VCC 接 3V3 还是接 GPIO）");
    Serial.println("  pwrpin <n>            手动指定 VCC 接在哪个 GPIO（6~13）");
    Serial.println("  clear                 清除 WiFi 配置");
    Serial.println("  reboot                重启");
  } else if (lower == "scan") {
    cmdScan();
  } else if (lower == "status") {
    cmdStatus();
  } else if (lower == "invert") {
    probeInvert = !probeInvert;
    prefs.begin("wifi", false);
    prefs.putBool("invert", probeInvert);
    prefs.end();
    wet = wetFromRaw(rawStable);
    Serial.printf("[probe] 极性已%s，现在 wet=%d（raw=%d）\n",
                  probeInvert ? "反转" : "恢复", wet ? 1 : 0, rawStable);
  } else if (lower == "probe") {
    Serial.println("[probe] 5 秒活性自检开始 —— 请在这 5 秒内切换探针状态（离水 <-> 入水）");
    int      last  = digitalRead(PIN_DO);
    int      mn    = last, mx = last;
    uint32_t edges = 0;
    uint32_t t0    = millis();
    uint32_t tick  = 0;
    while (millis() - t0 < 5000) {
      int v = digitalRead(PIN_DO);
      if (v != last) { edges++; last = v; }
      if (v < mn) mn = v;
      if (v > mx) mx = v;
      if (millis() - t0 >= tick) {
        tick += 500;
        Serial.printf("  t=%4lums raw=%d edges=%lu\n",
                      (unsigned long)(millis() - t0), v, (unsigned long)edges);
      }
      delay(10);
    }
    Serial.printf("[probe] 结果: 跳变 %lu 次, 电平范围 %d..%d, 当前 %d\n",
                  (unsigned long)edges, mn, mx, last);
    if (edges == 0) {
      Serial.println("[probe] ! 5 秒内 DO 毫无变化 —— 按顺序查：");
      Serial.println("        1) 模块 VCC/GND 是否真的供上电（模块上的电源灯亮不亮）");
      Serial.println("        2) DO 那根线是不是插在 GPIO4（不是 GPIO5/AO 那根）");
      Serial.println("        3) 蓝色电位器是不是拧到某一端极限了，反拧半圈再试");
      Serial.println("        4) 探针两根镍条是否被夹子/水汽短接在一起");
    } else {
      Serial.printf("[probe] DO 有 %lu 次跳变，信号通路正常；极性=%s\n",
                    (unsigned long)edges,
                    probeInvert ? "反转(湿=HIGH)" : "正常(湿=LOW)");
    }
  } else if (lower == "pwr" || lower.startsWith("pwr ")) {
    if (lower == "pwr") {
      Serial.printf("[pwr] 接线=%s  间歇供电=%s  间隔=%lus  下次=%lds\n",
                    pwrWired ? "VCC->GPIO(可断电)"
                             : (pwrFault ? "未识别(检查 VCC/GND)" : "VCC->3V3(常电)"),
                    pwrActive() ? "开" : "关", (unsigned long)pwrInterval,
                    pwrActive() ? (long)((int32_t)(pwrNextAt - millis()) / 1000) : -1L);
      Serial.printf("[pwr] 控制脚=GPIO%d  自动识别=%s\n", pwrPin, pwrAuto ? "开" : "关");
      Serial.println("      用法: pwr <秒>  开启并设间隔（10~86400）");
      Serial.println("            pwr off   关闭，恢复常电");
      Serial.println("            detect    重新识别接线方案");
    } else {
      String arg = lower.substring(4);
      arg.trim();
      prefs.begin("wifi", false);
      if (arg == "off") {
        pwrCycle = false;
        prefs.putBool("pwr", false);
        pwrPinInit();
        Serial.println("[pwr] 已关闭间歇供电，模块恢复常电");
      } else {
        long v = arg.toInt();
        pwrInterval = (uint32_t)constrain(v, 10, 86400);
        pwrCycle = true;
        pwrNextAt = millis();
        prefs.putBool("pwr", true);
        prefs.putULong("pwrsec", pwrInterval);
        if (!pwrWired) {
          Serial.println("[pwr] ! 当前是常电接法（VCC 接 3V3），固件无法断电");
          Serial.println("      把 VCC 改接到 GPIO6 后输入 detect 重新识别，或 pwrpin 6 手动指定");
        } else {
          Serial.printf("[pwr] 已开启，每 %lus 检测一次（控制脚 GPIO%d）\n",
                        (unsigned long)pwrInterval, pwrPin);
        }
      }
      prefs.end();
    }
  } else if (lower == "lv") {
    Serial.printf("[lv] 模式=%s  自动=%s  DO表=%s AO表=%s  当前=%d 级\n",
                  lvModeName(lvSrc), lvAuto ? "开" : "关",
                  lvOnDo ? "有效" : "无效", lvOnAo ? "有效" : "无效", lvCur);
    Serial.printf("[lv] 三路判定: DO=%d 级  AO=%d 级  融合=%d 级  %s\n",
                  lvDoLevel, lvAoLevel, lvAoDoLevel,
                  lvMismatch ? "!! 两路差 >= 2 级，检查探针/接线/模块" : "两路一致");
    Serial.printf("[lv] 实时电压: DO=%umV  AO=%umV%s\n", doMv, aoMv,
                  lvOpen ? "   !! 引脚读数贴电源轨，接线可能断开" : "");
    Serial.printf("[lv] 实测标记: DO=0x%03X AO=0x%03X   自动端点=%s  观测 min=%u max=%u (%s/%s)\n",
                  lvMarkDo, lvMarkAo, lvAutoEp ? "开" : "关", obsMin, obsMax,
                  obsMinOk ? "有" : "无", obsMaxOk ? "有" : "无");
    if (lvDryRef > 100 && lvFullRef > 100)
      Serial.printf("     两点: 空箱=%umV  满水=%umV\n", lvDryRef, lvFullRef);
    Serial.println("     ---- DO 表 ----");
    for (int i = 0; i <= LV_N; i++) {
      if (i == 0)
        Serial.printf("     0 缺水  %4umV\n", lvMvDo[0]);
      else
        Serial.printf("     %d 级   %4umV   分界 %umV\n",
                      i, lvMvDo[i], lvThTbl(lvMvDo, i - 1));
    }
    if (lvOnAo) {
      Serial.println("     ---- AO 表 ----");
      for (int i = 0; i <= LV_N; i++) {
        if (i == 0)
          Serial.printf("     0 缺水  %4umV\n", lvMvAo[0]);
        else
          Serial.printf("     %d 级   %4umV   分界 %umV\n",
                        i, lvMvAo[i], lvThTbl(lvMvAo, i - 1));
      }
    }
  } else if (lower.startsWith("lv ")) {
    // 一次把两个通道都记下来：DO 进 DO 表、AO 进 AO 表。
    // 一趟 1->8 浇水测试即可同时得到三种模式的完整数据。
    int g = lower.substring(3).toInt();
    if (g >= 0 && g <= LV_N) {
      uint16_t mvD = lvReadDo();
      uint16_t mvA = aoOn ? lvReadAo() : 0;
      bool dD = false, dA = false;
      doMv = mvD;
      if (aoOn) aoMv = mvA;
      lvMvDo[g] = mvD;
      lvMarkDo |= (1 << g);
      lvFill(lvMvDo, lvMarkDo);
      lvOnDo = lvTableOkTbl(lvMvDo, &dD); lvDescDo = dD;
      if (aoOn) {
        lvMvAo[g] = mvA;
        lvMarkAo |= (1 << g);
        lvFill(lvMvAo, lvMarkAo);
        lvOnAo = lvTableOkTbl(lvMvAo, &dA); lvDescAo = dA;
      }
      prefs.begin("wifi", false);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      if (aoOn) {
        prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
        prefs.putBool("lvonalt", lvOnAo);
      }
      prefs.end();
      lvCur = 0; lvHold = 0; lvUpdate(doMv, aoMv);
      Serial.printf("[lv] 第 %d 级  DO=%umV(%s)  AO=%umV(%s)\n",
                    g, mvD, lvOnDo ? "表完整" : "表未完整",
                    mvA, aoOn ? (lvOnAo ? "表完整" : "表未完整") : "未接");
    } else {
      Serial.println("[lv] 用法: lv <0-8>");
    }
  } else if (lower == "aodetect" || lower == "ao") {
    Serial.println("[ao] 正在检测 GPIO5 上有没有接 AO…");
    aoDetect(true);
  } else if (lower == "lvsrc") {
    Serial.println("[lv] 用法: lvsrc 0|1|2   (0=DO 1=AO 2=AODO)   或 lvsrc auto");
  } else if (lower.startsWith("lvsrc ")) {
    String a = lower.substring(6);
    a.trim();
    if (a == "auto") {
      prefs.begin("wifi", false);
      lvAuto = true;
      prefs.putBool("lvauto", true);
      prefs.end();
      aoAutoPick();
      Serial.printf("[lv] 恢复自动模式 -> %s\n", lvModeName(lvSrc));
    } else {
      prefs.begin("wifi", false);
      lvAuto = false;
      lvSetSrc((uint8_t)a.toInt());
      prefs.putBool("lvauto", false);
      prefs.putUChar("lvsrc", lvSrc);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
      prefs.putBool("lvonalt", lvOnAo);
      prefs.end();
      Serial.printf("[lv] 判定模式 -> %s  (DO表%s / AO表%s)\n",
                    lvModeName(lvSrc), lvOnDo ? "有效" : "无效",
                    lvOnAo ? "有效" : "无效");
    }
  } else if (lower == "lvdry") {
    lvDryRef = lvReadDo();
    doMv = lvDryRef;
    prefs.begin("wifi", false);
    prefs.putUShort("lvdry", lvDryRef);
    prefs.end();
    Serial.printf("[lv] 空箱点 = %umV（AO 同步 %umV；把水加到金属顶端，输入 lvfull）\n",
                  lvDryRef, aoOn ? lvReadAo() : 0);
  } else if (lower == "lvfull") {
    lvFullRef = lvReadDo();
    doMv = lvFullRef;
    prefs.begin("wifi", false);
    prefs.putUShort("lvfull", lvFullRef);
    if (lvDryRef > 100) {
      lvRescale(lvDryRef, lvFullRef);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      Serial.printf("[lv] 满水点 = %umV，已重算：", lvFullRef);
      for (int i = 0; i <= LV_N; i++) Serial.printf(" %u", lvMvDo[i]);
      Serial.println();
    } else {
      Serial.println("[lv] 还缺空箱点，先输入 lvdry");
    }
    prefs.end();
  } else if (lower == "lvclear") {
    for (int i = 0; i <= LV_N; i++) lvMvDo[i] = LV_DEF[i];
    lvOnDo = lvTableOkTbl(lvMvDo, &lvDescDo);
    lvCur = 0; lvHold = 0;
    lvUpdate(lvReadDo(), lvReadAo());
    prefs.begin("wifi", false);
    lvDryRef = 0; lvFullRef = 0;
    prefs.putUShort("lvdry", 0);
    prefs.putUShort("lvfull", 0);
    prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
    prefs.putBool("lvon", lvOnDo);
    prefs.end();
    Serial.println("[lv] 已恢复 DO 出厂标定表（AO 表不动，用 lvclearao 清）");
  } else if (lower == "lvmark") {
    prefs.begin("wifi", false);
    lvMarkDo = 0; lvMarkAo = 0;
    lvOnDo = false; lvOnAo = false;
    lvDryRef = 0; lvFullRef = 0;
    obsMinOk = false; obsMaxOk = false;
    prefs.putUShort("lvmark", 0);
    prefs.putUShort("lvmarkao", 0);
    prefs.putBool("lvon", false);
    prefs.putBool("lvonalt", false);
    prefs.putUShort("lvdry", 0);
    prefs.putUShort("lvfull", 0);
    prefs.end();
    lvCur = 0; lvHold = 0;
    Serial.println("[lv] 新校准开始：标记已清零，逐级 lv <n> 标定，标 2 级以上自动补全");
  } else if (lower == "lvobs") {
    if (obsMinOk && obsMaxOk && obsMax > obsMin + 40) {
      lvDryRef = obsMin; lvFullRef = obsMax;
      lvRescale(obsMin, obsMax);
      prefs.begin("wifi", false);
      prefs.putUShort("lvdry", lvDryRef);
      prefs.putUShort("lvfull", lvFullRef);
      prefs.putBytes("lvtbl", lvMvDo, sizeof(lvMvDo));
      prefs.putBool("lvon", lvOnDo);
      prefs.end();
      Serial.printf("[lv] 按观测端点校准：空箱=%u 满水=%u\n", obsMin, obsMax);
    } else {
      Serial.println("[lv] 观测端点还不全 —— 水位在最低和最高各停 10 秒以上");
    }
  } else if (lower == "lvautoep") {
    Serial.printf("[lv] 自动端点校准当前 %s，用法: lvautoep 0|1\n", lvAutoEp ? "开" : "关");
  } else if (lower.startsWith("lvautoep ")) {
    lvAutoEp = lower.substring(9).toInt() != 0;
    obsMinOk = false; obsMaxOk = false;
    prefs.begin("wifi", false);
    prefs.putBool("lvautoep", lvAutoEp);
    prefs.end();
    Serial.printf("[lv] 自动端点校准 -> %s\n", lvAutoEp ? "开" : "关");
  } else if (lower == "lvclearao") {
    for (int i = 0; i <= LV_N; i++) lvMvAo[i] = 0;
    lvOnAo = false;
    lvCur = 0; lvHold = 0;
    prefs.begin("wifi", false);
    prefs.putBytes("lvalt", lvMvAo, sizeof(lvMvAo));
    prefs.putBool("lvonalt", false);
    prefs.end();
    lvUpdate(lvReadDo(), lvReadAo());
    Serial.println("[lv] 已清空 AO 标定表");
  } else if (lower == "detect" || lower == "pwrdetect") {
    Serial.println("[pwr] 正在识别供电接法…");
    pwrDetect(true);
    pwrPinInit();
    if (pwrActive()) pwrNextAt = millis();
  } else if (lower.startsWith("pwrpin ")) {
    int g = lower.substring(7).toInt();
    if (g >= 0 && g <= 48) {
      pwrPin   = g;
      pwrWired = true;
      pwrAuto  = false;
      pwrFault = false;
      prefs.begin("wifi", false);
      prefs.putInt("pwrpin", pwrPin);
      prefs.putBool("pwrauto", false);
      prefs.end();
      pwrPinInit();
      Serial.printf("[pwr] 已手动指定 VCC 接在 GPIO%d\n", pwrPin);
    } else {
      Serial.println("[pwr] 用法: pwrpin <引脚号>");
    }
  } else if (lower == "watch") {
    Serial.println("[watch] 采样 6 秒，每 200ms 打印一次 raw（拧电位器时看这里）…");
    watchUntil = millis() + 6000;
  } else if (lower == "reboot") {
    Serial.println("[sys] 重启…");
    delay(200);
    ESP.restart();
  } else if (lower == "clear") {
    prefs.begin("wifi", false);
    prefs.remove("ssid");
    prefs.remove("pass");
    prefs.end();
    Serial.println("[wifi] 已清除，重启后进入 AP 配网模式");
    delay(600);
    ESP.restart();
  } else if (lower.startsWith("wifi ")) {
    cmdWifi(line.substring(5));
  } else {
    Serial.printf("[cli] 未知命令: %s（输入 help 查看）\n", line.c_str());
  }
}

static void handleSerial() {
  static String buf;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') { processCmd(buf); buf = ""; }
    else if (buf.length() < 160) buf += c;
  }
}

// ---------------------------------------------------------------- setup
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println();
  Serial.println("=====================================");
  Serial.printf("  鱼缸水位检测器  fw %s\n", FW_VERSION);
  Serial.println("=====================================");

  pinMode(PIN_DO, INPUT_PULLUP);
  analogSetPinAttenuation(PIN_DO, ADC_11db);   // 软阈值模式要读 DO 的模拟电压
  analogSetPinAttenuation(PIN_AO, ADC_11db);

  prefs.begin("wifi", true);
  cfgSsid = prefs.getString("ssid", "");
  cfgPass = prefs.getString("pass", "");
  aoOn    = prefs.getBool("ao", false);
  calDry  = prefs.getUShort("caldry", 0);
  calWet  = prefs.getUShort("calwet", 0);
  spanMm  = prefs.getUShort("span", 40);
  // 实测本模块（2026-12-11，短接/开路对照 34 次翻转）：
  //   短接（浸水）= HIGH，开路（干燥）= LOW  —— 与原始文档描述相反。
  // 故默认 probeInvert=true。换到极性相反的批次时用 UI「手动反转极性」或串口 invert。
  probeInvert = prefs.getBool("invert", true);
  polarDry = (int8_t)prefs.getChar("pdry", -1);
  polarWet = (int8_t)prefs.getChar("pwet", -1);
  softMode = prefs.getBool("soft", true);
  softDry  = prefs.getUShort("smdry", 0);
  softWet  = prefs.getUShort("smwet", 0);
  softTh   = prefs.getUShort("smth", 705);
  softHigh = prefs.getBool("smhigh", true);
  pwrCycle = prefs.getBool("pwr", false);
  pwrInterval = prefs.getULong("pwrsec", 3600);
  lvDryRef  = prefs.getUShort("lvdry", 0);
  lvFullRef = prefs.getUShort("lvfull", 0);
  lvSrc     = prefs.getUChar("lvsrc", 0);
  if (lvSrc > 2) lvSrc = 0;          // 0=DO 1=AO 2=AODO
  lvAuto    = prefs.getBool("lvauto", true);
  lvOnDo      = prefs.getBool("lvon", false);
  lvOnAo   = prefs.getBool("lvonalt", false);
  if (prefs.getBytes("lvtbl", lvMvDo, sizeof(lvMvDo)) != sizeof(lvMvDo))    lvOnDo = false;
  if (prefs.getBytes("lvalt", lvMvAo, sizeof(lvMvAo)) != sizeof(lvMvAo)) lvOnAo = false;
  lvMarkDo  = prefs.getUShort("lvmark", 0x1FF);
  lvMarkAo  = prefs.getUShort("lvmarkao", 0x1FF);
  lvAutoEp  = prefs.getBool("lvautoep", true);
  if (lvMarkDo > 0x1FF) lvMarkDo = 0x1FF;
  if (lvMarkAo > 0x1FF) lvMarkAo = 0x1FF;
  // 出厂表 LV_DEF 是 DO 的曲线形状，AO 量程完全不同，不能套用。
  // 所以只有在「两张表都没有」的首次开机场景才装出厂表。
  if (!lvOnDo && !lvOnAo) {
    for (int i = 0; i <= LV_N; i++) lvMvDo[i] = LV_DEF[i];
    lvOnDo = lvTableOkTbl(lvMvDo, &lvDescDo);
    lvMarkDo = 0x1FF;          // 出厂模板视为「九级齐全」
  }
  if (lvOnDo) lvOnDo = lvTableOkTbl(lvMvDo, &lvDescDo);
  if (lvOnAo) lvOnAo = lvTableOkTbl(lvMvAo, &lvDescAo);
  pwrAuto  = prefs.getBool("pwrauto", true);
  pwrPin   = prefs.getInt("pwrpin", PIN_PWR_DEF);
  pwrWired = prefs.getBool("pwrwire", true);
  prefs.end();
  if (pwrInterval < 10)     pwrInterval = 10;
  if (pwrInterval > 86400)  pwrInterval = 86400;

  // ---- 接线自动识别：AO 有没有接 ----
  aoDetect(false);      // 走防抖：连续两次一致才改，开机瞬间的浮动读数不会误判
  aoAutoPick();

  // ---- 供电接法自动识别：两种方案共用同一份固件 ----
  if (pwrAuto) {
    pwrDetect(true);
  } else {
    Serial.printf("[pwr] 手动指定：VCC -> %s GPIO%d\n",
                  pwrWired ? "GPIO" : "3V3", pwrPin);
  }
  pwrPinInit();
  if (pwrActive()) pwrNextAt = millis();   // 间歇模式：立刻做第一次检测
  if (spanMm < 5) spanMm = 40;

  // 板载灯自检：绿→红→蓝
  neopixelWrite(PIN_RGB, 0, 60, 0); delay(160);
  neopixelWrite(PIN_RGB, 60, 0, 0); delay(160);
  neopixelWrite(PIN_RGB, 0, 0, 60); delay(160);
  neopixelWrite(PIN_RGB, 0, 0, 0);

  if (!connectSTA(15000)) {
    Serial.println("[wifi] STA 失败，切到 AP 配网模式");
    startAP();
  } else {
    Serial.printf("[wifi] 已连接 %s  IP=%s  RSSI=%d\n",
                  WiFi.SSID().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
  }

  if (MDNS.begin(HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[mdns] http://%s.local\n", HOSTNAME);
  }

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASS);
  ArduinoOTA.onStart([]() {
    Serial.println("[ota] ArduinoOTA 开始");
    ledOverrideUntil = millis() + 120000;
    ledWrite(0, 40, 120);
  });
  ArduinoOTA.onProgress([](unsigned int p, unsigned int t) {
    static int last = -1;
    int pct = t ? (int)(p * 100 / t) : 0;
    if (pct / 10 != last) { last = pct / 10; Serial.printf("[ota] %d%%\n", pct); }
  });
  ArduinoOTA.onEnd([]() { Serial.println("\n[ota] 完成，重启"); });
  ArduinoOTA.onError([](ota_error_t e) { Serial.printf("[ota] 错误 %u\n", e); });
  ArduinoOTA.begin();

  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
  });
  server.on("/vue.js", HTTP_GET, handleVue);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/scan", HTTP_GET, handleScan);
  server.on("/api/wifi", HTTP_POST, handleWifiSave);
  server.on("/api/led", HTTP_GET, handleLed);
  server.on("/api/calib", HTTP_GET, handleCalib);
  server.on("/api/pin", HTTP_GET, handlePin);
  server.on("/api/scanpwr", HTTP_GET, handleScanPwr);
  server.on("/api/reboot", HTTP_GET, handleReboot);
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);

  server.onNotFound([]() {
    if (server.uri() == "/favicon.ico") { server.send(204); return; }
    server.send(404, "text/plain", "not found");
  });

  server.begin();
  Serial.printf("[http] http://%s/\n",
                (apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString()).c_str());

  changeAt  = millis();
  rawStable = digitalRead(PIN_DO);
  doMv      = adcAvg(21, 5);
  lvCur     = 0;
  lvHold    = 0;
  lvUpdate(doMv, aoMv);
  wet       = lvActiveOk() ? (lvCur > 0) : wetFromRaw(rawStable);
  ledApply();

  Serial.printf("[probe] DO=%s  极性=%s  判定=%s\n",
                rawStable ? "HIGH" : "LOW",
                probeInvert ? "反转(湿=HIGH)" : "正常(湿=LOW)",
                wet ? "有水" : "缺水");
  Serial.printf("[pwr] 接线=%s  供电=%s  间隔=%lus  控制脚=GPIO%d\n",
                pwrWired ? "VCC->GPIO(可断电)"
                         : (pwrFault ? "未识别(检查 VCC/GND)" : "VCC->3V3(常电)"),
                pwrActive() ? "间歇(脉冲检测)" : "常电",
                (unsigned long)pwrInterval, pwrPin);
  Serial.printf("[probe] 模式=%s 阈值=%umV 干燥点=%umV 浸水点=%umV\n",
                softMode ? "软阈值(ADC)" : "数字(DO)",
                softTh, softDry, softWet);
  Serial.printf("[lv] 8 级标定=%s  当前=%d 级  DO=%umV\n",
                lvOnDo ? "已启用" : "未启用", lvCur, doMv);
  if (lvDryRef > 100 && lvFullRef > 100)
    Serial.printf("[lv] 两点校准来源: 空箱=%umV 满水=%umV\n", lvDryRef, lvFullRef);
  Serial.printf("[lv] 表: 0=%u 1=%u 2=%u 3=%u 4=%u 5=%u 6=%u 7=%u 8=%u\n",
                lvMvDo[0], lvMvDo[1], lvMvDo[2], lvMvDo[3], lvMvDo[4],
                lvMvDo[5], lvMvDo[6], lvMvDo[7], lvMvDo[8]);
  Serial.printf("[probe] 学习点: 离水=%d 浸水=%d  %s\n",
                polarDry, polarWet,
                (polarDry >= 0 && polarWet >= 0 && polarDry != polarWet)
                  ? "(已学习)" : "(未学习，用默认极性)");

  const esp_partition_t *p = esp_ota_get_running_partition();
  Serial.printf("[boot] 运行分区: %s\n", p ? p->label : "?");
}

// ---------------------------------------------------------------- loop
void loop() {
  handleSerial();
  server.handleClient();
  ArduinoOTA.handle();

  probeTick();

  uint32_t now = millis();
  if (now - aoDetectAt >= 5000) { aoDetectAt = now; aoDetect(false); }

  if (watchUntil && now < watchUntil) {
    static uint32_t lastW = 0;
    if (now - lastW >= 200) {
      lastW = now;
      Serial.printf("[watch] raw=%d  wet=%d  ao=%umV\n", rawStable, wet ? 1 : 0, aoMv);
    }
  } else if (watchUntil) {
    watchUntil = 0;
    Serial.println("[watch] 结束");
  }
  if (now - sampleAt >= SAMPLE_MS) {
    uint32_t dt = (now - sampleAt) / 1000;
    if (dt) { if (wet) wetSecs += dt; else drySecs += dt; }
    sampleAt = now;
    pushSample();
    ledApply();
  }
}
