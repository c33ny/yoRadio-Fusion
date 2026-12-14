#include "battery.h"

Battery battery;

/* 18650 放电曲线（电芯电压 → 剩余容量）。
   线性映射在 3.7~3.9V 区间误差最大，而这段恰好是设备的主要工作区，
   所以用分段表线性插值。数值偏保守：宁可早报低电，也不要放着电芯过放
   （板上没有 DW01/8205 保护电路）。 */
static const uint16_t kSocMv[]  = { 4200, 4100, 4000, 3900, 3800, 3700, 3600, 3500, 3400, 3300, 3200, 3000 };
static const uint8_t  kSocPct[] = {  100,   90,   80,   70,   56,   42,   28,   17,    9,    4,    1,    0 };
static const uint8_t  kSocN     = sizeof(kSocMv) / sizeof(kSocMv[0]);

static uint8_t mvToPercent(uint16_t mv) {
  if (mv >= kSocMv[0]) return 100;
  if (mv <= kSocMv[kSocN - 1]) return 0;
  for (uint8_t i = 1; i < kSocN; i++) {
    if (mv >= kSocMv[i]) {
      const uint16_t hiMv = kSocMv[i - 1], loMv = kSocMv[i];
      const uint8_t  hiPc = kSocPct[i - 1], loPc = kSocPct[i];
      const uint16_t span = hiMv - loMv;
      if (span == 0) return hiPc;
      return (uint8_t)(loPc + ((uint32_t)(mv - loMv) * (hiPc - loPc) + span / 2) / span);
    }
  }
  return 0;
}

void Battery::_sample() {
  /* 前两次读数是丢弃的：ADC 刚切到本通道时采样保持电路尚未稳定，
     首读通常偏低。之后取 16 次平均，抑制 100k 源阻抗带来的抖动。 */
  analogReadMilliVolts(BATTERY_PIN);
  analogReadMilliVolts(BATTERY_PIN);

  const uint8_t n = 16;
  uint32_t sum = 0;
  for (uint8_t i = 0; i < n; i++) sum += analogReadMilliVolts(BATTERY_PIN);
  const uint32_t pinMv = sum / n;

  // 引脚电压还原成电芯电压，并套用标定系数
  uint32_t cellMv = (pinMv * BATTERY_DIV * BATTERY_CAL_PCT + 50) / 100;
  if (cellMv > 6000) cellMv = 6000;   // 钳位，防止异常值撑爆显示

  _mv      = (uint16_t)cellMv;
  _present = (_mv >= BATTERY_ABSENT_MV);
  _pct     = _present ? mvToPercent(_mv) : 0;
}

void Battery::init() {
  analogReadResolution(12);
  /* 必须单独给本脚设 11dB 档：满电经分压为 2.1V，
     0dB 档输入上限约 950mV，会把读数一路顶到饱和、恒显 100%。
     用 analogSetPinAttenuation 而非全局 analogSetAttenuation，
     以免影响光敏电阻等其它 ADC 用途。 */
  analogSetPinAttenuation(BATTERY_PIN, ADC_11db);
  _sample();
  _nextRead = millis() + BATTERY_SAMPLE_MS;
}

void Battery::loop() {
  const uint32_t now = millis();
  // 用有符号差比较，天然处理 millis() 回绕
  if ((int32_t)(now - _nextRead) < 0) return;
  _sample();
  // 低电时缩短周期，插上充电器能较快反映到图标
  _nextRead = now + (_present && _mv < BATTERY_LOW_MV ? 2000 : BATTERY_SAMPLE_MS);
}
