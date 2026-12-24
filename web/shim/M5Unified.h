// M5Unified for the browser: the same names the Cardputer apps call, backed by web_platform.cpp / runtime/cardputer.js.
#pragma once
#include <Arduino.h>
#include "M5GFX.h"
#include <time.h>

extern "C" {
// implemented in web_platform.cpp (EM_JS -> window.CP)
void cp_snd_tone(float freq, uint32_t ms, int ch, int stop);
void cp_snd_pcm(const void* data, size_t n, uint32_t rate, int stereo, uint32_t repeat, int ch, int stop, int kind);
void cp_snd_stop(int ch);
void cp_snd_volume(int v, int ch);
double cp_snd_ahead_ms(int ch);
int cp_snd_tone_active(int ch);
int cp_mic_start(uint32_t rate);
void cp_mic_stop();
size_t cp_mic_read(int16_t* dst, size_t n, uint32_t rate);
int cp_btn_state();                              // bit0: BtnA (G0)
int cp_imu_read(float* ax, float* ay, float* az);
void cp_time_now(int* ymdhmsw);                  // browser clock: y,m,d,h,mi,s,weekday
}

namespace m5 {

enum board_t { board_unknown = 0, board_M5Cardputer = 20, board_M5CardputerADV = 21 };
enum imu_t { imu_unknown = 0, imu_mpu6886 = 1, imu_bmi270 = 6 };
enum pin_name_t { in_i2c_scl, in_i2c_sda };

struct rtc_date_t { int16_t year = 2000; int8_t month = 1, date = 1, weekDay = 0; };
struct rtc_time_t { int8_t hours = 0, minutes = 0, seconds = 0; };
struct rtc_datetime_t { rtc_date_t date; rtc_time_t time; };

class RTC_Class {
public:
    bool begin() { return true; }
    bool isEnabled() const { return true; }
    bool getDateTime(rtc_datetime_t* dt) {
        int v[7]; cp_time_now(v);
        dt->date.year = (int16_t)v[0]; dt->date.month = (int8_t)v[1]; dt->date.date = (int8_t)v[2];
        dt->time.hours = (int8_t)v[3]; dt->time.minutes = (int8_t)v[4]; dt->time.seconds = (int8_t)v[5];
        dt->date.weekDay = (int8_t)v[6];
        return true;
    }
    rtc_datetime_t getDateTime() { rtc_datetime_t d; getDateTime(&d); return d; }
    rtc_date_t getDate() { return getDateTime().date; }
    rtc_time_t getTime() { return getDateTime().time; }
    // the page clock is the browser's; setting it from an app has no effect
    void setDateTime(const struct tm*) {}
    void setDateTime(const rtc_datetime_t&) {}
    void setDateTime(const rtc_datetime_t*) {}
    void setDate(const rtc_date_t&) {}
    void setTime(const rtc_time_t&) {}
    int8_t getVoltLow() { return 0; }
};

class IMU_Class {
public:
    bool begin() { return true; }
    bool isEnabled() const { return true; }
    imu_t getType() const { return imu_bmi270; }
    bool update() { return true; }
    bool getAccel(float* x, float* y, float* z) { cp_imu_read(x, y, z); return true; }
    bool getGyro(float* x, float* y, float* z) { *x = *y = *z = 0; return true; }
    bool getTemp(float* t) { *t = 24; return true; }
};

class Button_Class {
public:
    void setState(bool down, uint32_t now) {
        was_pressed_ = down && !down_;
        was_released_ = !down && down_;
        if (was_released_) last_hold_ = now - changed_;
        if (down != down_) changed_ = now;
        down_ = down; now_ = now;
        hold_ = down && (now - changed_ >= hold_ms_);
        was_hold_ = hold_ && !hold_reported_;
        if (was_hold_) hold_reported_ = true;
        if (!down) hold_reported_ = false;
    }
    bool isPressed() const { return down_; }
    bool isReleased() const { return !down_; }
    bool wasPressed() const { return was_pressed_; }
    bool wasReleased() const { return was_released_; }
    bool wasClicked() const { return was_released_ && last_hold_ < hold_ms_; }
    bool wasHold() const { return was_hold_; }
    bool isHolding() const { return hold_; }
    bool pressedFor(uint32_t ms) const { return down_ && now_ - changed_ >= ms; }
    bool releasedFor(uint32_t ms) const { return !down_ && now_ - changed_ >= ms; }
    bool wasReleaseFor(uint32_t ms) const { return was_released_ && last_hold_ >= ms; }
    bool wasSingleClicked() const { return wasClicked(); }
    bool wasDoubleClicked() const { return false; }
    bool wasDecideClickCount() const { return false; }
    uint32_t getClickCount() const { return 0; }
    uint32_t lastChange() const { return changed_; }
    void setHoldThresh(uint32_t ms) { hold_ms_ = ms; }
    void setDebounceThresh(uint32_t) {}
private:
    bool down_ = false, was_pressed_ = false, was_released_ = false, hold_ = false, was_hold_ = false, hold_reported_ = false;
    uint32_t changed_ = 0, now_ = 0, last_hold_ = 0, hold_ms_ = 500;
};

class Speaker_Class {
public:
    struct config_t {
        int pin_data_out = -1, pin_bck = -1, pin_ws = -1;
        uint32_t sample_rate = 48000;
        bool stereo = false, buzzer = false, use_dac = false;
        uint8_t dac_zero_level = 0, magnification = 16;
        int8_t i2s_port = 1;
        uint16_t dma_buf_len = 256, dma_buf_count = 8;
        uint8_t task_priority = 2, task_pinned_core = 255;
    };
    config_t config() const { return cfg_; }
    void config(const config_t& c) { cfg_ = c; }
    bool begin() { on_ = true; return true; }
    void end() { on_ = false; cp_snd_stop(-1); }
    bool isEnabled() const { return on_; }
    bool isRunning() const { return on_; }
    void setVolume(uint8_t v) { vol_ = v; cp_snd_volume(v, -1); }
    uint8_t getVolume() const { return vol_; }
    void setAllChannelVolume(uint8_t v) { setVolume(v); }
    void setChannelVolume(uint8_t ch, uint8_t v) { if (ch < 8) chv_[ch] = v; cp_snd_volume(v, ch); }
    uint8_t getChannelVolume(uint8_t ch) const { return ch < 8 ? chv_[ch] : 0; }
    bool tone(float freq, uint32_t ms = 0xFFFFFFFF, int ch = -1, bool stop_current = true) {
        if (!on_) return false;
        cp_snd_tone(freq, ms, ch, stop_current ? 1 : 0); return true;
    }
    bool playRaw(const int8_t* d, size_t n, uint32_t rate = 44100, bool stereo = false, uint32_t repeat = 1, int ch = -1, bool stop = false) { return pcm(d, n, rate, stereo, repeat, ch, stop, 0); }
    bool playRaw(const uint8_t* d, size_t n, uint32_t rate = 44100, bool stereo = false, uint32_t repeat = 1, int ch = -1, bool stop = false) { return pcm(d, n, rate, stereo, repeat, ch, stop, 1); }
    bool playRaw(const int16_t* d, size_t n, uint32_t rate = 44100, bool stereo = false, uint32_t repeat = 1, int ch = -1, bool stop = false) { return pcm(d, n, rate, stereo, repeat, ch, stop, 2); }
    bool playWav(const uint8_t*, size_t = ~0u, uint32_t = 1, int = -1, bool = false) { return false; }
    void stop(int ch = -1) { cp_snd_stop(ch); }
    // number of queued sounds on the channel (0 = idle); with ch<0 over all channels
    size_t isPlaying(uint8_t ch) {
        double ahead = cp_snd_ahead_ms(ch);
        if (ahead <= 0) return cp_snd_tone_active(ch) ? 1 : 0;
        size_t n = (size_t)(ahead / 25.0) + 1; return n > 8 ? 8 : n;   // ~25 ms per "slot": apps that keep two chunks queued keep ~50 ms in WebAudio
    }
    size_t getPlayingChannels() { size_t m = 0; for (int i = 0; i < 8; i++) if (isPlaying(i)) m |= (1u << i); return m; }
    size_t isPlaying() { return getPlayingChannels() ? 1 : 0; }
private:
    bool pcm(const void* d, size_t n, uint32_t rate, bool stereo, uint32_t repeat, int ch, bool stop, int kind) {
        if (!on_) return false;
        cp_snd_pcm(d, n, rate, stereo ? 1 : 0, repeat, ch, stop ? 1 : 0, kind); return true;
    }
    config_t cfg_;
    bool on_ = true;
    uint8_t vol_ = 128;
    uint8_t chv_[8] = {255, 255, 255, 255, 255, 255, 255, 255};
};

class Mic_Class {
public:
    struct config_t {
        int pin_data_in = -1, pin_bck = -1, pin_mck = -1, pin_ws = -1;
        uint32_t sample_rate = 16000;
        bool stereo = false, over_sampling = false;
        uint8_t magnification = 16, noise_filter_level = 0;
        bool use_adc = false, input_offset = false;
        int8_t i2s_port = 0;
        uint16_t dma_buf_len = 128, dma_buf_count = 8;
        uint8_t task_priority = 2, task_pinned_core = 255;
    };
    config_t config() const { return cfg_; }
    void config(const config_t& c) { cfg_ = c; }
    bool begin() { rate_ = cfg_.sample_rate; ok_ = cp_mic_start(cfg_.sample_rate) != 0; return ok_; }
    void end() { cp_mic_stop(); ok_ = false; }
    bool isEnabled() const { return true; }
    bool isRunning() const { return ok_; }
    // The browser delivers samples on its own clock: record() copies what has arrived (zero-fills the rest) and is "done" at once.
    bool record(int16_t* dst, size_t n, uint32_t rate = 0, bool = false) { if (rate) rate_ = rate; return rec(dst, n); }
    bool record(uint8_t* dst, size_t n, uint32_t = 0, bool = false) { memset(dst, 128, n); return true; }
    size_t isRecording() const { return 0; }
    void setSampleRate(uint32_t r) { cfg_.sample_rate = r; }
private:
    bool rec(int16_t* dst, size_t n) {
        size_t got = ok_ ? cp_mic_read(dst, n, rate_) : 0;
        if (got < n) memset(dst + got, 0, (n - got) * 2);
        return true;
    }
    config_t cfg_;
    bool ok_ = false;
    uint32_t rate_ = 16000;
};

class Power_Class {
public:
    int32_t getBatteryLevel() { return 100; }
    bool isCharging() { return false; }
    int16_t getBatteryVoltage() { return 4100; }
    void powerOff() {}
    void deepSleep(uint64_t = 0, bool = false) {}
    void setLed(uint8_t) {}
    void setExtOutput(bool, int = 0) {}
};

class M5Unified {
public:
    struct config_t {
        bool serial_baudrate_unused = false;
        uint32_t serial_baudrate = 115200;
        bool clear_display = true, output_power = true, internal_imu = true, internal_rtc = true, internal_spk = true, internal_mic = true;
        bool external_imu = false, external_rtc = false, led_brightness = false, fallback_board = false;
        bool external_speaker_hat = false, external_speaker_unused = false;
        struct { bool module_display = false, hat_spk = false, hat_spk2 = false, atomic_spk = false, atomic_echo = false, module_rca = false; } external_speaker;
        bool disable_rtc_irq = false;
        uint32_t internal_spk_unused = 0;
    };
    static config_t config() { return config_t(); }
    void begin() { begin(config()); }
    void begin(const config_t&) {
        Display.begin();
        started_ = true;
    }
    void update() { BtnA.setState(cp_btn_state() & 1, millis()); }
    board_t getBoard() const { return board_M5CardputerADV; }
    imu_t getImuType() const { return imu_bmi270; }
    Button_Class& getButton(int) { return BtnA; }
    M5GFX Display;
    M5GFX& Lcd = Display;
    Speaker_Class Speaker;
    Mic_Class Mic;
    IMU_Class Imu;
    RTC_Class Rtc;
    Power_Class Power;
    Button_Class BtnA;
private:
    bool started_ = false;
};
}  // namespace m5

extern m5::M5Unified M5;
