//Módosítva! v0.9.710  "weather" ; "direct_channel_change"
#include "options.h"
#include "Arduino.h"
#include "timekeeper.h"
#include "config.h"
#include "network.h"
#include "display.h"
#include "player.h"
#include "netserver.h"
#include "telnet.h"
#include "rtcsupport.h"
#include "../displays/tools/l10n.h"
#include "../pluginsManager/pluginsManager.h"
#include "../network/gzip/gzip_unwrap.h"
#include <WiFiClientSecure.h>
#ifdef USE_NEXTION
#include "../displays/nextion.h"
#endif
#if DSP_MODEL == DSP_DUMMY
#define DUMMYDISPLAY
#endif

#if RTCSUPPORTED
//#define TIME_SYNC_INTERVAL  24*60*60*1000
#define TIME_SYNC_INTERVAL config.store.timeSyncIntervalRTC * 60 * 60 * 1000
#else
#define TIME_SYNC_INTERVAL config.store.timeSyncInterval * 60 * 1000
#endif
#define WEATHER_SYNC_INTERVAL config.store.weatherSyncInterval * 60 * 1000

/* 和风天气走 HTTPS(mbedTLS)，握手期间栈峰值约 10–12 KB，4 KB 会栈溢出复位 */
#define SYNC_STACK_SIZE    1024 * 16
#define SYNC_TASK_CORE     0
#define SYNC_TASK_PRIORITY 1   // volt: 3
#define WEATHER_STRING_L   254

#ifdef HEAP_DBG
void printHeapFragmentationInfo(const char *title) {
  size_t freeHeap = heap_caps_get_free_size(MALLOC_CAP_DEFAULT);
  size_t largestBlock = heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT);
  float fragmentation = 100.0 * (1.0 - ((float)largestBlock / (float)freeHeap));
  Serial.printf("\n****** %s ******\n", title);
  Serial.printf("* Free heap: %u bytes\n", freeHeap);
  Serial.printf("* Largest free block: %u bytes\n", largestBlock);
  Serial.printf("* Fragmentation: %.2f%%\n", fragmentation);
  Serial.printf("*************************************\n\n");
}
#define HEAP_INFO() printHeapFragmentationInfo(__PRETTY_FUNCTION__)
#else
#define HEAP_INFO()
#endif

// ---- helpers ----
static inline void copyP(char* dst, size_t dstSize, PGM_P srcP) {
  if (!dst || dstSize == 0) return;
  if (!srcP) { dst[0] = '\0'; return; }
  strncpy_P(dst, srcP, dstSize - 1);
  dst[dstSize - 1] = '\0';
}

TimeKeeper timekeeper;

void _syncTask(void *pvParameters) {
  if (timekeeper.forceWeather && timekeeper.forceTimeSync) {
    timekeeper.timeTask();
    timekeeper.weatherTask();
  } else if (timekeeper.forceWeather) {
    timekeeper.weatherTask();
  } else if (timekeeper.forceTimeSync) {
    timekeeper.timeTask();
  }
  timekeeper.busy = false;
  vTaskDelete(NULL);
}

TimeKeeper::TimeKeeper() {
  busy = false;
  forceWeather = true;
  forceTimeSync = true;
  _returnPlayerTime = _doAfterTime = 0;
  weatherBuf = NULL;
  weatherIcon[0] = 0;
#if (DSP_MODEL != DSP_DUMMY || defined(USE_NEXTION)) && !defined(HIDE_WEATHER)
  weatherBuf = (char *)malloc(sizeof(char) * WEATHER_STRING_L);
  memset(weatherBuf, 0, WEATHER_STRING_L);
#endif
}

bool TimeKeeper::loop0() {  // core0 (display)
  if (network.status != CONNECTED) {
    return true;
  }
  uint32_t currentTime = millis();
  static uint32_t _last05s = 0;
  static uint32_t _last1s = 0;
  static uint32_t _last2s = 0;
  static uint32_t _last5s = 0;
  if(currentTime - _last05s >= 500){ // 0,5 sec
       _last05s = currentTime;
   // Serial.printf("PM.count=%u\n", pm.count());
       pm.on_ticker();
  }
  if (currentTime - _last1s >= 1000) {  // 1sec
    _last1s = currentTime;
//#ifndef DUMMYDISPLAY
#if !defined(DUMMYDISPLAY) || defined(USE_NEXTION)
#ifndef UPCLOCK_CORE1
    _upClock();
#endif
#endif
  }
  if (currentTime - _last2s >= 2000) {  // 2sec
    _last2s = currentTime;
    _upRSSI();
  }
  if (currentTime - _last5s >= 5000) {  // 5sec
    _last5s = currentTime;
    //HEAP_INFO();
  }

  return true;  // just in case
}

