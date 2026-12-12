<div align="center">

# 鱼缸 8 级水位检测器

### <span style="color:#e53935;font-size:1.4em">⚠️ 本项目全部由 AI Agent 创建 ⚠️</span>

> 从固件代码、Web 控制台、接线图到全部文档，均由 AI Agent 自动生成与维护。

</div>

> [English](README_EN.md)

基于 **ESP32-S3 SuperMini + HW-103（LM393）比较器模块 + HW-080 叉形探针** 的鱼缸水位监测方案。
把「有水 / 没水」的二值开关升级成 **0–8 共 9 档水位计**，带一个内嵌在固件里的 Vue 网页控制台，
支持 WiFi 配网、mDNS、OTA 升级、三种判定模式和用户自助三步标定。

---

## 特性

- **8 级水位**（0 = 缺水，1–8 = 探针上的 8 条刻度线）
- **三种判定模式**，可自动识别或手动切换
  - `DO`：读 LM393 的数字脚（经 MCU ADC 读毫伏），噪声最小，日常推荐
  - `AO`：读模块的模拟脚，连续电压
  - `AODO`：两路独立判级 + 互检，可发现接线松动 / 探针故障
- **中位曲线模板**：四套硬件实测曲线的逐级中位数，换同款硬件误差压到 ±1 级
- **用户自助标定**：三步（离水 / 刚接触水 / 满水），中间级别自动补全；不必找 Agent
- **自动端点跟踪**：水位在最低、最高各停 10 秒即可自动重算量程
- **超量程提示**：电压超过当前表的 8 级点时明确提示，避免「水到一半就顶格」被误判成满水
- **Web 控制台**：Vue 3 压缩后直接嵌进固件，不依赖 CDN；实时曲线、标定表、模式切换、OTA
- **WiFi 配网**：连不上时自动开 `WaterLevel-Setup` 热点，浏览器填 SSID/密码
- **mDNS**：`http://waterlevel.local`
- **OTA**：ArduinoOTA + 网页 `POST /update` 上传固件
- **RGB 状态灯**：板载 WS2812（GPIO48），有水绿、缺水红
- **间歇供电**：VCC 接 GPIO 时可设置每 N 秒才给探针通电一次，大幅降低电解腐蚀
- **串口 CLI**：`scan` / `wifi` / `status` / `watch` / `probe` / `lv` / `lvmark` 等

---

## 硬件

| 器件 | 说明 |
|---|---|
| ESP32-S3 SuperMini | 4 MB Flash，无 PSRAM，原生 USB-CDC |
| HW-103 | LM393 比较器模块，带 DO / AO 输出和电位器 |
| HW-080 | 叉形镀镍探针，8 条横向刻度 |
| 杜邦线 | 3 根（DO / GND / VCC），可选第 4 根 AO |

### 接线

| 模块引脚 | ESP32-S3 |
|---|---|
| DO | GPIO4（必接） |
| AO | GPIO5（可选，接上才有 AO / AODO 模式） |
| GND | GND |
| VCC | 3V3（常电），或接 GPIO6–13 中任意一脚做间歇供电（固件自动识别） |

板载 LED 在 GPIO48。完整图文接线教程见 [`接线教程.html`](接线教程.html)。

---

## 快速开始

### 1. 编译烧录

