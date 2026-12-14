// Мини-Nexi: плата ESP32-C3 + ES8311 + OLED 0.96" (клоны Xmini-C3, например YYLX-C3-AI-EJ).
// У таких плат две разводки: как Xmini-C3 (I2C 3/4, усилитель на GPIO11) и как Xmini-C3 V3 (I2C 0/1, усилитель на GPIO10).
// При включении ищем кодек ES8311 по его ID на обоих вариантах и берём ту разводку, где он ответил.
// Экран — «часы с Nexi» (nexi_mini_display.h): часы сверху, звезда Nexi посередине.
#include "wifi_board.h"
#include "codecs/es8311_audio_codec.h"
#include "display/oled_display.h"
#include "application.h"
#include "button.h"
#include "led/single_led.h"
#include "mcp_server.h"
#include "settings.h"
#include "config.h"
#include "power_save_timer.h"
#include "press_to_talk_mcp_tool.h"
#include "nexi_mini_display.h"

#include <esp_log.h>
#include <esp_efuse_table.h>
#include <driver/i2c_master.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>

#define TAG "NexiMiniC3"

struct MiniPins {
    const char* name;
    gpio_num_t sda, scl, mclk, ws, bclk, din, dout, pa;
    bool needs_efuse;   // GPIO11 — только после прожига VDD_SPI_AS_GPIO
};
static const MiniPins kVariants[] = {
    {"xmini-c3", GPIO_NUM_3, GPIO_NUM_4, GPIO_NUM_10, GPIO_NUM_6, GPIO_NUM_8, GPIO_NUM_7, GPIO_NUM_5, GPIO_NUM_11, true},
    {"xmini-c3-v3", GPIO_NUM_0, GPIO_NUM_1, GPIO_NUM_8, GPIO_NUM_5, GPIO_NUM_7, GPIO_NUM_6, GPIO_NUM_4, GPIO_NUM_10, false},
};

class XminiC3Board : public WifiBoard {
private:
    i2c_master_bus_handle_t codec_i2c_bus_ = nullptr;
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    Display* display_ = nullptr;
    Button boot_button_;
    PowerSaveTimer* power_save_timer_ = nullptr;
    PressToTalkMcpTool* press_to_talk_tool_ = nullptr;
    const MiniPins* pins_ = &kVariants[0];

    void InitializePowerSaveTimer() {
        power_save_timer_ = new PowerSaveTimer(160, 300);
        power_save_timer_->OnEnterSleepMode([this]() { GetDisplay()->SetPowerSaveMode(true); });
        power_save_timer_->OnExitSleepMode([this]() { GetDisplay()->SetPowerSaveMode(false); });
        power_save_timer_->SetEnabled(true);
    }

    bool MakeBus(const MiniPins& p) {
        i2c_master_bus_config_t cfg = {};
        cfg.i2c_port = I2C_NUM_0;
        cfg.sda_io_num = p.sda;
        cfg.scl_io_num = p.scl;
        cfg.clk_source = I2C_CLK_SRC_DEFAULT;
        cfg.glitch_ignore_cnt = 7;
        cfg.flags.enable_internal_pullup = 1;
        return i2c_new_master_bus(&cfg, &codec_i2c_bus_) == ESP_OK;
    }

    // ES8311 отвечает ID 0x83 0x11 в регистрах 0xFD/0xFE — простого ACK мало (на чужой разводке бывает ложный)
    bool IsEs8311Present() {
        i2c_master_dev_handle_t dev = nullptr;
        i2c_device_config_t dev_cfg = {};
        dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        dev_cfg.device_address = 0x18;
        dev_cfg.scl_speed_hz = 100 * 1000;
        if (i2c_master_bus_add_device(codec_i2c_bus_, &dev_cfg, &dev) != ESP_OK) return false;
        uint8_t reg = 0xFD, id1 = 0, id2 = 0;
        esp_err_t e1 = i2c_master_transmit_receive(dev, &reg, 1, &id1, 1, 100);
        reg = 0xFE;
        esp_err_t e2 = i2c_master_transmit_receive(dev, &reg, 1, &id2, 1, 100);
        i2c_master_bus_rm_device(dev);
        ESP_LOGI(TAG, "ES8311 id: %s %s 0x%02X 0x%02X", esp_err_to_name(e1), esp_err_to_name(e2), id1, id2);
        return e1 == ESP_OK && e2 == ESP_OK && id1 == 0x83 && id2 == 0x11;
    }

