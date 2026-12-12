/* ============================================================================
 *  config.h  —  鱼缸水位检测器 配置中心
 *  硬件: ESP32-S3 SuperMini + LM393 比较器模块(仅 DO) + 双不锈钢探针
 *  改这里就够了，不用动 main.cpp
 * ==========================================================================*/
#pragma once

/* ---------------------------------------------------------------- 固件信息 */
#define FW_NAME          "WaterLevelMonitor"
#define FW_VERSION       "1.0.0"

/* ---------------------------------------------------------------- 硬件引脚 */
#define PIN_PROBE_DO     4        // LM393 DO -> GPIO4 (板载丝印 4)
#define PROBE_ACTIVE_LOW 1        // 1 = 浸水时 DO 为低电平(0)  <-- 本方案默认
                                  // 0 = 浸水时 DO 为高电平(1)
#define PIN_PROBE_PULLUP 1        // DO 线内部上拉，防模块开漏/悬空乱跳

/* 板载指示灯：Alinan 款 SuperMini 带 1 颗 WS2812
 * LED_MODE: 0=不用  1=普通 GPIO LED  2=WS2812(需 core>=2.0.5)
 * 若编译报 neopixelWrite 未定义，把 LED_MODE 改成 1 */
#define LED_MODE         2
#define PIN_LED_GPIO     48       // LED_MODE=1 时使用
#define PIN_LED_RGB      48       // WS2812 数据脚；个别批次是 8，点不亮就改 8
#define LED_BRIGHTNESS   48       // 0~255，夜里太刺眼就调低

/* 蜂鸣器（无源=方波驱动；有源=给电平即可） */
#define ENABLE_BUZZER        0    // 没有蜂鸣器就保持 0
#define PIN_BUZZER           5
#define BUZZER_ACTIVE_HIGH   1
#define BUZZER_USE_TONE      1    // 1=无源蜂鸣器  0=有源蜂鸣器
#define BUZZER_TONE_HZ       2700

/* ------------------------------------------------------------ 采样与判定 */
#define SAMPLE_INTERVAL_MS    200   // 每 200ms 采一次 DO
#define DEBOUNCE_COUNT        5     // 连续 5 次一致(约 1s)才认可电平变化
#define BOOT_STABILIZE_MS     1500  // 上电稳定期，期间不判定
#define LOW_CONFIRM_MS        3000  // 缺水需持续 3s 才报警(滤掉水面波动)
#define NORMAL_CONFIRM_MS     2000  // 回水需持续 2s 才解除报警

/* 接线异常识别：缺水状态下 DO 疯狂翻转 => 探针悬空/接触不良 */
#define FAULT_FLAP_WINDOW_MS  60000
#define FAULT_FLAP_THRESHOLD  30

/* ---------------------------------------------------------------- 报警节拍 */
#define ALARM_BEEP_ON_MS      200     // 响 200ms
#define ALARM_BEEP_OFF_MS     1800    // 停 1.8s
#define ALARM_RESTATE_MS      600000  // 每 10 分钟重新计数一次报警次数

/* ------------------------------------------------------------------ 网络 */
#define WIFI_SSID         "YOUR_WIFI_SSID"      // <<< 改这里
#define WIFI_PASS         "YOUR_WIFI_PASSWORD"  // <<< 改这里
#define WIFI_HOSTNAME     "water-level"         // 可用 http://water-level.local
#define WIFI_CONNECT_MS   20000                 // 连不上就开热点

#define AP_FALLBACK       1                     // 连不上 WiFi 时开配置热点
#define AP_SSID           "WaterLevel-Setup"
#define AP_PASS           "12345678"            // 至少 8 位

#define WEB_PORT          80
#define ENABLE_OTA        1
#define OTA_HOSTNAME      "water-level"
#define OTA_PASSWORD      "waterota"            // <<< 改这里
#define OTA_PORT          3232

/* ------------------------------------------------------------------ MQTT */
/* 默认关闭。要用请装库 PubSubClient，再把 ENABLE_MQTT 改成 1 */
#define ENABLE_MQTT       0
#define MQTT_HOST         "192.168.1.10"
#define MQTT_PORT         1883
#define MQTT_USER         ""
#define MQTT_PASS         ""
#define MQTT_BASE_TOPIC   "water/tank"          // 状态发到 water/tank/state
#define MQTT_HA_DISCOVERY 1                     // Home Assistant 自动发现
