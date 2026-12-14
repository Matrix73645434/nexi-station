// Мини-Nexi: экран OLED 0.96" (128×64) — «часы с Nexi».
//   сверху     — крупные часы ЧЧ:ММ (двоеточие мигает), по углам — значки Wi‑Fi и громкости;
//   посередине — звезда Nexi: крупная, пока на экране ничего нет; поменьше, когда снизу текст;
//                «дышит», пока Nexi говорит;
//   снизу      — состояние («Слушаю…»), уведомления и бегущая строка с ответом Nexi.
// Будильник звенит — экран мигает, внизу «Будильник! Нажми кнопку».
// Чтобы OLED не выгорал от часов, которые горят сутками: раз в 3 минуты картинка сдвигается на пиксель,
// а ночью (23:00–7:00) экран притушен.
#pragma once

#include <ctime>
#include <string>

#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>

#include "display/oled_display.h"
#include "lvgl_theme.h"
#include "application.h"
#include "nexi_station.h"
#include "nexi_mini_gfx.h"

class NexiMiniDisplay : public OledDisplay {
public:
    NexiMiniDisplay(esp_lcd_panel_io_handle_t io, esp_lcd_panel_handle_t panel, int width, int height,
                    bool mirror_x, bool mirror_y)
        : OledDisplay(io, panel, width, height, mirror_x, mirror_y), io_(io), panel_(panel) {}

    void SetupUI() override {
        if (setup_ui_called_) return;
        Display::SetupUI();
        Build();
    }

    void SetStatus(const char* status) override {
        DisplayLockGuard lock(this);
        if (!status_label_) return;
        status_text_ = Clean(status);
        lv_label_set_text(status_label_, status_text_.c_str());
        status_at_ = lv_tick_get();
    }

    using LvglDisplay::ShowNotification;
    void ShowNotification(const char* notification, int duration_ms = 3000) override {
        // на OLED нет цветных смайликов — убираем их из «📱 Nexi на телефоне подключён» и т.п.
        std::string s = Clean(notification);
        LvglDisplay::ShowNotification(s.c_str(), duration_ms);
    }

    void SetChatMessage(const char* role, const char* content) override {
        DisplayLockGuard lock(this);
        if (!chat_label_) return;
        chat_text_ = Clean(content);
        chat_at_ = lv_tick_get();
        lv_label_set_text(chat_label_, chat_text_.c_str());
    }

    void RemoveChatMessage(const char* role, const char* content) override {
        DisplayLockGuard lock(this);
        if (!chat_label_ || content == nullptr || Clean(content) != chat_text_) return;
        chat_text_.clear();
        lv_label_set_text(chat_label_, "");
    }

    // вместо смайликов — всегда звезда Nexi
    bool SetEmotion(const char* emotion) override { return true; }

private:
    esp_lcd_panel_io_handle_t io_;
    esp_lcd_panel_handle_t panel_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* clock_ = nullptr;
    lv_obj_t* digit_[4] = {};
    lv_obj_t* colon_ = nullptr;
    lv_obj_t* star_ = nullptr;
    lv_obj_t* chat_label_ = nullptr;
    lv_obj_t* alarm_label_ = nullptr;
    std::string status_text_, chat_text_;
    uint32_t status_at_ = 0, chat_at_ = 0;
    int shown_min_ = -2;
    const lv_image_dsc_t* star_src_ = nullptr;
    int shift_ = 0;
    uint32_t shift_at_ = 0;
    int contrast_ = -1;
    bool inverted_ = false;
    uint32_t ticks_ = 0;

    // убрать то, чего нет в шрифте экрана: смайлики (4 байта UTF-8) и «вариант-селектор» U+FE0F; переносы → пробел
    static std::string Clean(const char* text) {
        std::string out;
        if (text == nullptr) return out;
        for (const unsigned char* p = (const unsigned char*)text; *p;) {
            if (*p >= 0xF0) { p++; while ((*p & 0xC0) == 0x80) p++; continue; }
            if (p[0] == 0xEF && p[1] == 0xB8 && p[2] == 0x8F) { p += 3; continue; }
            out += (*p == '\n' || *p == '\r') ? ' ' : (char)*p;
            p++;
        }
        size_t a = out.find_first_not_of(' ');
        return a == std::string::npos ? std::string() : out.substr(a);
    }

