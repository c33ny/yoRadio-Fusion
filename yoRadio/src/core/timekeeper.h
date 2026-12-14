#ifndef timekeeper_h
#define timekeeper_h
#pragma once

void _syncTask(void * pvParameters);
bool _getWeather();

class TimeKeeper {
  public:
    volatile bool forceWeather;
    volatile bool forceTimeSync;
    volatile bool busy;
    char *weatherBuf;
    char weatherIcon[5];
    float tempC = 0;
    bool hasTemp = false;
    int  aqi = 0;              // 空气质量指数，0 表示无数据
    char aqiCat[12] = {0};     // 优 / 良 / 轻度污染 …
  public:
    TimeKeeper();
    bool loop0();
    bool loop1();
    void timeTask();
    void weatherTask();
    void waitAndReturnPlayer(uint8_t time_s);
    /* time_s 必须是 32 位: 调用方会传分钟*60(如 softapdelay 最长 255 分钟),
       用 uint8_t 会把 >255s 的延时节流成 300->44、1800->8 这样的错值。 */
    void waitAndDo(uint32_t time_s, void (*callback)());
  private:
    uint32_t _returnPlayerTime, _doAfterTime;
    void (*_aftercallback)();
    void (*_watchdogcallback)();
    void _upRSSI();
    void _upSDPos();
    void _upClock();
    void _upScreensaver();
    void _returnPlayer();
    void _doAfterWait();
    void _doWatchDog();
    
};

extern TimeKeeper timekeeper;

#endif