bool TimeKeeper::loop1() {  // core1 (player)
  uint32_t currentTime = millis();
  static uint32_t _last1s = 0;
  static uint32_t _last2s = 0;
  if (currentTime - _last1s >= 1000) {  // 1sec
    pm.on_ticker();
    _last1s = currentTime;
//#ifndef DUMMYDISPLAY
#if !defined(DUMMYDISPLAY) || defined(USE_NEXTION)
#ifdef UPCLOCK_CORE1
    _upClock();
#endif
#endif
    _upScreensaver();
    _upSDPos();
    _returnPlayer();
    _doAfterWait();
  }
  if (currentTime - _last2s >= 2000) {  // 2sec
    _last2s = currentTime;
  }

/*----- by Andrzej Jaroszuk -----*/    
/*----- Stops playback in internet radio mode when the playback buffer runs out. Then restarts playback. -----*/
{
  static uint32_t _lastStallCheck   = 0;
  static uint32_t _stallSince       = 0;
  static uint32_t _lastRestart      = 0;
  static uint32_t _restartBackoffMs = 5000;

  const bool stallWD = (config.store.stallWatchdog != 0);

  if (!stallWD) {
    _lastStallCheck   = currentTime;
    _stallSince       = 0;
    _lastRestart      = 0;
    _restartBackoffMs = 5000;
  } else if (currentTime - _lastStallCheck >= 1000) {
    _lastStallCheck = currentTime;

    const bool eligible =
      player.isRunning() &&
      player.playAudioSeen &&   /* 仅"曾经出过声"才做断流重连；未出声由下面的跳台逻辑接管 */
      (config.getMode() == PM_WEB) &&
      (network.status == CONNECTED) &&
      !player.lockOutput;

    if (!eligible) {
      _stallSince       = 0;
      _restartBackoffMs = 5000;
      return true; // csak ebből a blokkból "lépünk ki" gondolatban; a függvény megy tovább
    }

    uint32_t buf = player.inBufferFilled();

    if (buf == 0) {
      if (_stallSince == 0) _stallSince = currentTime;
    } else {
      _stallSince = 0;
      _restartBackoffMs = 5000;
    }

    if (_stallSince > 0 && (currentTime - _stallSince) >= 12000) {
      if (currentTime - _lastRestart >= _restartBackoffMs) {
        _lastRestart = currentTime;
        if (_restartBackoffMs < 60000) {
          _restartBackoffMs = min<uint32_t>(_restartBackoffMs * 2, 60000);
        }

        int st = config.lastStation();
        player.sendCommand({PR_STOP, 0});
        if (st >= 0) player.sendCommand({PR_PLAY, st});

        _stallSince = 0;
      }
    }
  }
}

/*----- 换台超时跳台 -----
  与上面的 stallWatchdog 分工明确：
    · 换台后从未出过声 → 等 STALL_SKIP_SEC 秒，超时即跳到下一台；
    · 出过声后缓冲归零 → 由 stallWatchdog 重连同一台。
  两者用 player.playAudioSeen 区分，不会互相抢占。 */
#if STALL_SKIP_SEC > 0
{
  static uint32_t _lastSkipCheck = 0;
  static uint32_t _skipBaseAt     = 0;   /* 本次换台的 playStartedMs，用于识别换台 */
  static uint32_t _skipBaseSamples = 0;  /* 本次换台开始时的 I2S 输出样本基准 */

  if (currentTime - _lastSkipCheck >= 1000) {
    _lastSkipCheck = currentTime;

    /* 不用 isRunning() 作为前置条件：连接失败的台 m_f_running 为 false，
       会永远跳过判定而卡死在无声状态。playStartedMs!=0 表示"正在等新台出声"，
       停止播放时 stop() 会把它清零。 */
    if (player.playStartedMs && config.getMode() == PM_WEB &&
        network.status == CONNECTED && !player.lockOutput) {

      /* 判据是真正送进 I2S 的样本数：
         滴流/断流的台可能收到几 KB 数据（inBufferFilled>0）、时间戳也在走
         （getAudioCurrentTime 按收字节估算），但解不出可播放的音频。 */
      if (player.playStartedMs != _skipBaseAt) {
        _skipBaseAt      = player.playStartedMs;
        _skipBaseSamples = player.getI2sSamplesOut();
      }
      const uint32_t outSamples = player.getI2sSamplesOut() - _skipBaseSamples;

      if (!player.playAudioSeen && outSamples >= (uint32_t)STALL_AUDIO_MIN_SAMPLES) {
        /* 真正输出过约 5 秒音频，确认该台可用 */
        player.markAudioSeen();
      } else if (!player.playAudioSeen && player.playStartedMs &&
                 (currentTime - player.playStartedMs) >= (uint32_t)STALL_SKIP_SEC * 1000) {
        if (player.skipFailCount < STALL_SKIP_MAX) {
          player.skipFailCount = (uint8_t)(player.skipFailCount + 1);
          telnet.printf("##INFO#:\tno audio in %d s, skipping to next station\n", STALL_SKIP_SEC);
          player.next();
        } else {
          telnet.printf("##ERROR#:\tno playable station in %d tries, stopping\n", STALL_SKIP_MAX);
          player.skipFailCount = 0;
          player.sendCommand({PR_STOP, 0});
        }
      }
    }
  }
}
#endif

//#ifdef DUMMYDISPLAY
#if defined(DUMMYDISPLAY) && !defined(USE_NEXTION)
  return true;
#endif
  // Sync weather & time
  static uint32_t lastWeatherTime = 0;
  if (currentTime - lastWeatherTime >= WEATHER_SYNC_INTERVAL) {
    lastWeatherTime = currentTime;
    forceWeather = true;
  }
  static uint32_t lastTimeTime = 0;
  if (currentTime - lastTimeTime >= TIME_SYNC_INTERVAL) {
    lastTimeTime = currentTime;
    forceTimeSync = true;
  }
  if (!busy && (forceWeather || forceTimeSync) && network.status == CONNECTED) {
    busy = true;
    //config.setTimeConf();
    xTaskCreatePinnedToCore(
      _syncTask, "syncTask", SYNC_STACK_SIZE,
      NULL,  // Params
      SYNC_TASK_PRIORITY,
      NULL,  // Descriptor
      SYNC_TASK_CORE
    );
  }

  return true;  // just in case
}