    void InitializeCodecI2c() {
        for (const auto& v : kVariants) {
            if (!MakeBus(v)) continue;
            if (IsEs8311Present()) { pins_ = &v; ESP_LOGI(TAG, "разводка платы: %s", v.name); return; }
            i2c_del_master_bus(codec_i2c_bus_);
            codec_i2c_bus_ = nullptr;
        }
        // кодек не нашёлся — оставляем шину первого варианта (экран, может, жив), звука не будет
        ESP_LOGE(TAG, "ES8311 не найден ни на одной из разводок");
        MakeBus(kVariants[0]);
    }

    void InitializeSsd1306Display() {
        esp_lcd_panel_io_i2c_config_t io_config = {};
        io_config.dev_addr = 0x3C;
        io_config.scl_speed_hz = 400 * 1000;
        io_config.control_phase_bytes = 1;
        io_config.dc_bit_offset = 6;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        if (esp_lcd_new_panel_io_i2c(codec_i2c_bus_, &io_config, &panel_io_) != ESP_OK) { display_ = new NoDisplay(); return; }
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = GPIO_NUM_NC;
        panel_config.bits_per_pixel = 1;
        esp_lcd_panel_ssd1306_config_t ssd1306_config = { .height = static_cast<uint8_t>(DISPLAY_HEIGHT) };
        panel_config.vendor_config = &ssd1306_config;
        if (esp_lcd_new_panel_ssd1306(panel_io_, &panel_config, &panel_) != ESP_OK) { display_ = new NoDisplay(); return; }
        esp_lcd_panel_reset(panel_);
        if (esp_lcd_panel_init(panel_) != ESP_OK) { display_ = new NoDisplay(); return; }
        esp_lcd_panel_disp_on_off(panel_, true);
        display_ = new NexiMiniDisplay(panel_io_, panel_, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            if (nexi::alarm::Stop()) return;   // звенит будильник — кнопка его выключает
            auto& app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) { EnterWifiConfigMode(); return; }
            if (!press_to_talk_tool_ || !press_to_talk_tool_->IsPressToTalkEnabled()) app.ToggleChatState();
        });
        boot_button_.OnPressDown([this]() {
            if (power_save_timer_) power_save_timer_->WakeUp();
            if (nexi::alarm::ringing) return;
            if (press_to_talk_tool_ && press_to_talk_tool_->IsPressToTalkEnabled()) Application::GetInstance().StartListening();
        });
        boot_button_.OnPressUp([this]() {
            if (press_to_talk_tool_ && press_to_talk_tool_->IsPressToTalkEnabled()) Application::GetInstance().StopListening();
        });
    }

    void InitializeTools() {
        press_to_talk_tool_ = new PressToTalkMcpTool();
        press_to_talk_tool_->Initialize();
    }

public:
    XminiC3Board() : boot_button_(BOOT_BUTTON_GPIO) {
        InitializeCodecI2c();
        InitializeSsd1306Display();
        InitializeButtons();
        InitializePowerSaveTimer();
        InitializeTools();
        // усилитель на GPIO11 работает только как обычная ножка: так делает и родная прошивка Xmini-C3,
        // и только когда кодек точно найден на этой разводке
        if (pins_->needs_efuse && codec_i2c_bus_ && IsEs8311Present()) esp_efuse_write_field_bit(ESP_EFUSE_VDD_SPI_AS_GPIO);
    }

    virtual Led* GetLed() override {
        static SingleLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual Display* GetDisplay() override { return display_; }

    virtual AudioCodec* GetAudioCodec() override {
        static Es8311AudioCodec audio_codec(codec_i2c_bus_, I2C_NUM_0, AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE,
            pins_->mclk, pins_->bclk, pins_->ws, pins_->dout, pins_->din, pins_->pa, AUDIO_CODEC_ES8311_ADDR);
        return &audio_codec;
    }

    virtual void SetPowerSaveLevel(PowerSaveLevel level) override {
        if (level != PowerSaveLevel::LOW_POWER) power_save_timer_->WakeUp();
        WifiBoard::SetPowerSaveLevel(level);
    }
};

DECLARE_BOARD(XminiC3Board);
