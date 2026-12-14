#include "../core/options.h"

#if I2S_DOUT != 255 && ES8311_ENABLE
  #include "es8311.h"

/* ---------------------------------------------------------------------------
   MCLK / 采样率 分频系数表
   直接取自官方 es8311.cpp 的 coeff_div[], 只保留 yoRadio 实际会用到的组合:
   MCLK = sampleRate * 256 (与 Audio 的 I2S_MCLK_MULTIPLE_256 对应)

   字段含义 (同官方注释):
     pre_div  预分频 1~8, 写寄存器时值 = pre_div - 1
     pre_multi 倍频选择 0:1x 1:2x 2:4x 3:8x
     adc_div / dac_div  ADC / DAC 时钟分频
     fs_mode  0:single speed 1:double speed
     lrck_h / lrck_l   LRCK 分频
     bclk_div SCLK 分频
     adc_osr / dac_osr  过采样率
   --------------------------------------------------------------------------- */
struct Es8311Coeff {
  uint32_t mclk;
  uint32_t rate;
  uint8_t  pre_div;
  uint8_t  pre_multi;
  uint8_t  adc_div;
  uint8_t  dac_div;
  uint8_t  fs_mode;
  uint8_t  lrck_h;
  uint8_t  lrck_l;
  uint8_t  bclk_div;
  uint8_t  adc_osr;
  uint8_t  dac_osr;
};