void TimeKeeper::waitAndReturnPlayer(uint8_t time_s) {
  _returnPlayerTime = millis() + (uint32_t)time_s * 1000;
}
void TimeKeeper::_returnPlayer() {
  if (_returnPlayerTime > 0 && millis() >= _returnPlayerTime) {
    _returnPlayerTime = 0;
if (config.store.directChannelChange) {
  if (display.mode() == STATIONS) {
    /* currentPlItem 是视图位置（分类视图首行为"返回"），必须换算成电台号；
       落在"返回"行时不切台。 */
    int st = config.viewToStation(display.currentPlItem);
    if (st >= 1) {
      config.lastStation(st);

      // csak kérjük a PLAY-t, NEM indítjuk azonnal
      player.pendingPlayStation = st;
      player.pendingPlayAt = millis() + 400;   // 250ms: kijelző "lecseng"
    }
  }
}
    display.putRequest(NEWMODE, PLAYER);
  }
}

void TimeKeeper::waitAndDo(uint32_t time_s, void (*callback)()) {
  _doAfterTime = millis() + time_s * 1000UL;
  _aftercallback = callback;
}
void TimeKeeper::_doAfterWait() {
  if (_doAfterTime > 0 && millis() >= _doAfterTime) {
    _doAfterTime = 0;
    _aftercallback();
  }
}

/*void TimeKeeper::_upClock() {
#if RTCSUPPORTED
  if (config.isRTCFound()) {
    rtc.getTime(&network.timeinfo);
  }
#else
  if (network.timeinfo.tm_year > 100 || network.status == SDREADY) {
    network.timeinfo.tm_sec++;
    mktime(&network.timeinfo);
  }
#endif
  if (display.ready()) {
    display.putRequest(CLOCK);
  }
}*/
void TimeKeeper::_upClock() {
  time_t now = time(nullptr);

  #if RTCSUPPORTED
  if (config.isRTCFound()) {
    rtc.getTime(&network.timeinfo);
  } else {
    localtime_r(&now, &network.timeinfo);
  }
  #else
  localtime_r(&now, &network.timeinfo);
  #endif

  if (network.timeinfo.tm_year < 120) return;  // 2020-nál korábbi = nem szinkronizált idő

  if (display.ready()) {
    display.putRequest(CLOCK);
  }
}

void TimeKeeper::_upScreensaver() {
#ifndef DSP_LCD
  if (!display.ready()) {
    return;
  }
  if (config.store.screensaverEnabled && display.mode() == PLAYER && !player.isRunning()) {
    config.screensaverTicks++;
    if (config.screensaverTicks > config.store.screensaverTimeout + SCREENSAVERSTARTUPDELAY) {
      if (config.store.screensaverBlank) {
        display.putRequest(NEWMODE, SCREENBLANK);
      } else {
        display.putRequest(NEWMODE, SCREENSAVER);
      }
      config.screensaverTicks = SCREENSAVERSTARTUPDELAY;
    }
  }
  if (config.store.screensaverPlayingEnabled && display.mode() == PLAYER && player.isRunning()) {
    config.screensaverPlayingTicks++;
    if (config.screensaverPlayingTicks > config.store.screensaverPlayingTimeout * 60 + SCREENSAVERSTARTUPDELAY) {
      if (config.store.screensaverPlayingBlank) {
        display.putRequest(NEWMODE, SCREENBLANK);
      } else {
        display.putRequest(NEWMODE, SCREENSAVER);
      }
      config.screensaverPlayingTicks = SCREENSAVERSTARTUPDELAY;
    }
  }
#endif
}

