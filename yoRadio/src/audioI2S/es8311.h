#ifndef es8311_h
#define es8311_h

/* ============================================================================
   ES8311 codec 极简驱动 (for yoRadio / LCDWiki 2.8" ESP32-S3 ES3C28P)
   ----------------------------------------------------------------------------
   为什么需要这个文件:
     yoRadio 内置的音频路径只做 I2S 引脚配置 (Audio::setPinout), 它假设外部
     是纯 I2S DAC (如 PCM5102) 或者 VS1053。ES8311 是一颗带寄存器配置的
     codec, 上电后如果不通过 I2C 写初始化寄存器, 它的 DAC / 输出驱动 /
     时钟分频器都处于关闭状态, 结果就是 I2S 数据在跑但喇叭没声音。

   实现方式:
     官方示例 (Example_16_music/es8311.cpp) 基于 ESP-IDF 的新版 i2c_master
     驱动 (i2c_master_dev_handle_t), 要额外申请 I2C bus, 与 yoRadio 里已经
     用 Arduino Wire 初始化好的触摸/音频共用总线会冲突。
     这里改用 Arduino Wire 重写, 复用同一个 TwoWire 实例, 只做放音需要的
     寄存器配置, 不涉及录音 / ALC / DRC 等高级功能。

   寄存器序列来源 (逐条照抄官方 es8311_init, 未做改动):
     ES8311_RESET_REG00  = 0x00
     ES8311_CLK_MANAGER_REG01..08
     ES8311_SDPIN_REG09 / SDPOUT_REG0A
     ES8311_SYSTEM_REG0D / 0E / 12 / 13
     ES8311_ADC_REG1C / DAC_REG37
     最后 DAC_REG32 设置音量, DAC_REG31 解静音
   ============================================================================ */

#include <Arduino.h>
#include <Wire.h>

#define ES8311_ADDR              0x18  /* CE pin low */

/* 寄存器地址 (与 es8311_reg.h 一致) */
#define ES8311_RESET_REG00       0x00
#define ES8311_CLK_MANAGER_REG01 0x01
#define ES8311_CLK_MANAGER_REG02 0x02
#define ES8311_CLK_MANAGER_REG03 0x03
#define ES8311_CLK_MANAGER_REG04 0x04
#define ES8311_CLK_MANAGER_REG05 0x05
#define ES8311_CLK_MANAGER_REG06 0x06
#define ES8311_CLK_MANAGER_REG07 0x07
#define ES8311_CLK_MANAGER_REG08 0x08
#define ES8311_SDPIN_REG09       0x09
#define ES8311_SDPOUT_REG0A      0x0A
#define ES8311_SYSTEM_REG0D      0x0D
#define ES8311_SYSTEM_REG0E      0x0E
#define ES8311_SYSTEM_REG12      0x12
#define ES8311_SYSTEM_REG13      0x13
#define ES8311_ADC_REG1C         0x1C
#define ES8311_DAC_REG31         0x31
#define ES8311_DAC_REG32         0x32
#define ES8311_DAC_REG37         0x37

class ES8311 {
  public:
    /* wire: 必须是已经 begin(SCL, SDA) 过的实例 (与触摸共用) */
    explicit ES8311(TwoWire *wire);
    ~ES8311();

    /* 探测芯片是否在线 (读 REG00 任意可写可读即可, 这里用简单 ACK 探测) */
    bool present();

    /* 完整初始化: 复位 + 时钟 + 格式 + 上电 + 音量
       sampleRate: 采样率, 默认 44100 (yoRadio 默认)
       mclkMultiple: MCLK = sampleRate * mclkMultiple, 需与 Audio 的
                     m_i2s_std_cfg.clk_cfg.mclk_multiple 保持一致 (本项目为 256)
       volume: 0~100 */
    bool begin(uint32_t sampleRate = 44100, uint16_t mclkMultiple = 256, uint8_t volume = 70);

    void setVolume(uint8_t volume);   /* 0~100 */
    void mute(bool enable);

    /* 便于排查: 打印 0x00~0x45 寄存器值 */
    void dump();

  private:
    TwoWire *_wire;
    bool     _ok;

    bool     writeReg(uint8_t reg, uint8_t val);
    uint8_t  readReg(uint8_t reg);
    bool     clockConfig(uint32_t mclk, uint32_t sampleRate);
};

#endif
