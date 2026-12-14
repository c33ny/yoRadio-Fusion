/*******************************************************************************
 *  mqtt.cpp  –  MQTT 发布/订阅 + Home Assistant 集成
 *
 *  移植自 official/radio/hosyond-web-radio-CYD35-ST7796（那版已在真机验证）。
 *  相对上游 yoRadio 有三处修正：
 *
 *   1. onMqttMessage 按**内容**分派，不再按长度二分。
 *      上游 `if (len<20)` 的写法有两个 bug：
 *        - 短于 20 字符的流地址会被当成命令（永远播不出来）
 *        - 长载荷（含参数的命令、长 URL）会被一律当成 URL
 *      现在的顺序：vol N / play N → turnoff / turnon → cmd.exec() → 含 "://" 才当 URL。
 *
 *   2. 丢弃分片消息（index!=0 || len!=total）。
 *      下面用的是定长栈缓冲，前提是一次回调收完整包；QoS0/1 的控制命令很小，
 *      实际上不会分片，但协议不保证，显式挡掉更安全。
 *
 *   3. 新增 mqttPublishStation() → <root>station。
 *      上游 status 只有 name/title/on/station，够开关和播放状态用，但不够完整的
 *      HA media_player：HA 还要流地址（选源）和列表长度（判断能不能上一台/下一台）。
 *      单独放一个主题，HA 侧就是纯声明式配置，不需要模板去拆复合 JSON。
 *
 *  主题前缀见 mqttoptions.h —— 尾斜杠写在那边的宏里，这里只做字符串拼接。
 ******************************************************************************/
#include "options.h"
#ifdef MQTT_ROOT_TOPIC

#include "config.h"
#include "mqtt.h"
#include "WiFi.h"
#include "player.h"
#include "commandhandler.h"

AsyncMqttClient mqttClient;
TimerHandle_t mqttReconnectTimer;
/* status 按 BUFLEN*2: station 主题要装下名字 + 完整流地址两段字符串,
   上游的 BUFLEN+50 在长 URL 时会截断。 */
char topic[100], status[BUFLEN*2];

void connectToMqtt() {
  mqttClient.connect();
}

void mqttInit() {
  mqttReconnectTimer = xTimerCreate("mqttTimer", pdMS_TO_TICKS(2000), pdFALSE, (void*)0, reinterpret_cast<TimerCallbackFunction_t>(connectToMqtt));
  mqttClient.onConnect(onMqttConnect);
  mqttClient.onDisconnect(onMqttDisconnect);
  mqttClient.onMessage(onMqttMessage);
  if(strlen(MQTT_USER)>0) mqttClient.setCredentials(MQTT_USER, MQTT_PASS);
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  connectToMqtt();
}

void zeroBuffer(){ memset(topic, 0, sizeof(topic)); memset(status, 0, sizeof(status)); }

void onMqttConnect(bool sessionPresent) {
  zeroBuffer();
  sprintf(topic, "%s%s", MQTT_ROOT_TOPIC, "command");
  mqttClient.subscribe(topic, 2);
  /* 四条 retained 主题在每次连上时全部重发一遍:
     broker 重启或 HA 重连后, 实体状态不用等下一次操作才有值。 */
  mqttPublishStatus();
  mqttPublishVolume();
  mqttPublishPlaylist();
  mqttPublishStation();
}

void mqttPublishStatus() {
  if(mqttClient.connected()){
    zeroBuffer();
    sprintf(topic, "%s%s", MQTT_ROOT_TOPIC, "status");
    char name[BUFLEN/2];
    char title[BUFLEN/2];
    config.escapeQuotes(config.station.name, name, sizeof(name)-10);
    config.escapeQuotes(config.station.title, title, sizeof(title)-10);
    sprintf(status, "{\"status\": %d, \"station\": %d, \"name\": \"%s\", \"title\": \"%s\", \"on\": %d}",
            player.status()==PLAYING?1:0, config.lastStation(), name, title, config.store.dspon);
    mqttClient.publish(topic, 0, true, status);
  }
}