void TimeKeeper::_upRSSI() {
  if (network.status == CONNECTED) {
    netserver.setRSSI(WiFi.RSSI());
    netserver.requestOnChange(NRSSI, 0);
    if (display.ready()) {
      display.putRequest(DSPRSSI, netserver.getRSSI());
    }
  }
#ifdef USE_SD
  if (display.mode() != SDCHANGE) {
    player.sendCommand({PR_CHECKSD, 0});
  }
#endif
  player.sendCommand({PR_VUTONUS, 0});
}

void TimeKeeper::_upSDPos() {
  if (player.isRunning() && config.getMode() == PM_SDCARD) {
    netserver.requestOnChange(SDPOS, 0);
  }
}

void TimeKeeper::timeTask() {
  static uint8_t tsFailCnt = 0;
  config.waitConnection();
  if (getLocalTime(&network.timeinfo)) {
    tsFailCnt = 0;
    forceTimeSync = false;
    mktime(&network.timeinfo);
    display.putRequest(CLOCK, 1);
    network.requestTimeSync(true);
#if RTCSUPPORTED
    if (config.isRTCFound()) {
      rtc.setTime(&network.timeinfo);
    }
#endif
  } else {
    if (tsFailCnt < 4) {
      forceTimeSync = true;
      tsFailCnt++;
    } else {
      forceTimeSync = false;
      tsFailCnt = 0;
    }
  }
}
void TimeKeeper::weatherTask() {
  forceWeather = false;
  /* 和风天气需要 key 与天气开关；API Host 留空时由 _getWeather 兜底到公共域名 */
  if (!weatherBuf || strlen(config.store.weatherkey) == 0 || !config.store.showweather) {
    return;
  }
  _getWeather();
}

/* 蒲福风级（按 km/h 上界）。和风通常直接给 windScale，
   仅在字段缺失或为 "-" 时用它兜底。 */
static bool _fetchAirQuality();

static int beaufortFromKmh(float kmh) {
  if (kmh < 1.0f)   return 0;
  if (kmh < 6.0f)   return 1;
  if (kmh < 12.0f)  return 2;
  if (kmh < 20.0f)  return 3;
  if (kmh < 29.0f)  return 4;
  if (kmh < 39.0f)  return 5;
  if (kmh < 50.0f)  return 6;
  if (kmh < 62.0f)  return 7;
  if (kmh < 75.0f)  return 8;
  if (kmh < 89.0f)  return 9;
  if (kmh < 103.0f) return 10;
  if (kmh < 118.0f) return 11;
  return 12;
}

