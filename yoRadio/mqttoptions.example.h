#ifndef _mqtt_options_h
#define _mqtt_options_h

/*******************************************************************************
 *  MQTT / Home Assistant 集成配置 —— 示例文件 / EXAMPLE TEMPLATE
 *
 *  使用方法：复制本文件为 mqttoptions.h，填入真实的 broker 地址与账号。
 *  mqttoptions.h 已被 .gitignore 排除，请勿提交到版本库。
 *
 *  Usage: copy this file to `mqttoptions.h` and fill in real values.
 *  `mqttoptions.h` is git-ignored — never commit credentials.
 *
 *  本文件必须放在 yoRadio/ 目录下（不是工程根目录）。
 *  因为 options.h 里的写法是：
 *      #if __has_include("../../mqttoptions.h")
 *  这个相对路径是相对 src/core/ 解析的，也就是 yoRadio/。
 *  放到工程根目录不会报错，但**静默不生效**。
 *
 *  定义 MQTT_ROOT_TOPIC 就是总开关：
 *  所有 mqtt 相关代码都包在 #ifdef MQTT_ROOT_TOPIC 里，
 *  把本文件改名/注释掉就等于把 MQTT 整个编译出去。
 *
 *  发布的主题（全部 retained）：
 *      <root>status    {"status":0|1,"station":N,"name":...,"title":...,"on":0|1}
 *      <root>playlist  http://<device-ip>/data/playlist.csv
 *      <root>volume    当前音量 0..100（百分比刻度；>100 的输入按 0..255 折算）
 *      <root>station   {"id":N,"count":M,"name":...,"url":...,"ovol":K}
 *
 *  订阅的主题：
 *      <root>command   接受与 telnet 控制台相同的命令
 *                      （"vol 100" / "play 3" / "turnon" / "turnoff" / "next" ...），
 *                      或者一条含 "://" 的流地址（走 PR_BURL 直接播放）
 ******************************************************************************/

/* ── 主题前缀（尾斜杠写在这里）────────────────────────────────────────────
 *
 *  固件侧拼法是  sprintf(topic, "%s%s", MQTT_ROOT_TOPIC, "command")
 *  所以尾斜杠必须写在这个宏里。
 *
 *  而 HA 自带的组件（HA/custom_components/yoradio）是反过来的，
 *  它用  root_topic + '/command'  —— 自己在中间补斜杠。
 *  因此 configuration.yaml 里必须写
 *      root_topic: yoradio
 *  （不带尾斜杠），两边才会落到同一个主题：
 *
 *      固件  "yoradio/" + "command"  ==  "yoradio/command"
 *      组件  "yoradio"  + "/command" ==  "yoradio/command"
 *
 *  千万不要两边都加斜杠，否则设备发到 "yoradio//command"、
 *  HA 发到 "yoradio/command"，永远对不上，表现为"能连上但控制没反应"。
 */
#define MQTT_ROOT_TOPIC         "yoradio/"

/* ── Broker 地址与账号 ────────────────────────────────────────────────────
 * 以下为占位值，请替换为实际 broker 的地址与凭据。
 * Placeholders below — replace with your own broker address and credentials.
 */
#define MQTT_HOST               "192.168.1.10"   /* 改成 broker 的 IP / broker IP */
#define MQTT_PORT               1883

/* 留空 MQTT_USER 则匿名连接。Leave MQTT_USER empty for anonymous access. */
#define MQTT_USER               "yoradio"
#define MQTT_PASS               "change-me"

/* ── 流地址缓冲 ───────────────────────────────────────────────────────────
 * player.burl[MQTT_BURL_SIZE] 是 Player 对象的成员，这段内存常驻。
 * 512 字节对真实电台地址足够，别随意加大（ESP32-S3 的 RAM 要留给解码）。
 */
#ifndef MQTT_BURL_SIZE
  #define MQTT_BURL_SIZE        512
#endif

#endif /* _mqtt_options_h */