void mqttPublishPlaylist() {
  if(mqttClient.connected()){
    zeroBuffer();
    sprintf(topic, "%s%s", MQTT_ROOT_TOPIC, "playlist");
    sprintf(status, "http://%s%s", config.ipToStr(WiFi.localIP()), PLAYLIST_PATH);
    mqttClient.publish(topic, 0, true, status);
  }
}

void mqttPublishVolume(){
  if(mqttClient.connected()){
    zeroBuffer();
    char vol[5];
    memset(vol, 0, 5);
    sprintf(topic, "%s%s", MQTT_ROOT_TOPIC, "volume");
    sprintf(vol, "%d", config.store.volume);
    mqttClient.publish(topic, 0, true, vol);
  }
}

/* ── <root>station: 供 HA media_player 选源与翻台用 ─────────────────────── */
void mqttPublishStation(){
  if(!mqttClient.connected()) return;
  zeroBuffer();
  char url[160], name[BUFLEN/2];
  config.escapeQuotes(config.station.url, url, sizeof(url)-4);
  config.escapeQuotes(config.station.name, name, sizeof(name)-4);
  sprintf(topic, "%s%s", MQTT_ROOT_TOPIC, "station");
  snprintf(status, sizeof(status),
           "{\"id\": %d, \"count\": %d, \"name\": \"%s\", \"url\": \"%s\", \"ovol\": %d}",
           config.lastStation(), config.playlistLength(), name, url,
           config.station.ovol);
  mqttClient.publish(topic, 0, true, status);
}

void onMqttDisconnect(AsyncMqttClientDisconnectReason reason) {
  if (WiFi.isConnected()) {
    xTimerStart(mqttReconnectTimer, 0);
  }
}

void onMqttMessage(char* topic, char* payload, AsyncMqttClientMessageProperties properties, size_t len, size_t index, size_t total) {
  if (len == 0) return;
  /* 分片消息直接丢弃: 下面的定长缓冲假设整包一次到达 */
  if (index != 0 || len != total) return;

  /* 同一个主题上会来两种完全不同的载荷:
   *   短文本命令  → 逐条匹配, 等价于 telnet 控制台
   *   流地址      → 交给 PR_BURL 直接播
   *
   * "vol N" / "play N" 必须在 cmd.exec() 之前显式处理, 因为 cmd.exec(buf,"")
   * 只拿整串跟命令字比较, 不会去拆「命令 + 参数」。 */
  char buf[len + 1];
  memcpy(buf, payload, len);
  buf[len] = '\0';

  int volume;
  if (sscanf(buf, "vol %d", &volume) == 1) {
    /* 兼容两种刻度：HA 组件默认按 0..254 发（max_volume 旧默认值），
       本机音量是 0..100。>100 由 volNormalize() 按 255 满量程折算。 */
    player.setVol(volNormalize(volume));
    return;
  }
  int sb;
  if (sscanf(buf, "play %d", &sb) == 1) {
    if (sb < 1) sb = 1;
    uint16_t cs = config.playlistLength();
    if (sb > cs) sb = (int)cs;
    player.sendCommand({PR_PLAY, (uint16_t)sb});
    return;
  }
  if (strcmp(buf, "turnoff") == 0) {
    /* smartstart 要原样存回: setDspOn 内部会改写它 */
    uint8_t sst = config.store.smartstart;
    config.setDspOn(0);
    player.sendCommand({PR_STOP, 0});
    delay(100);
    config.saveValue(&config.store.smartstart, sst);
    return;
  }
  if (strcmp(buf, "turnon") == 0) {
    config.setDspOn(1);
    if (config.store.smartstart == 1) player.sendCommand({PR_PLAY, config.lastStation()});
    return;
  }
  /* 剩下的都是无参数命令, cmd.exec() 能整串精确匹配:
     start / stop / toggle / prev / next / volm / volp / boot 等 */
  if (cmd.exec(buf, "")) return;

  /* 含协议分隔符 → 当作流地址 */
  if (strstr(buf, "://") != NULL) {
    if (len > MQTT_BURL_SIZE - 1) return;
    memcpy(player.burl, payload, len);
    player.burl[len] = '\0';
    player.sendCommand({PR_BURL, 0});
  }
}

#endif // #ifdef MQTT_ROOT_TOPIC