需要 [PlatformIO Core](https://platformio.org/)：

```bash
pio run -e esp32-s3-supermini -t upload
```

首次用 USB 烧录（`platformio.ini` 里默认 `COM22`，按实际串口改）。

### 2. 配网

上电后如果没保存过 WiFi，会自动开热点：

1. 连 WiFi `WaterLevel-Setup`（密码 `waterlevel`）
2. 浏览器打开 `http://192.168.4.1`
3. 填入家里 WiFi 的 SSID 和密码，保存重启

也可以串口执行：

```
wifi <ssid> <pass>
```

### 3. 打开控制台

```
http://waterlevel.local
```

或串口 `status` 查看设备 IP。

### 4. 标定（关键）

新硬件请务必做一次三步标定，否则会出现「水到一半就显示 8 级」：

1. **完全离水** —— 探针整根拿出水面，等读数稳定 → 点「① 完全离水」
2. **刚接触水（1 级）** —— 水面刚好碰到探针最低端 → 点「② 刚接触水（1 级）」
3. **满水（8 级）** —— 水面到最上面那条线 → 点「③ 满水（8 级）」

标完第 1 和第 3 步表就生效，第 2 步强烈建议（它锚定低端形状，四套硬件的 1 级位置能差 3.7 倍）。
中间 2–7 级按模板形状自动补全，标定表里「来源」列会标出哪些是 `实测`、哪些是 `推算`。

标完从缺水加到满走一遍验证。若还想更省事：让水在最低、最高各停 10 秒，自动端点会自己重算量程。

---

## 三种模式怎么选

| 模式 | 用哪根线 | 场景 |
|---|---|---|
| DO | 只接 DO | 日常使用，抗噪最好 |
| AO | 只接 AO | 想拿连续电压自己算水位 |
| AODO | DO + AO 都接 | 抓非对称硬件故障、水面很抖的缸、做硬件对比 |

结论来自实测：**AODO 融合不会比单路更准**，AO 的噪声约为 DO 的 3.6 倍，
互检 2200 个样本里 0 次真报警（但能抓拔线瞬间的悬空）。日常用 DO + 标定就够了。

---

## 项目结构

```
.
├── src/main.cpp              # 固件主程序（WebServer / 判级 / 标定 / OTA / CLI）
├── include/
│   ├── config.h              # 早期配置头（历史保留）
│   └── web_ui.h              # 内嵌 Vue 控制台与 INDEX_HTML
├── data/
│   ├── vue.js                # Vue 3 生产版
│   └── vue.js.gz             # 嵌入固件的压缩版
├── partitions_ota.csv        # 双 OTA 分区表
├── platformio.ini            # PlatformIO 配置
├── tools/
│   ├── monitor.py            # 4Hz CSV 记录器（含模式与标定快照）
│   ├── analyze.py            # 三模式对比 / 跨硬件免校准误差分析
│   └── 开始记录.bat          # Windows 双击启动记录
├── assets/                   # 接线图、器件照片与生成脚本
├── firmware_v3.3.0.bin       # 当前固件（Only the latest release is published）
├── 接线教程.html             # 16 节图文接线与调试教程
├── 水位等级标定.md           # 14 节标定原理与四套硬件实测分析
├── 两种供电方案.md           # 常电 vs 间歇供电
└── README.md / README_EN.md  # 中英说明
```

---

## 分析工具

```bash
# 记录 15 分钟，每 0.25 秒一次
python tools/monitor.py data.csv 900 0.25 "DO-第5套"

# 分析平台段、三路误差、噪声
python tools/analyze.py data.csv

# 跨硬件免校准对比（需要 .meta.json）
python tools/analyze.py set1.csv set2.csv --expect 0
```

`monitor.py` 每发现标定表变化会写一条快照到 `<csv>.meta.json`，`analyze.py` 用它做跨硬件误差分析。

---

## 实测结论

详见 [`水位等级标定.md`](水位等级标定.md)。要点：

- 四套同型号硬件的 DO 跨度在 154–210 mV，差异主要来自**曲线形状**而非量程
- 用四套曲线的中位模板后，各套硬件两点校准误差全部进 **±1 级**
- 换同款硬件不标定，最大误差 +2 ~ +4 级；标定后 ±1 级
- AO 噪声是 DO 的 3.6 倍；AODO 融合不提升精度，只用于互检
- HW-103 的 DO 是 LM393 比较器输出，**每块模块的绝对电压都不同**，所以换硬件必须标定端点

---

## 安全 / 注意事项

- 默认 OTA / AP 密码写死为 `waterlevel`，仅适合本地实验。公开部署前请改掉 `src/main.cpp` 里的 `AP_PASS` 和 `OTA_PASS`。
- 探针长期通电会电解腐蚀，建议用间歇供电（VCC 接 GPIO，网页里设置周期）。
- 固件里的 WiFi 配置存在 ESP32 的 NVS 里，不随源码提交。

---

## 许可

个人项目，随意使用。文档中的器件照片版权归各自作者，见 `接线教程.html` 页脚。