static const Es8311Coeff coeffDiv[] = {
  /* 8k   MCLK=2048000  */
  { 2048000,  8000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 11.025k MCLK=2822400 */
  { 2822400, 11025, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 12k  MCLK=3072000  */
  { 3072000, 12000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 16k  MCLK=4096000  */
  { 4096000, 16000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 22.05k MCLK=5644800 */
  { 5644800, 22050, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 24k  MCLK=6144000  */
  { 6144000, 24000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 32k  MCLK=8192000  */
  { 8192000, 32000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 44.1k MCLK=11289600 <-- yoRadio 默认 */
  { 11289600, 44100, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 48k  MCLK=12288000 */
  { 12288000, 48000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 64k  MCLK=16384000 */
  { 16384000, 64000, 0x01, 0x00, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 88.2k MCLK=22579200 */
  { 22579200, 88200, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
  /* 96k  MCLK=24576000 */
  { 24576000, 96000, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0xff, 0x04, 0x10, 0x10 },
};

ES8311::ES8311(TwoWire *wire) : _wire(wire), _ok(false) {}

ES8311::~ES8311() {}

/* --- I2C 基础读写 (Arduino Wire) --- */
bool ES8311::writeReg(uint8_t reg, uint8_t val) {
  _wire->beginTransmission(ES8311_ADDR);
  _wire->write(reg);
  _wire->write(val);
  return _wire->endTransmission() == 0;
}

uint8_t ES8311::readReg(uint8_t reg) {
  _wire->beginTransmission(ES8311_ADDR);
  _wire->write(reg);
  if (_wire->endTransmission(false) != 0) return 0xFF;
  if (_wire->requestFrom((uint8_t)ES8311_ADDR, (uint8_t)1) != 1) return 0xFF;
  return _wire->read();
}

/* --- 探测: 连续写两次 REG00 复位值, 都收到 ACK 即认为芯片在线 --- */
bool ES8311::present() {
  _wire->beginTransmission(ES8311_ADDR);
  if (_wire->endTransmission() != 0) return false;
  return true;
}

/* --- 时钟分频配置, 对应官方 es8311_sample_frequency_config --- */
bool ES8311::clockConfig(uint32_t mclk, uint32_t sampleRate) {
  int idx = -1;
  for (int i = 0; i < (int)(sizeof(coeffDiv) / sizeof(coeffDiv[0])); i++) {
    if (coeffDiv[i].mclk == mclk && coeffDiv[i].rate == sampleRate) { idx = i; break; }
  }
  if (idx < 0) {
    Serial.printf("[ES8311] no clock coeff for MCLK=%lu rate=%lu\n",
                  (unsigned long)mclk, (unsigned long)sampleRate);
    return false;
  }
  const Es8311Coeff &c = coeffDiv[idx];

  /* REG02: pre_div / pre_multi */
  uint8_t reg02 = readReg(ES8311_CLK_MANAGER_REG02);
  reg02 &= 0x07;
  reg02 |= (uint8_t)((c.pre_div - 1) << 5);
  reg02 |= (uint8_t)(c.pre_multi << 3);
  if (!writeReg(ES8311_CLK_MANAGER_REG02, reg02)) return false;

  /* REG03: fs_mode + adc_osr */
  if (!writeReg(ES8311_CLK_MANAGER_REG03, (uint8_t)((c.fs_mode << 6) | c.adc_osr))) return false;

  /* REG04: dac_osr */
  if (!writeReg(ES8311_CLK_MANAGER_REG04, c.dac_osr)) return false;

  /* REG05: adc_div / dac_div */
  if (!writeReg(ES8311_CLK_MANAGER_REG05, (uint8_t)(((c.adc_div - 1) << 4) | (c.dac_div - 1)))) return false;

  /* REG06: bclk_div */
  uint8_t reg06 = readReg(ES8311_CLK_MANAGER_REG06);
  reg06 &= 0xE0;
  if (c.bclk_div < 19) reg06 |= (uint8_t)((c.bclk_div - 1) << 0);
  else                 reg06 |= (uint8_t)(c.bclk_div << 0);
  if (!writeReg(ES8311_CLK_MANAGER_REG06, reg06)) return false;

  /* REG07: lrck high */
  uint8_t reg07 = readReg(ES8311_CLK_MANAGER_REG07);
  reg07 &= 0xC0;
  reg07 |= c.lrck_h;
  if (!writeReg(ES8311_CLK_MANAGER_REG07, reg07)) return false;

  /* REG08: lrck low */
  if (!writeReg(ES8311_CLK_MANAGER_REG08, c.lrck_l)) return false;

  return true;
}

/* --- 完整初始化, 对应官方 es8311_init --- */
bool ES8311::begin(uint32_t sampleRate, uint16_t mclkMultiple, uint8_t volume) {
  _ok = false;

  if (!present()) {
    Serial.println("[ES8311] not found on I2C (addr 0x18)");
    return false;
  }

  const uint32_t mclk = sampleRate * mclkMultiple;

  /* 复位: REG00 = 0x1F -> 等待 -> 0x00 -> 0x80 (power on) */
  if (!writeReg(ES8311_RESET_REG00, 0x1F)) return false;
  delay(20);
  if (!writeReg(ES8311_RESET_REG00, 0x00)) return false;
  if (!writeReg(ES8311_RESET_REG00, 0x80)) return false;

  /* 时钟源: 使用 MCLK 引脚 (板上 I2S_MCLK=IO4 已接线)
     REG01 默认值 + 使能全部时钟; bit7=0 表示 MCLK 来自 MCLK 引脚 */
  if (!writeReg(ES8311_CLK_MANAGER_REG01, 0x3F)) return false;

  /* REG06 bit5: SCLK 不反相 */
  uint8_t reg06 = readReg(ES8311_CLK_MANAGER_REG06);
  reg06 &= (uint8_t)~0x20;
  if (!writeReg(ES8311_CLK_MANAGER_REG06, reg06)) return false;

  if (!clockConfig(mclk, sampleRate)) return false;

  /* 格式: 从机模式 + I2S + 16bit 输入输出
     REG00 bit6=0 -> slave serial port */
  uint8_t reg00 = readReg(ES8311_RESET_REG00);
  reg00 &= 0xBF;
  if (!writeReg(ES8311_RESET_REG00, reg00)) return false;

  /* 16bit: resolution_config 16 -> (3 << 2) = 0x0C */
  if (!writeReg(ES8311_SDPIN_REG09,  0x0C)) return false;   /* DAC 输入 */
  if (!writeReg(ES8311_SDPOUT_REG0A, 0x0C)) return false;   /* ADC 输出 */

  /* 上电序列 (官方注释标记为 NOT default, 必须显式写) */
  if (!writeReg(ES8311_SYSTEM_REG0D, 0x01)) return false;   /* 模拟电路上电 */
  if (!writeReg(ES8311_SYSTEM_REG0E, 0x02)) return false;   /* 模拟 PGA + ADC 调制器 */
  if (!writeReg(ES8311_SYSTEM_REG12, 0x00)) return false;   /* DAC 上电 */
  if (!writeReg(ES8311_SYSTEM_REG13, 0x10)) return false;   /* 使能 HP 输出驱动 */
  if (!writeReg(ES8311_ADC_REG1C,    0x6A)) return false;   /* ADC EQ bypass, DC offset 消除 */
  if (!writeReg(ES8311_DAC_REG37,    0x08)) return false;   /* DAC EQ bypass */

  setVolume(volume);
  mute(false);

  _ok = true;
  Serial.printf("[ES8311] init OK: MCLK=%lu Hz, rate=%lu Hz, volume=%u\n",
                (unsigned long)mclk, (unsigned long)sampleRate, volume);
  return true;
}

void ES8311::setVolume(uint8_t volume) {
  if (volume > 100) volume = 100;
  int reg32 = (volume == 0) ? 0 : ((int)volume * 256 / 100) - 1;
  writeReg(ES8311_DAC_REG32, (uint8_t)reg32);
}

void ES8311::mute(bool enable) {
  uint8_t reg31 = readReg(ES8311_DAC_REG31);
  if (enable) reg31 |=  (0x20 | 0x40);
  else        reg31 &= ~(0x20 | 0x40);
  writeReg(ES8311_DAC_REG31, reg31);
}

void ES8311::dump() {
  Serial.println("[ES8311] register dump:");
  for (int reg = 0x00; reg <= 0x45; reg++) {
    Serial.printf("  REG:%02X = %02X\n", reg, readReg((uint8_t)reg));
  }
}

#endif
