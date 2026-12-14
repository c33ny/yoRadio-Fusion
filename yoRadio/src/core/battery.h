#ifndef battery_h
#define battery_h

/* ==================================================================================
   板载电池电压检测（ES3C28P / ES3N28P 专用）

   原理图硬件（5-原理图_Schematic，U2/JP1 区域）：

        BAT+ ── R14 (200k) ──┬── IO9 (BAT_ADC) ── U1 pin14 (GPIO9 / ADC1_CH8)
                             │
                             ├── R15 (200k) ── GND
                             │
                             └── C16 (100nF) ── GND      ← 分压节点滤波
        IO9 进芯片脚旁另有 C15 (100nF) 就近去耦。

   1:1 等值分压，读数 ×2 即为电芯电压。满电 4.2V → 引脚 2.1V。
   IO9 = ADC1_CH8，属 ADC1，与 WiFi 射频不冲突（ADC2 在射频开启时会失效）。

   IO9 未引出到任何外部连接器（UART/I2C/扩展 IO 三座均无此脚），
   只能从 R14 与 R15 的连接点或 U1 第 14 脚接触。

   R14‖R15 = 100k 源阻抗高于 ESP32 采样保持电路推荐值，读数可能偏低几个百分点；
   板载 C16 + C15 已构成两级滤波，**不需要再外加电容**。
   若仍有偏差，用 BATTERY_CAL_PCT 按万用表实测值标定即可。
   ================================================================================== */

#include "options.h"
#include <Arduino.h>

/* 下列参数均可在 myoptions.h 中覆盖（options.h 已先引入 myoptions.h）。 */

#ifndef BATTERY_PIN
  #define BATTERY_PIN       9       // IO9 = BAT_ADC
#endif
#ifndef BATTERY_DIV
  #define BATTERY_DIV       2       // R14 = R15 = 200k，1:1 分压
#endif
#ifndef BATTERY_LOW_MV
  #define BATTERY_LOW_MV    3400    // 低电阈值：低于此值图标闪烁 + 屏幕提示
#endif
#ifndef BATTERY_ABSENT_MV
  #define BATTERY_ABSENT_MV 2500    // 低于此值判定为未接电池
#endif
#ifndef BATTERY_CAL_PCT
  #define BATTERY_CAL_PCT   100     // 读数偏低的补偿百分比，偏低 8% 则填 108
#endif
#ifndef BATTERY_SAMPLE_MS
  #define BATTERY_SAMPLE_MS 5000    // 正常采样周期
#endif

class Battery {
  public:
    void     init();
    void     loop();
    uint16_t voltageMv() const { return _mv; }
    uint8_t  percent()   const { return _pct; }
    bool     present()   const { return _present; }
    bool     low()       const { return _present && _mv < BATTERY_LOW_MV; }
  private:
    uint16_t _mv       = 0;
    uint8_t  _pct      = 0;
    bool     _present  = false;
    uint32_t _nextRead = 0;
    void     _sample();
};

extern Battery battery;

#endif