    static lv_obj_t* Box(lv_obj_t* parent) {
        lv_obj_t* o = lv_obj_create(parent);
        lv_obj_remove_style_all(o);
        lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
        return o;
    }

    lv_obj_t* BottomLabel() {
        lv_obj_t* l = lv_label_create(root_);
        lv_obj_set_width(l, LV_HOR_RES - 2);
        lv_label_set_long_mode(l, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -1);
        lv_label_set_text(l, "");
        return l;
    }

    void Build() {
        DisplayLockGuard lock(this);
        auto theme = static_cast<LvglTheme*>(current_theme_);
        auto text_font = theme->text_font()->font();
        auto icon_font = theme->icon_font()->font();

        lv_obj_t* screen = lv_screen_active();
        lv_obj_set_style_text_font(screen, text_font, 0);
        lv_obj_set_style_text_color(screen, lv_color_black(), 0);

        // всё на одном листе: его и сдвигаем от выгорания
        root_ = lv_obj_create(screen);
        lv_obj_set_size(root_, LV_HOR_RES, LV_VER_RES);
        lv_obj_set_style_pad_all(root_, 0, 0);
        lv_obj_set_style_border_width(root_, 0, 0);
        lv_obj_set_style_radius(root_, 0, 0);
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scrollbar_mode(root_, LV_SCROLLBAR_MODE_OFF);

        // значки по углам (их обновляет xiaozhi: Wi‑Fi, «без звука», батарея)
        network_label_ = lv_label_create(root_);
        lv_obj_set_style_text_font(network_label_, icon_font, 0);
        lv_label_set_text(network_label_, "");
        lv_obj_align(network_label_, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t* right = Box(root_);
        lv_obj_set_size(right, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
        lv_obj_align(right, LV_ALIGN_TOP_RIGHT, -1, 0);
        battery_label_ = lv_label_create(right);
        lv_obj_set_style_text_font(battery_label_, icon_font, 0);
        lv_label_set_text(battery_label_, "");
        mute_label_ = lv_label_create(right);
        lv_obj_set_style_text_font(mute_label_, icon_font, 0);
        lv_label_set_text(mute_label_, "");

        // часы: Ч Ч : М М (14 + 2 + 14 + 2 + 4 + 2 + 14 + 2 + 14 = 68 пикселей)
        clock_ = Box(root_);
        lv_obj_set_size(clock_, 68, 20);
        lv_obj_align(clock_, LV_ALIGN_TOP_MID, 0, 1);
        static const int xs[4] = {0, 16, 38, 54};
        for (int i = 0; i < 4; i++) {
            digit_[i] = lv_image_create(clock_);
            lv_image_set_src(digit_[i], &nexi_dig_minus);
            lv_obj_set_pos(digit_[i], xs[i], 0);
        }
        colon_ = lv_image_create(clock_);
        lv_image_set_src(colon_, &nexi_dig_colon);
        lv_obj_set_pos(colon_, 32, 0);

        star_ = lv_image_create(root_);
        SetStar(&nexi_star_big);

        // нижняя строка: состояние, уведомление, ответ Nexi, будильник — видна одна из них
        status_label_ = BottomLabel();
        notification_label_ = BottomLabel();
        lv_obj_add_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
        chat_label_ = BottomLabel();
        lv_obj_add_flag(chat_label_, LV_OBJ_FLAG_HIDDEN);
        alarm_label_ = BottomLabel();
        lv_label_set_text(alarm_label_, "Будильник! Нажми кнопку");
        lv_obj_add_flag(alarm_label_, LV_OBJ_FLAG_HIDDEN);
        // бегущая строка трогается не сразу — успеть прочитать начало
        static lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_delay(&a, 1000);
        lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
        for (lv_obj_t* l : {status_label_, notification_label_, chat_label_, alarm_label_}) {
            lv_obj_set_style_anim(l, &a, LV_PART_MAIN);
            lv_obj_set_style_anim_duration(l, lv_anim_speed_clamped(40, 300, 60000), LV_PART_MAIN);
        }

        shift_at_ = lv_tick_get();
        lv_timer_create([](lv_timer_t* t) { static_cast<NexiMiniDisplay*>(lv_timer_get_user_data(t))->Tick(); }, 250, this);
        Tick();
    }

    // звезда: крупная — под часами по центру всего свободного места; меньше — между часами и нижней строкой
    void SetStar(const lv_image_dsc_t* src) {
        if (star_src_ == src) return;
        star_src_ = src;
        lv_image_set_src(star_, src);
        int area_top = 22, area_h = (src == &nexi_star_big) ? 64 - 22 : 47 - 22;
        lv_obj_align(star_, LV_ALIGN_TOP_MID, 0, area_top + (area_h - (int)src->header.h) / 2);
    }

    // только если правда меняется — иначе LVGL перерисует строку, и экран лишний раз гоняется по I2C
    static void Show(lv_obj_t* o, bool on) {
        if (on == !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
        if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }

    void SetContrast(int v) {
        if (v == contrast_) return;
        contrast_ = v;
        uint8_t p = (uint8_t)v;
        esp_lcd_panel_io_tx_param(io_, 0x81, &p, 1);   // SSD1306: яркость (контраст)
    }

    // 4 раза в секунду, внутри задачи LVGL (замок уже взят)
    void Tick() {
        ticks_++;
        auto state = Application::GetInstance().GetDeviceState();
        bool ringing = nexi::alarm::ringing.load();

        // --- часы
        time_t now = time(nullptr);
        struct tm tm = {};
        localtime_r(&now, &tm);
        bool time_ok = tm.tm_year >= 2025 - 1900;   // время ещё не пришло ни с телефона, ни из интернета — «--:--»
        int minute = time_ok ? tm.tm_hour * 60 + tm.tm_min : -1;
        if (minute != shown_min_) {
            shown_min_ = minute;
            if (time_ok) {
                int d[4] = {tm.tm_hour / 10, tm.tm_hour % 10, tm.tm_min / 10, tm.tm_min % 10};
                for (int i = 0; i < 4; i++) lv_image_set_src(digit_[i], nexi_digits[d[i]]);
            } else {
                for (int i = 0; i < 4; i++) lv_image_set_src(digit_[i], &nexi_dig_minus);
            }
        }
        Show(colon_, !time_ok || (tm.tm_sec % 2 == 0));

        // --- нижняя строка: уведомление → будильник → ответ Nexi → состояние
        bool idle = state == kDeviceStateIdle;
        bool notif = !lv_obj_has_flag(notification_label_, LV_OBJ_FLAG_HIDDEN);
        // в покое внизу пусто (время и так видно сверху); ответ и ошибки остаются ещё 10 секунд
        bool chat = !notif && !ringing && !chat_text_.empty() && (!idle || lv_tick_elaps(chat_at_) < 10000);
        bool status = !notif && !ringing && !chat && !idle && !status_text_.empty();
        Show(alarm_label_, !notif && ringing);
        Show(chat_label_, chat);
        Show(status_label_, status);
        bool text = notif || ringing || chat || status;

        // --- звезда: «дышит», когда Nexi говорит или звенит будильник
        bool breathe = state == kDeviceStateSpeaking || ringing;
        if (!text) SetStar(&nexi_star_big);
        else if (breathe && (ticks_ / 2) % 2) SetStar(&nexi_star_small);
        else SetStar(&nexi_star_mid);

        // --- будильник: экран мигает
        bool inv = ringing && (ticks_ / 2) % 2;
        if (inv != inverted_) { inverted_ = inv; esp_lcd_panel_invert_color(panel_, inv); }

        // --- ночью притушить, днём (и когда звенит будильник) — ярко
        bool night = time_ok && (tm.tm_hour >= 23 || tm.tm_hour < 7);
        SetContrast(night && !ringing && idle ? 0x08 : 0xCF);

        // --- от выгорания: сдвиг на пиксель раз в 3 минуты (по кругу 0,0 → 1,0 → 1,1 → 0,1)
        if (lv_tick_elaps(shift_at_) > 3 * 60 * 1000) {
            shift_at_ = lv_tick_get();
            shift_ = (shift_ + 1) % 4;
            static const int dx[4] = {0, 1, 1, 0}, dy[4] = {0, 0, 1, 1};
            lv_obj_set_pos(root_, dx[shift_], dy[shift_]);
        }
    }
};