bool _getWeather() {
#if (DSP_MODEL != DSP_DUMMY || defined(USE_NEXTION)) && !defined(HIDE_WEATHER)
  /* ── 和风天气 v7 实时天气 ──────────────────────────────────────────────
     与 OpenWeatherMap 的三处关键差异（均为实测/官方文档确认）：
       1. 仅提供 HTTPS；且响应强制 gzip，即使请求不发送 Accept-Encoding
       2. 数值字段是字符串，如 "temp":"24"
       3. windSpeed 单位固定 km/h；pressure 是「站点气压」，不是海平面气压
     专属 API Host 来自 config.store.weatherhost；留空时回落到公共域名
     api.qweather.com（2026-12-07 实测仍可用，旧的 devapi 同样可用）。 */
  const char *host = config.store.weatherhost;
  if (strlen(host) == 0) {
    host = "api.qweather.com";
  }

  char unitsBuf[12];
  copyP(unitsBuf, sizeof(unitsBuf), (PGM_P)LANG::weatherUnits);
  char langBuf[8];
  copyP(langBuf, sizeof(langBuf), (PGM_P)LANG::weatherLang);
  (void)unitsBuf;

  /* 和风 v7 的 lang 只接受 ISO 639 值（zh / zh-hant / en / ja …）。
     locale 里沿用 OWM 的写法（中文为 zh_cn），直接透传会返回
     400 Invalid Parameter，因此在此做一次映射。 */
  const char *lang = "en";
  if (langBuf[0] == 'z' && langBuf[1] == 'h') {
    bool hant = (strstr(langBuf, "tw") || strstr(langBuf, "hk") ||
                 strstr(langBuf, "hant"));
    lang = hant ? "zh-hant" : "zh";
  }

  const char *unit = "m";
#ifdef IMPERIALUNIT
  unit = "i";
#endif

  char path[224];
  int n = snprintf(path, sizeof(path),
                   "/v7/weather/now?location=%s,%s&lang=%s&unit=%s&key=%s",
                   config.store.weatherlon, config.store.weatherlat,
                   lang, unit, config.store.weatherkey);
  if (n <= 0 || (size_t)n >= sizeof(path)) {
    Serial.println("##WEATHER###: path buffer overflow");
    return false;
  }

  static uint8_t rawBuf[1400];
  static uint8_t jsonBuf[3072];

  WiFiClientSecure client;
  client.setInsecure();      // 不做证书校验：与音频流一致，可省约 40 KB 堆
  client.setTimeout(8000);
  if (!client.connect(host, 443, 10000)) {
    Serial.printf("##WEATHER###: connect failed %s\n", host);
    client.stop();
    return false;
  }

  char req[360];
  snprintf(req, sizeof(req),
           "GET %s HTTP/1.1\r\n"
           "Host: %s\r\n"
           "Accept: */*\r\n"
           "Accept-Encoding: gzip\r\n"
           "User-Agent: yoRadio\r\n"
           "Connection: close\r\n\r\n",
           path, host);
  Serial.printf("##WEATHER###: host=%s ip=%s\n", host, client.remoteIP().toString().c_str());
  /* TLS 写可能短写，必须循环直到全部发出 */
  size_t reqLen = strlen(req);
  size_t wrote = 0;
  while (wrote < reqLen) {
    size_t w = client.write((const uint8_t *)req + wrote, reqLen - wrote);
    if (w == 0) break;
    wrote += w;
    vTaskDelay(1);
  }
  client.flush();

  size_t total = 0;
  uint32_t lastRx = millis();
  while (total < sizeof(rawBuf) - 1) {
    int avail = client.available();
    if (avail > 0) {
      size_t room = sizeof(rawBuf) - 1 - total;
      size_t want = ((size_t)avail < room) ? (size_t)avail : room;
      int r = client.read(rawBuf + total, want);
      if (r > 0) {
        total += (size_t)r;
        lastRx = millis();
        continue;
      }
    }
    if (!client.connected()) break;
    if (millis() - lastRx > 5000UL) break;
    vTaskDelay(5 / portTICK_PERIOD_MS);
  }
  client.stop();
  rawBuf[total] = '\0';

  if (total < 32) {
    Serial.println("##WEATHER###: empty response");
    return false;
  }
  if (strncmp((const char *)rawBuf, "HTTP/1.", 7) != 0 ||
      !(strstr((char *)rawBuf, " 200 ") != NULL || strstr((char *)rawBuf, " 200\r") != NULL)) {
    char st[48] = {0};
    strncpy(st, (const char *)rawBuf, sizeof(st) - 1);
    char *e = strstr(st, "\r\n");
    if (e) *e = '\0';
    Serial.printf("##WEATHER###: %s\n", st);
    Serial.printf("##WEATHER###: sent=%.52s\n", path);
    /* 错误响应体也可能是 gzip；解压后再打印前 200 字节
       和风错误是 JSON，中间设备/防火墙多为 HTML */
    char *body = strstr((char *)rawBuf, "\r\n\r\n");
    if (body) {
      body += 4;
      size_t off = (size_t)(body - (const char *)rawBuf);
      size_t blen = (total > off) ? (total - off) : 0;
      const uint8_t *bp = (const uint8_t *)body;
      if (blen > 2 && bp[0] == 0x1F && bp[1] == 0x8B) {
        size_t ulen = 0;
        if (gzUnwrap(bp, blen, jsonBuf, sizeof(jsonBuf), &ulen)) {
          bp = jsonBuf;
          blen = ulen;
        }
      }
      if (blen > 200) blen = 200;
      if (blen > 0) {
        char snip[208];
        memcpy(snip, bp, blen);
        snip[blen] = '\0';
        for (size_t i = 0; i < blen; i++) if ((unsigned char)snip[i] < 0x20) snip[i] = ' ';
        Serial.printf("##WEATHER###: body=%s\n", snip);
      }
    }
    return false;
  }

  char *hdrEnd = strstr((char *)rawBuf, "\r\n\r\n");
  if (hdrEnd == NULL) {
    Serial.println("##WEATHER###: header not terminated");
    return false;
  }
  size_t hdrLen = (size_t)(hdrEnd - (char *)rawBuf) + 4;
  const uint8_t *body = rawBuf + hdrLen;
  size_t bodyLen = total - hdrLen;
  if (bodyLen == 0) {
    Serial.println("##WEATHER###: empty body");
    return false;
  }

  /* 部分 CDN 节点对 gzip 响应用 chunked 传输，需先剥掉分块长度行，
     否则 gzip 解压必然失败。只在响应头范围内查找标记。 */
  static uint8_t plainBuf[1400];
  {
    char saved = *hdrEnd;
    *hdrEnd = '\0';
    bool chunked = (strstr((char *)rawBuf, "chunked") != NULL);
    *hdrEnd = saved;
    if (chunked) {
      size_t out = 0;
      const uint8_t *p = body;
      const uint8_t *end = body + bodyLen;
      while (p < end && out < sizeof(plainBuf)) {
        size_t sz = 0;
        bool valid = false;
        while (p < end) {
          uint8_t ch = *p++;
          if (ch == '\r') { if (p < end && *p == '\n') p++; break; }
          int d = -1;
          if (ch >= '0' && ch <= '9') d = ch - '0';
          else if (ch >= 'a' && ch <= 'f') d = ch - 'a' + 10;
          else if (ch >= 'A' && ch <= 'F') d = ch - 'A' + 10;
          if (d < 0) break;
          sz = sz * 16 + (size_t)d;
          valid = true;
        }
        if (!valid || sz == 0) break;
        if (sz > (size_t)(end - p)) sz = (size_t)(end - p);
        if (out + sz > sizeof(plainBuf)) sz = sizeof(plainBuf) - out;
        memcpy(plainBuf + out, p, sz);
        out += sz;
        p += sz;
        if (p + 1 < end && p[0] == '\r' && p[1] == '\n') p += 2;
      }
      if (out == 0) {
        Serial.println("##WEATHER###: chunked decode failed");
        return false;
      }
      body = plainBuf;
      bodyLen = out;
    }
  }

  size_t jsonLen = 0;
  if (bodyLen > 2 && body[0] == 0x1F && body[1] == 0x8B) {   // gzip magic
    if (!gzUnwrap(body, bodyLen, jsonBuf, sizeof(jsonBuf), &jsonLen)) {
      Serial.printf("##WEATHER###: gunzip failed raw=%u\n", (unsigned)bodyLen);
      return false;
    }
  } else {
    jsonLen = (bodyLen < sizeof(jsonBuf) - 1) ? bodyLen : sizeof(jsonBuf) - 1;
    memcpy(jsonBuf, body, jsonLen);
  }
  jsonBuf[jsonLen] = '\0';
  char *line = (char *)jsonBuf;

  /* 和风业务状态码：200 才是成功，其余（401/403/429…）直接放弃本次 */
  {
    char code[8] = {0};
    char *p = strstr(line, "\"code\":\"");
    if (p) sscanf(p, "\"code\":\"%7[^\"]", code);
    if (strcmp(code, "200") != 0) {
      Serial.printf("##WEATHER###: api code=%s\n", code[0] ? code : "?");
      return false;
    }
  }

  char desc[96] = {0};
  char icon[8] = {0};
  char windDir[24] = {0};
  float tempf = 0, tempfl = 0, wind_speed = 0;
  int hum = 0, press = 0, wind_deg = 0;
  int wind_scale = -1;      // 和风的蒲福风级；"-" 或缺失时按 km/h 反算
  bool result = true;
  char *cursor;

  cursor = strstr(line, "\"text\":\"");
  if (cursor) sscanf(cursor, "\"text\":\"%95[^\"]", desc);
  else result = false;

  cursor = strstr(line, "\"icon\":\"");
  if (cursor) {
    sscanf(cursor, "\"icon\":\"%7[^\"]", icon);
    strncpy(timekeeper.weatherIcon, icon, sizeof(timekeeper.weatherIcon) - 1);
    timekeeper.weatherIcon[sizeof(timekeeper.weatherIcon) - 1] = '\0';
  } else result = false;

  cursor = strstr(line, "\"temp\":\"");
  if (cursor) {
    sscanf(cursor, "\"temp\":\"%f", &tempf);
    timekeeper.tempC = tempf;
    timekeeper.hasTemp = true;
  } else result = false;

  cursor = strstr(line, "\"feelsLike\":\"");
  if (cursor) sscanf(cursor, "\"feelsLike\":\"%f", &tempfl);

  cursor = strstr(line, "\"humidity\":\"");
  if (cursor) sscanf(cursor, "\"humidity\":\"%d", &hum);
  else result = false;

  cursor = strstr(line, "\"pressure\":\"");
  if (cursor) sscanf(cursor, "\"pressure\":\"%d", &press);
  else result = false;

  cursor = strstr(line, "\"wind360\":\"");
  if (cursor) sscanf(cursor, "\"wind360\":\"%d", &wind_deg);

  cursor = strstr(line, "\"windDir\":\"");
  if (cursor) sscanf(cursor, "\"windDir\":\"%23[^\"]", windDir);

  cursor = strstr(line, "\"windSpeed\":\"");
  if (cursor) sscanf(cursor, "\"windSpeed\":\"%f", &wind_speed);
  else result = false;

  /* 风力等级：和风直接给出蒲福风级，无风或数据缺失时为 "-" */
  cursor = strstr(line, "\"windScale\":\"");
  if (cursor) {
    int v = 0;
    if (sscanf(cursor, "\"windScale\":\"%d", &v) == 1 && v >= 0 && v <= 17) {
      wind_scale = v;
    }
  }
  if (wind_scale < 0) wind_scale = beaufortFromKmh(wind_speed);

  if (!result) {
    Serial.println("##WEATHER###: parse incomplete");
    return false;
  }

  /* 直接使用和风返回的站点气压，不做海拔换算。
     和风的 pressure 是观测站气压，换算到海平面需要准确的站点海拔，
     而 grndHeight 在多数配置下为 0，强行修正反而引入偏差。 */
  int press_value = press;
  if (press_value < 300 || press_value > 1200) press_value = press;   // 兜底

#ifdef IMPERIALUNIT
  float press_inHg = press_value * 0.02953f;
  float wind_mph = wind_speed / 1.609344f;    // 和风固定 km/h
#else
  int press_hPa = press_value;
  float wind_km = wind_speed;                 // 已是 km/h，不再乘 3.6
#endif

#ifdef USE_NEXTION
  nextion.putcmdf("press_txt.txt=\"%dmm\"", press);
  nextion.putcmdf("hum_txt.txt=\"%d%%\"", hum);
  char cmd[30];
  snprintf(cmd, sizeof(cmd) - 1, "temp_txt.txt=\"%.1f\"", tempf);
  nextion.putcmd(cmd);
  /* 和风是 3 位数字码：1xx 晴到阴、3xx 雨、4xx 雪、5xx 雾霾 */
  int iconofset = 9;
  if (icon[0] == '1') iconofset = (strcmp(icon, "100") == 0 || strcmp(icon, "150") == 0) ? 0 : 1;
  else if (icon[0] == '3') iconofset = 5;
  else if (icon[0] == '4') iconofset = 7;
  else if (icon[0] == '5') iconofset = 8;
  nextion.putcmd("cond_img.pic", 50 + iconofset);
  nextion.weatherVisible(1);
#endif

  Serial.printf(
    "##WEATHER###: %s temp=%.1f press=%d(site) hum=%d wind=%.0fkm/h(%d级) dir=%s icon=%s\n",
    desc, tempf, press, hum, wind_speed, wind_scale, windDir, icon
  );

  const char *wdirStr = (windDir[0] != '\0') ? windDir : "";

  /* 空气质量单独取一次，失败不阻断天气主体 */
  _fetchAirQuality();

  /* AQI 作为可选后缀。用空串占位可以让三种格式串的参数个数保持一致，
     避免 printf 参数与格式符失配。 */
  char aqiBuf[32] = {0};
  if (config.store.showaqi && timekeeper.aqi > 0) {
    snprintf(aqiBuf, sizeof(aqiBuf), "，空气%s %d",
             timekeeper.aqiCat[0] ? timekeeper.aqiCat : "", timekeeper.aqi);
  }

  if (config.store.shortWeather) {
    // SHORT: "%d hPa，湿度 %d%%，%s%d级"
    sprintf_P(
      timekeeper.weatherBuf,
      (PGM_P)LANG::getWeatherFmt(),
    #ifdef IMPERIALUNIT
      press_inHg,
    #else
      press_hPa,
    #endif
      hum,
      wdirStr,
      wind_scale
    );
  } else {
    // LONG
  #if EXT_WEATHER
    sprintf_P(
      timekeeper.weatherBuf,
      (PGM_P)LANG::getWeatherFmt(),
      desc,
      tempf,
      tempfl,
    #ifdef IMPERIALUNIT
      press_inHg,
    #else
      press_hPa,
    #endif
      hum,
      wdirStr,
      wind_scale,
      aqiBuf
    );
  #else
    sprintf_P(
      timekeeper.weatherBuf,
      (PGM_P)LANG::getWeatherFmt(),
      desc,
      tempf,
    #ifdef IMPERIALUNIT
      press_inHg,
    #else
      press_hPa,
    #endif
      hum,
      wdirStr,
      wind_scale,
      aqiBuf
    );
  #endif
  }

  Serial.printf("##WEATHER###: buf=%s\n", timekeeper.weatherBuf);
  display.putRequest(NEWWEATHER);
  return true;
#endif  // if (DSP_MODEL!=DSP_DUMMY || defined(USE_NEXTION)) && !defined(HIDE_WEATHER)
  return false;
}

/* 空气质量：和风 /v7/air/now，需要独立的一次 HTTPS 请求。
   响应同样强制 gzip。任何失败都只是保留旧值，不影响天气主体。 */
static bool _fetchAirQuality() {
#if (DSP_MODEL != DSP_DUMMY || defined(USE_NEXTION)) && !defined(HIDE_WEATHER)
  if (!config.store.showaqi) return false;
  if (strlen(config.store.weatherkey) == 0) return false;

  /* 语言同样只接受 ISO 639 值 */
  char langBuf[8];
  copyP(langBuf, sizeof(langBuf), (PGM_P)LANG::weatherLang);
  const char *lang = "en";
  if (langBuf[0] == 'z' && langBuf[1] == 'h') lang = "zh";

  const char *host = config.store.weatherhost;
  if (strlen(host) == 0) host = "api.qweather.com";

  char path[200];
  int n = snprintf(path, sizeof(path),
                   "/v7/air/now?location=%s,%s&lang=%s&key=%s",
                   config.store.weatherlon, config.store.weatherlat,
                   lang, config.store.weatherkey);
  if (n <= 0 || (size_t)n >= sizeof(path)) return false;

  static uint8_t raw[1200];
  static uint8_t js[1536];

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(8000);
  if (!client.connect(host, 443, 10000)) {
    client.stop();
    return false;
  }

  char req[360];
  snprintf(req, sizeof(req),
           "GET %s HTTP/1.1\r\n"
           "Host: %s\r\n"
           "Accept: */*\r\n"
           "Accept-Encoding: gzip\r\n"
           "User-Agent: yoRadio\r\n"
           "Connection: close\r\n\r\n",
           path, host);
  size_t reqLen = strlen(req), wrote = 0;
  while (wrote < reqLen) {
    size_t w = client.write((const uint8_t *)req + wrote, reqLen - wrote);
    if (w == 0) break;
    wrote += w;
    vTaskDelay(1);
  }
  client.flush();

  size_t total = 0;
  uint32_t lastRx = millis();
  while (total < sizeof(raw) - 1) {
    int avail = client.available();
    if (avail > 0) {
      size_t room = sizeof(raw) - 1 - total;
      size_t want = ((size_t)avail < room) ? (size_t)avail : room;
      int r = client.read(raw + total, want);
      if (r > 0) {
        total += (size_t)r;
        lastRx = millis();
        continue;
      }
    }
    if (!client.connected()) break;
    if (millis() - lastRx > 5000UL) break;
    vTaskDelay(5 / portTICK_PERIOD_MS);
  }
  client.stop();
  raw[total] = '\0';

  if (total < 32) return false;
  if (strncmp((const char *)raw, "HTTP/1.", 7) != 0 ||
      !(strstr((char *)raw, " 200 ") || strstr((char *)raw, " 200\r"))) {
    Serial.printf("##WEATHER###: air http failed\n");
    return false;
  }

  char *body = strstr((char *)raw, "\r\n\r\n");
  if (!body) return false;
  body += 4;
  size_t off = (size_t)(body - (const char *)raw);
  size_t blen = (total > off) ? (total - off) : 0;
  if (blen == 0) return false;

  size_t jlen = 0;
  const uint8_t *bp = (const uint8_t *)body;
  if (blen > 2 && bp[0] == 0x1F && bp[1] == 0x8B) {
    if (!gzUnwrap(bp, blen, js, sizeof(js), &jlen)) {
      Serial.println("##WEATHER###: air gunzip failed");
      return false;
    }
  } else {
    jlen = (blen < sizeof(js) - 1) ? blen : sizeof(js) - 1;
    memcpy(js, bp, jlen);
  }
  js[jlen] = '\0';

  char code[8] = {0};
  char *p = strstr((char *)js, "\"code\":\"");
  if (p) sscanf(p, "\"code\":\"%7[^\"]", code);
  if (strcmp(code, "200") != 0) {
    Serial.printf("##WEATHER###: air api code=%s\n", code[0] ? code : "?");
    return false;
  }

  int aqi = 0;
  char cat[12] = {0};
  p = strstr((char *)js, "\"aqi\":\"");
  if (p) sscanf(p, "\"aqi\":\"%d", &aqi);
  p = strstr((char *)js, "\"category\":\"");
  if (p) sscanf(p, "\"category\":\"%11[^\"]", cat);

  if (aqi <= 0) return false;

  timekeeper.aqi = aqi;
  strlcpy(timekeeper.aqiCat, cat, sizeof(timekeeper.aqiCat));
  Serial.printf("##WEATHER###: air %s aqi=%d\n", cat, aqi);
  return true;
#else
  return false;
#endif
}
//******************
