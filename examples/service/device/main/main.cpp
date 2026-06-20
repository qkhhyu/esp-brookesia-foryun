/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include "boost/json.hpp"
#include "boost/thread.hpp"
#include "driver/i2c_master.h"
#include "esp_board_periph.h"
#include "esp_err.h"
#define BROOKESIA_LOG_TAG "Main"
#include "brookesia/lib_utils.hpp"
#include "brookesia/service_manager.hpp"
#include "brookesia/service_helper/device.hpp"
#include "brookesia/service_helper/nvs.hpp"
#include "brookesia/hal_interface.hpp"
#include "brookesia/hal_adaptor.hpp"

using namespace esp_brookesia;
using DeviceHelper = service::helper::Device;
using NVSHelper = service::helper::NVS;
using DisplayBrightnessEventMonitor =
    DeviceHelper::EventMonitor<DeviceHelper::EventId::DisplayBacklightBrightnessChanged>;
using DisplayOnOffEventMonitor = DeviceHelper::EventMonitor<DeviceHelper::EventId::DisplayBacklightOnOffChanged>;
using AudioVolumeEventMonitor = DeviceHelper::EventMonitor<DeviceHelper::EventId::AudioPlayerVolumeChanged>;
using AudioMuteEventMonitor = DeviceHelper::EventMonitor<DeviceHelper::EventId::AudioPlayerMuteChanged>;
using PowerBatteryStateEventMonitor = DeviceHelper::EventMonitor<DeviceHelper::EventId::PowerBatteryStateChanged>;
using PowerBatteryChargeConfigEventMonitor =
    DeviceHelper::EventMonitor<DeviceHelper::EventId::PowerBatteryChargeConfigChanged>;

constexpr uint32_t EXAMPLE_TEST_ACTION_DELAY_MS = 2000;
constexpr uint32_t AUDIO_PCM_SAMPLE_RATE = 16000;
constexpr uint8_t AUDIO_PCM_BITS = 16;
constexpr uint8_t AUDIO_PCM_CHANNELS = 1;
constexpr size_t WAV_HEADER_SIZE = 44;
constexpr uint32_t DEVICE_WAIT_EVENT_TIMEOUT_MS = EXAMPLE_TEST_ACTION_DELAY_MS;
constexpr uint32_t DISPLAY_COLOR_BAR_REFRESH_LINES = 16;
constexpr uint32_t DISPLAY_COLOR_BAR_REFRESH_DELAY_MS = 20;
constexpr const char *AUDIO_PCM_FILE_PATH = "/littlefs/audio.pcm";
constexpr const char *FORYUN_I2C_PERIPH_NAME = "i2c_master";
constexpr uint32_t FORYUN_I2C_PROBE_TIMEOUT_MS = 20;
constexpr uint32_t FORYUN_QMI8658_I2C_FREQ_HZ = 400000;
constexpr uint8_t QMI8658_REG_WHO_AM_I = 0x00;
constexpr uint8_t QMI8658_REG_REVISION = 0x01;
constexpr uint8_t QMI8658_REG_CTRL1 = 0x02;
constexpr uint8_t QMI8658_REG_CTRL2 = 0x03;
constexpr uint8_t QMI8658_REG_CTRL3 = 0x04;
constexpr uint8_t QMI8658_REG_CTRL7 = 0x08;
constexpr uint8_t QMI8658_REG_TEMP_L = 0x33;
constexpr uint8_t QMI8658_REG_AX_L = 0x35;
constexpr uint8_t QMI8658_WHO_AM_I_VALUE = 0x05;
constexpr float QMI8658_ACCEL_8G_LSB_DIV = 4096.0f;
constexpr float QMI8658_GYRO_512DPS_LSB_DIV = 64.0f;
constexpr float QMI8658_TEMP_LSB_DIV = 256.0f;

// Persistent handle for the QMI8658A I2C device. Created by qmi8658_acquire() and held
// for the lifetime of the dashboard loop so the sensor can be sampled each iteration.
struct Qmi8658Handle {
    i2c_master_dev_handle_t i2c_dev = nullptr;
    bool valid = false;
};

static bool get_capabilities(DeviceHelper::Capabilities &capabilities);
static bool get_board_info(DeviceHelper::BoardInfo &info);
static bool get_power_battery_info(DeviceHelper::PowerBatteryInfo &info);
static bool get_power_battery_state(DeviceHelper::PowerBatteryState &state);
static bool get_power_battery_charge_config(DeviceHelper::PowerBatteryChargeConfig &config);
static const std::vector<std::string> *get_capability_instances(
    const DeviceHelper::Capabilities &capabilities, std::string_view interface_name
);
static bool has_capability(const DeviceHelper::Capabilities &capabilities, std::string_view interface_name);
static void log_capability_status(
    const DeviceHelper::Capabilities &capabilities, std::string_view title, std::string_view interface_name
);
static bool fill_display_panel_color_bars();
static bool draw_text(
    hal::DisplayPanelIface *panel, uint32_t x, uint32_t y, std::string_view text, uint8_t scale,
    uint16_t fg_rgb565, uint16_t bg_rgb565
);
static bool draw_text_centered(
    hal::DisplayPanelIface *panel, uint32_t panel_w, uint32_t y, std::string_view text, uint8_t scale,
    uint16_t fg_rgb565, uint16_t bg_rgb565
);
static bool run_imu_touch_dashboard();
static bool fill_display_panel_rect_solid_color(
    uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint16_t rgb565, std::string_view name
);
static bool demo_qmi8658_probe();
static esp_err_t qmi8658_read_reg(i2c_master_dev_handle_t handle, uint8_t reg, uint8_t &value);
static esp_err_t qmi8658_write_reg(i2c_master_dev_handle_t handle, uint8_t reg, uint8_t value);
static esp_err_t qmi8658_read_regs(i2c_master_dev_handle_t handle, uint8_t reg, uint8_t *data, size_t data_size);
static int16_t qmi8658_parse_le_i16(const uint8_t *data);
static Qmi8658Handle qmi8658_acquire();
static esp_err_t qmi8658_configure(i2c_master_dev_handle_t handle);
static esp_err_t qmi8658_read_sample(
    i2c_master_dev_handle_t handle, float &accel_x_mg, float &accel_y_mg, float &accel_z_mg,
    float &gyro_x_dps, float &gyro_y_dps, float &gyro_z_dps, float &temp_c
);
static std::span<const uint8_t> get_audio_pcm_payload();

static bool demo_capabilities(DeviceHelper::Capabilities &capabilities);
static bool demo_board_info(const DeviceHelper::Capabilities &capabilities);
static bool demo_display_controls(const DeviceHelper::Capabilities &capabilities);
static bool demo_audio_controls(const DeviceHelper::Capabilities &capabilities);
static bool demo_storage_query(const DeviceHelper::Capabilities &capabilities);
static bool demo_power_battery(const DeviceHelper::Capabilities &capabilities);
static bool demo_reset_data(const DeviceHelper::Capabilities &capabilities);

extern "C" void app_main(void)
{
    BROOKESIA_LOGI("\n\n=== Device Service Example ===\n");

    // Initialize all devices from HAL adaptor
    hal::init_all_devices();

    // Initialize ServiceManager
    auto &service_manager = service::ServiceManager::get_instance();
    BROOKESIA_CHECK_FALSE_EXIT(service_manager.start(), "Failed to start ServiceManager");
    // Use FunctionGuard for cleanup
    lib_utils::FunctionGuard shutdown_guard([&service_manager]() {
        BROOKESIA_LOGI("Shutting down ServiceManager...");
        service_manager.stop();
        hal::deinit_all_devices();
    });

    BROOKESIA_CHECK_FALSE_EXIT(DeviceHelper::is_available(), "Device service is not available");

    auto nvs_binding = service_manager.bind(NVSHelper::get_name().data());
    BROOKESIA_CHECK_FALSE_EXIT(nvs_binding.is_valid(), "Failed to bind NVS service");

    auto device_binding = service_manager.bind(DeviceHelper::get_name().data());
    BROOKESIA_CHECK_FALSE_EXIT(device_binding.is_valid(), "Failed to bind Device service");

    DeviceHelper::Capabilities capabilities{};
    BROOKESIA_CHECK_FALSE_EXIT(demo_capabilities(capabilities), "Failed to demo capabilities");
    BROOKESIA_CHECK_FALSE_EXIT(demo_board_info(capabilities), "Failed to demo board info");
    BROOKESIA_CHECK_FALSE_EXIT(demo_storage_query(capabilities), "Failed to demo storage query");
    demo_qmi8658_probe();

    if (has_capability(capabilities, hal::DisplayBacklightIface::NAME)) {
        DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetDisplayBacklightBrightness, 100.0);
        DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetDisplayBacklightOnOff, true);
    }
    if (has_capability(capabilities, hal::DisplayPanelIface::NAME)) {
        // Blocks forever: live IMU + touch dashboard. Must not return (returning would
        // trigger shutdown_guard and deinit the display/backlight).
        run_imu_touch_dashboard();
    } else {
        BROOKESIA_LOGW("Display panel is not available; keep running for inspection");
        while (true) {
            boost::this_thread::sleep_for(boost::chrono::seconds(10));
        }
    }
}

static bool get_capabilities(DeviceHelper::Capabilities &capabilities)
{
    auto result = DeviceHelper::call_function_sync<boost::json::object>(DeviceHelper::FunctionId::GetCapabilities);
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to get capabilities: %1%", result.error());

    auto parse_result = BROOKESIA_DESCRIBE_FROM_JSON(result.value(), capabilities);
    BROOKESIA_CHECK_FALSE_RETURN(parse_result, false, "Failed to parse capabilities");

    return true;
}

static bool get_board_info(DeviceHelper::BoardInfo &info)
{
    auto result = DeviceHelper::call_function_sync<boost::json::object>(DeviceHelper::FunctionId::GetBoardInfo);
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to get board info: %1%", result.error());

    auto parse_result = BROOKESIA_DESCRIBE_FROM_JSON(result.value(), info);
    BROOKESIA_CHECK_FALSE_RETURN(parse_result, false, "Failed to parse board info");

    return true;
}

static bool get_power_battery_info(DeviceHelper::PowerBatteryInfo &info)
{
    auto result = DeviceHelper::call_function_sync<boost::json::object>(DeviceHelper::FunctionId::GetPowerBatteryInfo);
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to get power battery info: %1%", result.error());

    auto parse_result = BROOKESIA_DESCRIBE_FROM_JSON(result.value(), info);
    BROOKESIA_CHECK_FALSE_RETURN(parse_result, false, "Failed to parse power battery info");

    return true;
}

static bool get_power_battery_state(DeviceHelper::PowerBatteryState &state)
{
    auto result = DeviceHelper::call_function_sync<boost::json::object>(DeviceHelper::FunctionId::GetPowerBatteryState);
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to get power battery state: %1%", result.error());

    auto parse_result = BROOKESIA_DESCRIBE_FROM_JSON(result.value(), state);
    BROOKESIA_CHECK_FALSE_RETURN(parse_result, false, "Failed to parse power battery state");

    return true;
}

static bool get_power_battery_charge_config(DeviceHelper::PowerBatteryChargeConfig &config)
{
    auto result = DeviceHelper::call_function_sync<boost::json::object>(
                      DeviceHelper::FunctionId::GetPowerBatteryChargeConfig
                  );
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to get power battery charge config: %1%", result.error());

    auto parse_result = BROOKESIA_DESCRIBE_FROM_JSON(result.value(), config);
    BROOKESIA_CHECK_FALSE_RETURN(parse_result, false, "Failed to parse power battery charge config");

    return true;
}

static const std::vector<std::string> *get_capability_instances(
    const DeviceHelper::Capabilities &capabilities, std::string_view interface_name
)
{
    auto it = capabilities.find(std::string(interface_name));
    if (it == capabilities.end()) {
        return nullptr;
    }

    return &it->second;
}

static bool has_capability(const DeviceHelper::Capabilities &capabilities, std::string_view interface_name)
{
    return get_capability_instances(capabilities, interface_name) != nullptr;
}

static void log_capability_status(
    const DeviceHelper::Capabilities &capabilities, std::string_view title, std::string_view interface_name
)
{
    const auto instances = get_capability_instances(capabilities, interface_name);
    if (instances == nullptr) {
        BROOKESIA_LOGI("[Not supported] %1% (%2%)", title, interface_name);
        return;
    }

    BROOKESIA_LOGI("[Supported] %1% (%2%): %3%", title, interface_name, BROOKESIA_DESCRIBE_TO_STR(*instances));
}

static bool fill_display_panel_color_bars()
{
    auto [panel_name, panel_iface] = hal::get_first_interface<hal::DisplayPanelIface>();
    BROOKESIA_CHECK_NULL_RETURN(panel_iface, false, "Failed to get display panel interface");

    const auto &info = panel_iface->get_info();
    BROOKESIA_CHECK_FALSE_RETURN(info.is_valid(), false, "Display panel info is invalid");

    const auto pixel_bits = info.get_pixel_bits();
    BROOKESIA_CHECK_FALSE_RETURN(pixel_bits > 0, false, "Unsupported display panel pixel format");
    BROOKESIA_CHECK_FALSE_RETURN((pixel_bits % 8) == 0, false, "Unsupported display panel pixel bits: %1%", pixel_bits);

    const auto bytes_per_pixel = static_cast<size_t>(pixel_bits / 8);
    const auto color_bar_count = static_cast<uint32_t>(bytes_per_pixel * 8);
    const auto color_bar_lines = info.v_res / color_bar_count;
    BROOKESIA_CHECK_FALSE_RETURN(color_bar_lines > 0, false, "Display panel vertical resolution is too small");

    auto write_pixel_bit = [bytes_per_pixel](uint8_t *pixel, uint8_t bit_index) {
        const uint32_t pixel_value = 1U << bit_index;
        for (size_t byte_index = 0; byte_index < bytes_per_pixel; ++byte_index) {
            pixel[byte_index] = static_cast<uint8_t>((pixel_value >> (byte_index * 8)) & 0xFF);
        }
    };

    const auto line_bytes = static_cast<size_t>(info.h_res) * bytes_per_pixel;
    std::vector<uint8_t> color_bar_line(line_bytes, 0);
    std::vector<uint8_t> color_bar_block(line_bytes * DISPLAY_COLOR_BAR_REFRESH_LINES, 0);

    for (uint32_t bit_index = 0; bit_index < color_bar_count; ++bit_index) {
        for (uint32_t x = 0; x < info.h_res; ++x) {
            write_pixel_bit(&color_bar_line[static_cast<size_t>(x) * bytes_per_pixel], static_cast<uint8_t>(bit_index));
        }

        const auto y_start = bit_index * color_bar_lines;
        const auto y_end = (bit_index + 1) * color_bar_lines;
        for (uint32_t y = y_start; y < y_end; y += DISPLAY_COLOR_BAR_REFRESH_LINES) {
            const auto refresh_lines = std::min(DISPLAY_COLOR_BAR_REFRESH_LINES, y_end - y);
            for (uint32_t line = 0; line < refresh_lines; ++line) {
                std::memcpy(
                    &color_bar_block[static_cast<size_t>(line) * line_bytes], color_bar_line.data(), line_bytes
                );
            }

            BROOKESIA_CHECK_FALSE_RETURN(
                panel_iface->draw_bitmap(0, y, info.h_res, y + refresh_lines, color_bar_block.data()), false,
                "Failed to draw color-bar block at bit=%1%, y=%2%, lines=%3%", bit_index, y, refresh_lines
            );
            boost::this_thread::sleep_for(boost::chrono::milliseconds(DISPLAY_COLOR_BAR_REFRESH_DELAY_MS));
        }
    }

    const auto color_bar_end_y = color_bar_count * color_bar_lines;
    if (color_bar_end_y < info.v_res) {
        std::fill(color_bar_line.begin(), color_bar_line.end(), 0xFF);
        for (uint32_t y = color_bar_end_y; y < info.v_res; y += DISPLAY_COLOR_BAR_REFRESH_LINES) {
            const auto refresh_lines = std::min(DISPLAY_COLOR_BAR_REFRESH_LINES, info.v_res - y);
            for (uint32_t line = 0; line < refresh_lines; ++line) {
                std::memcpy(
                    &color_bar_block[static_cast<size_t>(line) * line_bytes], color_bar_line.data(), line_bytes
                );
            }

            BROOKESIA_CHECK_FALSE_RETURN(
                panel_iface->draw_bitmap(0, y, info.h_res, y + refresh_lines, color_bar_block.data()), false,
                "Failed to draw color-bar remainder at y=%1%, lines=%2%", y, refresh_lines
            );
            boost::this_thread::sleep_for(boost::chrono::milliseconds(DISPLAY_COLOR_BAR_REFRESH_DELAY_MS));
        }
    }

    BROOKESIA_LOGI(
        "Filled display panel with %1% pixel-bit row color bars: %2%x%3%, format=%4%, color_bars=%5%, "
        "bar_lines=%6%, refresh_lines=%7%",
        pixel_bits, info.h_res, info.v_res, BROOKESIA_DESCRIBE_TO_STR(info.pixel_format),
        color_bar_count, color_bar_lines, DISPLAY_COLOR_BAR_REFRESH_LINES
    );

    return true;
}

// ---- Live bring-up dashboard ----
// Top half: QMI8658A accel/gyro/temp. Bottom half: battery, touch state, and mic level.
// The visible area is a circle inscribed in the 360x360 framebuffer. Titles and touch rows
// are centered; frequently changing IMU rows use a fixed safe x position to avoid flicker.
namespace {
constexpr uint32_t DASH_PANEL_W = 360;
constexpr uint32_t DASH_PANEL_H = 360;
// IMU data rows use a fixed left x (not centered) so the label column ("A X:"/"G X:") stays
// aligned across rows and the value column doesn't shift as digits change. This avoids the
// per-frame full-width background erase that centered rows need, which caused a visible
// top-to-bottom repaint flicker on the 6 always-changing IMU rows. x=80 keeps every row's
// widest value inside the circular visible area.
constexpr uint32_t DASH_IMU_DATA_X = 80;
constexpr uint16_t DASH_COLOR_BG = 0x0000;     // black
constexpr uint16_t DASH_COLOR_TITLE = 0xFFE0;  // yellow
constexpr uint16_t DASH_COLOR_ACCEL = 0x07E0;  // green
constexpr uint16_t DASH_COLOR_GYRO = 0x07FF;   // cyan
constexpr uint16_t DASH_COLOR_TEMP = 0xFFFF;   // white
constexpr uint16_t DASH_COLOR_VALUE = 0xFFFF;  // white
constexpr uint16_t DASH_COLOR_OK = 0x07E0;     // green (LIVE)
constexpr uint16_t DASH_COLOR_DIM = 0x8410;    // gray (NO TOUCH / no IMU)
constexpr uint16_t DASH_COLOR_MIC = 0xF800;    // red (mic level bar)

constexpr uint32_t IMU_TITLE_Y = 4;
constexpr uint32_t IMU_NOIMU_Y = 33;
constexpr uint32_t IMU_ROW_Y_BASE = 40;
constexpr uint32_t IMU_ROW_DY = 22;
constexpr uint8_t IMU_TITLE_SCALE = 3;
constexpr uint8_t IMU_ROW_SCALE = 2;

constexpr uint32_t BATTERY_ROW_Y = 178;
constexpr uint32_t TOUCH_VAL_Y_BASE = 210;
constexpr uint32_t TOUCH_VAL_DY = 28;
constexpr uint32_t TOUCH_STATE_Y = 296;
constexpr uint32_t MIC_BAR_Y = 322;
constexpr uint8_t BATTERY_ROW_SCALE = 2;
constexpr uint8_t TOUCH_VAL_SCALE = 3;
constexpr uint8_t TOUCH_STATE_SCALE = 2;
constexpr uint8_t MIC_BAR_SCALE = 2;
} // namespace

static void draw_dashboard_static_labels(
    hal::DisplayPanelIface *panel, bool imu_ok, bool recorder_ok, bool battery_ok
)
{
    draw_text_centered(panel, DASH_PANEL_W, IMU_TITLE_Y, "IMU", IMU_TITLE_SCALE, DASH_COLOR_TITLE, DASH_COLOR_BG);
    if (!imu_ok) {
        draw_text_centered(panel, DASH_PANEL_W, IMU_NOIMU_Y, "NO IMU", IMU_ROW_SCALE, DASH_COLOR_DIM, DASH_COLOR_BG);
    }
    draw_text_centered(
        panel, DASH_PANEL_W, BATTERY_ROW_Y, battery_ok ? "BAT: READING" : "NO BATTERY",
        BATTERY_ROW_SCALE, battery_ok ? DASH_COLOR_TITLE : DASH_COLOR_DIM, DASH_COLOR_BG
    );
    draw_text_centered(panel, DASH_PANEL_W, TOUCH_STATE_Y, "NO TOUCH", TOUCH_STATE_SCALE, DASH_COLOR_DIM, DASH_COLOR_BG);
    draw_text_centered(
        panel, DASH_PANEL_W, MIC_BAR_Y, recorder_ok ? "MIC" : "NO MIC", MIC_BAR_SCALE,
        DASH_COLOR_MIC, DASH_COLOR_BG
    );
}

// Redraw a centered line only when its formatted text changes. Because centered text shifts
// horizontally when the digit count changes, first paint a background bar across the row's
// full width to erase the previous (possibly differently-centered) glyphs, then draw the new
// text. Returns true if the line was repainted.
static bool draw_text_centered_if_changed(
    hal::DisplayPanelIface *panel, std::string &last, std::string_view next, uint32_t y, uint8_t scale,
    uint16_t fg, uint16_t bg
)
{
    if (next == last) {
        return false;
    }
    last.assign(next);
    const uint8_t eff_scale = (scale == 0) ? 1 : scale;
    const uint32_t char_h = 7 * eff_scale; // font is 5x7
    // Erase the full-width row band so leftover pixels from a previously-centered value clear.
    fill_display_panel_rect_solid_color(0, y, DASH_PANEL_W, y + char_h, bg, "dash row erase");
    draw_text_centered(panel, DASH_PANEL_W, y, last, eff_scale, fg, bg);
    return true;
}

// Redraw a fixed-left line only when its text changes. No full-width erase: draw_text prefills
// its own glyph block with bg, and since x is fixed the new block overlaps the old one, so old
// pixels are overwritten. Use this for rows that change every frame (IMU) to avoid flicker.
static bool draw_text_fixed_if_changed(
    hal::DisplayPanelIface *panel, std::string &last, std::string_view next, uint32_t x, uint32_t y,
    uint8_t scale, uint16_t fg, uint16_t bg
)
{
    if (next == last) {
        return false;
    }
    last.assign(next);
    draw_text(panel, x, y, last, scale, fg, bg);
    return true;
}

static bool run_imu_touch_dashboard()
{
    auto [panel_name, panel_iface] = hal::get_first_interface<hal::DisplayPanelIface>();
    BROOKESIA_CHECK_FALSE_RETURN(panel_iface != nullptr, false, "Display panel interface is not available");

    auto [touch_name, touch_iface] = hal::get_first_interface<hal::DisplayTouchIface>();
    auto [battery_name, battery_iface] = hal::get_first_interface<hal::PowerBatteryIface>();

    Qmi8658Handle qmi = qmi8658_acquire();
    bool imu_ok = false;
    if (qmi.valid) {
        const esp_err_t cfg_ret = qmi8658_configure(qmi.i2c_dev);
        if (cfg_ret != ESP_OK) {
            BROOKESIA_LOGW("Dashboard: failed to configure QMI8658A: %s", esp_err_to_name(cfg_ret));
        } else {
            imu_ok = true;
        }
    } else {
        BROOKESIA_LOGW("Dashboard: QMI8658A not acquired; IMU area will show NO IMU");
    }
    if (!touch_iface) {
        BROOKESIA_LOGW("Dashboard: touch interface not available; touch area stays NO TOUCH");
    }
    if (!battery_iface) {
        BROOKESIA_LOGW("Dashboard: battery interface not available; battery area stays NO BATTERY");
    }

    // Audio player: open once, reused for touch-triggered playback of /littlefs/audio.pcm.
    auto [player_name, player_iface] = hal::get_first_interface<hal::AudioCodecPlayerIface>();
    std::span<const uint8_t> pcm_payload;
    if (player_iface != nullptr) {
        hal::AudioCodecPlayerIface::Config player_config{
            .bits = AUDIO_PCM_BITS,
            .channels = AUDIO_PCM_CHANNELS,
            .sample_rate = AUDIO_PCM_SAMPLE_RATE,
        };
        if (player_iface->open(player_config)) {
            DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetAudioPlayerVolume, 60.0);
            pcm_payload = get_audio_pcm_payload();
            BROOKESIA_LOGI(
                "Dashboard: audio player ready (%1% bytes PCM); touch the bottom half to play",
                pcm_payload.size()
            );
        } else {
            BROOKESIA_LOGW("Dashboard: failed to open audio player; touch playback disabled");
            player_iface = nullptr;
        }
    } else {
        BROOKESIA_LOGW("Dashboard: audio player interface not available; touch playback disabled");
    }
    auto audio_playing = std::make_shared<std::atomic_bool>(false);

    // Audio recorder (ES8311 ADC): open once, read mic samples each loop to show a level bar.
    auto [recorder_name, recorder_iface] = hal::get_first_interface<hal::AudioCodecRecorderIface>();
    bool recorder_ok = false;
    if (recorder_iface != nullptr) {
        recorder_ok = recorder_iface->open();
        if (recorder_ok) {
            recorder_iface->set_general_gain(30.0f);
            BROOKESIA_LOGI(
                "Dashboard: recorder ready (%1%ch %2%bit %3%Hz)", recorder_iface->get_info().channels,
                recorder_iface->get_info().bits, recorder_iface->get_info().sample_rate
            );
        } else {
            BROOKESIA_LOGW("Dashboard: failed to open recorder; mic level disabled");
        }
    } else {
        BROOKESIA_LOGW("Dashboard: recorder interface not available; mic level disabled");
    }
    constexpr size_t MIC_SAMPLE_BYTES = 512; // 256 x int16 samples per read
    std::vector<uint8_t> mic_buf(MIC_SAMPLE_BYTES, 0);
    std::string last_mic;

    // Clear screen and draw static labels once.
    fill_display_panel_rect_solid_color(0, 0, 360, 360, DASH_COLOR_BG, "dashboard background");
    draw_dashboard_static_labels(panel_iface.get(), imu_ok, recorder_ok, battery_iface != nullptr);

    std::string last_ax, last_ay, last_az, last_gx, last_gy, last_gz_temp;
    std::string last_battery = battery_iface ? "BAT: READING" : "NO BATTERY";
    std::string last_tx, last_ty, last_tp, last_tstate = "NO TOUCH";
    bool was_pressed = false;
    uint32_t dashboard_iteration = 0;

    while (true) {
        if ((battery_iface != nullptr) && ((dashboard_iteration % 30) == 0)) {
            hal::PowerBatteryIface::State battery_state{};
            if (battery_iface->get_state(battery_state)) {
                char line[32] = {};
                if (battery_state.voltage_mv && battery_state.percentage) {
                    std::snprintf(
                        line, sizeof(line), "BAT:%lumV %u%%",
                        static_cast<unsigned long>(*battery_state.voltage_mv),
                        static_cast<unsigned>(*battery_state.percentage)
                    );
                } else {
                    std::snprintf(line, sizeof(line), "BAT: NO DATA");
                }
                draw_text_centered_if_changed(
                    panel_iface.get(), last_battery, line, BATTERY_ROW_Y, BATTERY_ROW_SCALE,
                    DASH_COLOR_TITLE, DASH_COLOR_BG
                );
                BROOKESIA_LOGI("Battery state: %1%", battery_state);
            } else {
                BROOKESIA_LOGW("Dashboard: failed to read battery state");
            }
        }

        if (imu_ok) {
            float ax = 0, ay = 0, az = 0, gx = 0, gy = 0, gz = 0, tc = 0;
            if (qmi8658_read_sample(qmi.i2c_dev, ax, ay, az, gx, gy, gz, tc) == ESP_OK) {
                char line[32] = {};
                std::snprintf(line, sizeof(line), "A X:%+6.0fmg", static_cast<double>(ax));
                bool changed = draw_text_fixed_if_changed(
                    panel_iface.get(), last_ax, line, DASH_IMU_DATA_X, IMU_ROW_Y_BASE + 0 * IMU_ROW_DY, IMU_ROW_SCALE,
                    DASH_COLOR_ACCEL, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "A Y:%+6.0fmg", static_cast<double>(ay));
                changed |= draw_text_fixed_if_changed(
                    panel_iface.get(), last_ay, line, DASH_IMU_DATA_X, IMU_ROW_Y_BASE + 1 * IMU_ROW_DY, IMU_ROW_SCALE,
                    DASH_COLOR_ACCEL, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "A Z:%+6.0fmg", static_cast<double>(az));
                changed |= draw_text_fixed_if_changed(
                    panel_iface.get(), last_az, line, DASH_IMU_DATA_X, IMU_ROW_Y_BASE + 2 * IMU_ROW_DY, IMU_ROW_SCALE,
                    DASH_COLOR_ACCEL, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "G X:%+6.1fdps", static_cast<double>(gx));
                changed |= draw_text_fixed_if_changed(
                    panel_iface.get(), last_gx, line, DASH_IMU_DATA_X, IMU_ROW_Y_BASE + 3 * IMU_ROW_DY, IMU_ROW_SCALE,
                    DASH_COLOR_GYRO, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "G Y:%+6.1fdps", static_cast<double>(gy));
                changed |= draw_text_fixed_if_changed(
                    panel_iface.get(), last_gy, line, DASH_IMU_DATA_X, IMU_ROW_Y_BASE + 4 * IMU_ROW_DY, IMU_ROW_SCALE,
                    DASH_COLOR_GYRO, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "G Z:%+5.1f T:%4.1fC", static_cast<double>(gz), static_cast<double>(tc));
                changed |= draw_text_fixed_if_changed(
                    panel_iface.get(), last_gz_temp, line, DASH_IMU_DATA_X, IMU_ROW_Y_BASE + 5 * IMU_ROW_DY, IMU_ROW_SCALE,
                    DASH_COLOR_GYRO, DASH_COLOR_BG
                );
                if (changed) {
                    BROOKESIA_LOGI(
                        "IMU ax=%+.0f ay=%+.0f az=%+.0f mg | gx=%+.1f gy=%+.1f gz=%+.1f dps | T=%.1fC",
                        static_cast<double>(ax), static_cast<double>(ay), static_cast<double>(az),
                        static_cast<double>(gx), static_cast<double>(gy), static_cast<double>(gz), static_cast<double>(tc)
                    );
                }
            }
        }

        if (touch_iface != nullptr) {
            std::vector<hal::DisplayTouchIface::Point> points;
            const bool touched = touch_iface->read_points(points) && !points.empty();
            bool play_touch = false;
            if (touched) {
                const auto &p = points.front();
                play_touch = p.y >= static_cast<int>(DASH_PANEL_H / 2);
                char line[32] = {};
                std::snprintf(line, sizeof(line), "X:%3d", p.x);
                draw_text_centered_if_changed(
                    panel_iface.get(), last_tx, line, TOUCH_VAL_Y_BASE + 0 * TOUCH_VAL_DY, TOUCH_VAL_SCALE,
                    DASH_COLOR_VALUE, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "Y:%3d", p.y);
                draw_text_centered_if_changed(
                    panel_iface.get(), last_ty, line, TOUCH_VAL_Y_BASE + 1 * TOUCH_VAL_DY, TOUCH_VAL_SCALE,
                    DASH_COLOR_VALUE, DASH_COLOR_BG
                );
                std::snprintf(line, sizeof(line), "P:%3d", p.pressure);
                draw_text_centered_if_changed(
                    panel_iface.get(), last_tp, line, TOUCH_VAL_Y_BASE + 2 * TOUCH_VAL_DY, TOUCH_VAL_SCALE,
                    DASH_COLOR_VALUE, DASH_COLOR_BG
                );
                draw_text_centered_if_changed(
                    panel_iface.get(), last_tstate, "LIVE", TOUCH_STATE_Y, TOUCH_STATE_SCALE, DASH_COLOR_OK,
                    DASH_COLOR_BG
                );
            } else if (last_tstate != "NO TOUCH") {
                draw_text_centered_if_changed(
                    panel_iface.get(), last_tstate, "NO TOUCH", TOUCH_STATE_Y, TOUCH_STATE_SCALE,
                    DASH_COLOR_DIM, DASH_COLOR_BG
                );
            }

            // Falling edge (released -> pressed) on the bottom half triggers a one-shot playback
            // on a background thread so the dashboard refresh keeps running.
            if (play_touch && !was_pressed && (player_iface != nullptr) && !pcm_payload.empty() &&
                    !audio_playing->exchange(true)) {
                BROOKESIA_LOGI("Dashboard: touch-triggered audio playback start");
                boost::thread([player_iface, pcm_payload, audio_playing]() {
                    if (!player_iface->write_data(pcm_payload.data(), pcm_payload.size())) {
                        BROOKESIA_LOGW("Dashboard: audio write_data failed");
                    }
                    audio_playing->store(false);
                }).detach();
            }
            was_pressed = touched;
        }

        // Mic level bar: read a chunk of ES8311 ADC samples, compute peak amplitude, render as
        // MIC:[####......] (10 segments). Speak/blow into the mic to see it move.
        if (recorder_ok && (recorder_iface != nullptr)) {
            if (recorder_iface->read_data(mic_buf.data(), mic_buf.size())) {
                int32_t peak = 0;
                for (size_t i = 0; i + 1 < mic_buf.size(); i += 2) {
                    const int16_t s = static_cast<int16_t>((uint16_t)mic_buf[i] | ((uint16_t)mic_buf[i + 1] << 8));
                    const int32_t a = (s < 0) ? -static_cast<int32_t>(s) : static_cast<int32_t>(s);
                    if (a > peak) {
                        peak = a;
                    }
                }
                // Map int16 peak (0..32767) to 0..10 segments (log-ish so quiet rooms aren't empty).
                int segs = 0;
                if (peak > 200) {
                    segs = 1 + static_cast<int>(static_cast<float>(peak) / 32767.0f * 9.0f);
                    if (segs > 10) {
                        segs = 10;
                    }
                }
                std::string bar = "MIC:[";
                for (int i = 0; i < 10; ++i) {
                    bar += (i < segs) ? '#' : '.';
                }
                bar += "]";
                if (bar != last_mic) {
                    last_mic = bar;
                    // Fixed-width string, self-erasing, centered via the centered helper (no flicker
                    // since width is constant).
                    fill_display_panel_rect_solid_color(
                        0, MIC_BAR_Y, DASH_PANEL_W, MIC_BAR_Y + 7 * MIC_BAR_SCALE, DASH_COLOR_BG, "mic erase"
                    );
                    draw_text_centered(panel_iface.get(), DASH_PANEL_W, MIC_BAR_Y, last_mic, MIC_BAR_SCALE, DASH_COLOR_MIC, DASH_COLOR_BG);
                }
            }
        }

        boost::this_thread::sleep_for(boost::chrono::milliseconds(150));
        ++dashboard_iteration;
    }
}

static bool demo_qmi8658_probe()
{
    BROOKESIA_LOGI("\n\n--- Demo: QMI8658A Probe ---\n");

    i2c_master_bus_handle_t i2c_bus = nullptr;
    esp_err_t ret = esp_board_periph_get_handle(FORYUN_I2C_PERIPH_NAME, reinterpret_cast<void **>(&i2c_bus));
    if (ret != ESP_OK) {
        BROOKESIA_LOGW(
            "Failed to get I2C peripheral '%1%' before init: %2%; trying to initialize it",
            FORYUN_I2C_PERIPH_NAME, esp_err_to_name(ret)
        );
        ret = esp_board_periph_init(FORYUN_I2C_PERIPH_NAME);
        if (ret == ESP_OK) {
            ret = esp_board_periph_get_handle(FORYUN_I2C_PERIPH_NAME, reinterpret_cast<void **>(&i2c_bus));
        }
    }
    if ((ret != ESP_OK) || (i2c_bus == nullptr)) {
        BROOKESIA_LOGE("Failed to get I2C peripheral '%1%': %2%", FORYUN_I2C_PERIPH_NAME, esp_err_to_name(ret));
        return true;
    }

    std::vector<uint8_t> found_addrs;
    for (uint16_t addr = 0x08; addr <= 0x77; ++addr) {
        ret = i2c_master_probe(i2c_bus, addr, FORYUN_I2C_PROBE_TIMEOUT_MS);
        if (ret == ESP_OK) {
            found_addrs.push_back(static_cast<uint8_t>(addr));
        }
    }

    std::string found_str;
    for (const auto addr: found_addrs) {
        char item[8] = {};
        std::snprintf(item, sizeof(item), "%s0x%02X", found_str.empty() ? "" : ",", addr);
        found_str += item;
    }
    BROOKESIA_LOGI("I2C scan on %1% found %2% device(s): %3%", FORYUN_I2C_PERIPH_NAME, found_addrs.size(), found_str);

    bool qmi_found = false;
    for (const uint8_t addr: {static_cast<uint8_t>(0x6A), static_cast<uint8_t>(0x6B)}) {
        ret = i2c_master_probe(i2c_bus, addr, FORYUN_I2C_PROBE_TIMEOUT_MS);
        if (ret != ESP_OK) {
            BROOKESIA_LOGI("QMI8658A candidate address 0x%02X probe: %s", addr, esp_err_to_name(ret));
            continue;
        }

        i2c_device_config_t qmi_config = {};
        qmi_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        qmi_config.device_address = addr;
        qmi_config.scl_speed_hz = FORYUN_QMI8658_I2C_FREQ_HZ;

        i2c_master_dev_handle_t qmi_handle = nullptr;
        ret = i2c_master_bus_add_device(i2c_bus, &qmi_config, &qmi_handle);
        if (ret != ESP_OK) {
            BROOKESIA_LOGW("Failed to add QMI8658A I2C device at 0x%02X: %s", addr, esp_err_to_name(ret));
            continue;
        }

        uint8_t who_am_i = 0;
        uint8_t revision = 0;
        const esp_err_t who_ret = qmi8658_read_reg(qmi_handle, QMI8658_REG_WHO_AM_I, who_am_i);
        const esp_err_t rev_ret = qmi8658_read_reg(qmi_handle, QMI8658_REG_REVISION, revision);
        BROOKESIA_LOGI(
            "QMI8658A candidate 0x%02X: WHO_AM_I ret=%s value=0x%02X, REVISION ret=%s value=0x%02X",
            addr, esp_err_to_name(who_ret), who_am_i, esp_err_to_name(rev_ret), revision
        );
        if ((who_ret == ESP_OK) && (who_am_i == QMI8658_WHO_AM_I_VALUE)) {
            const esp_err_t cfg_ret = qmi8658_configure(qmi_handle);
            if (cfg_ret != ESP_OK) {
                BROOKESIA_LOGW("Failed to configure QMI8658A: %s", esp_err_to_name(cfg_ret));
            } else {
                float ax = 0, ay = 0, az = 0, gx = 0, gy = 0, gz = 0, tc = 0;
                const esp_err_t sample_ret = qmi8658_read_sample(qmi_handle, ax, ay, az, gx, gy, gz, tc);
                if (sample_ret == ESP_OK) {
                    BROOKESIA_LOGI(
                        "QMI8658A probe sample: accel_mg=(%.2f, %.2f, %.2f), gyro_dps=(%.2f, %.2f, %.2f), temp_c=%.2f",
                        ax, ay, az, gx, gy, gz, tc
                    );
                } else {
                    BROOKESIA_LOGW("Failed to read QMI8658A sample: %s", esp_err_to_name(sample_ret));
                }
            }
        }
        i2c_master_bus_rm_device(qmi_handle);
        qmi_found = qmi_found || ((who_ret == ESP_OK) && (who_am_i == QMI8658_WHO_AM_I_VALUE));
    }

    if (!qmi_found) {
        BROOKESIA_LOGW("QMI8658A was not readable at 0x6A/0x6B; keep LCD/touch test running for inspection");
    }
    BROOKESIA_LOGI("\n\n--- Demo: QMI8658A Probe Completed ---\n");

    return true;
}

static esp_err_t qmi8658_read_reg(i2c_master_dev_handle_t handle, uint8_t reg, uint8_t &value)
{
    return i2c_master_transmit_receive(handle, &reg, sizeof(reg), &value, sizeof(value), 1000);
}

static esp_err_t qmi8658_write_reg(i2c_master_dev_handle_t handle, uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return i2c_master_transmit(handle, data, sizeof(data), 1000);
}

static esp_err_t qmi8658_read_regs(i2c_master_dev_handle_t handle, uint8_t reg, uint8_t *data, size_t data_size)
{
    return i2c_master_transmit_receive(handle, &reg, sizeof(reg), data, data_size, 1000);
}

static Qmi8658Handle qmi8658_acquire()
{
    Qmi8658Handle result{};

    i2c_master_bus_handle_t i2c_bus = nullptr;
    esp_err_t ret = esp_board_periph_get_handle(FORYUN_I2C_PERIPH_NAME, reinterpret_cast<void **>(&i2c_bus));
    if (ret != ESP_OK) {
        ret = esp_board_periph_init(FORYUN_I2C_PERIPH_NAME);
        if (ret == ESP_OK) {
            ret = esp_board_periph_get_handle(FORYUN_I2C_PERIPH_NAME, reinterpret_cast<void **>(&i2c_bus));
        }
    }
    if ((ret != ESP_OK) || (i2c_bus == nullptr)) {
        BROOKESIA_LOGE("Failed to get I2C peripheral '%1%': %2%", FORYUN_I2C_PERIPH_NAME, esp_err_to_name(ret));
        return result;
    }

    for (const uint8_t addr: {static_cast<uint8_t>(0x6A), static_cast<uint8_t>(0x6B)}) {
        ret = i2c_master_probe(i2c_bus, addr, FORYUN_I2C_PROBE_TIMEOUT_MS);
        if (ret != ESP_OK) {
            continue;
        }

        i2c_device_config_t qmi_config = {};
        qmi_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
        qmi_config.device_address = addr;
        qmi_config.scl_speed_hz = FORYUN_QMI8658_I2C_FREQ_HZ;

        i2c_master_dev_handle_t qmi_handle = nullptr;
        ret = i2c_master_bus_add_device(i2c_bus, &qmi_config, &qmi_handle);
        if (ret != ESP_OK) {
            BROOKESIA_LOGW("Failed to add QMI8658A I2C device at 0x%02X: %s", addr, esp_err_to_name(ret));
            continue;
        }

        uint8_t who_am_i = 0;
        const esp_err_t who_ret = qmi8658_read_reg(qmi_handle, QMI8658_REG_WHO_AM_I, who_am_i);
        if ((who_ret == ESP_OK) && (who_am_i == QMI8658_WHO_AM_I_VALUE)) {
            result.i2c_dev = qmi_handle;
            result.valid = true;
            return result;
        }
        i2c_master_bus_rm_device(qmi_handle);
    }

    return result;
}

static esp_err_t qmi8658_configure(i2c_master_dev_handle_t handle)
{
    // CTRL1=0x40: ADDR_AI=1 (burst read auto-increment), BE=0 (little-endian read, L first).
    //   parse_le_i16() reads raw[0]=L, raw[1]=H, so BE must stay 0 for correct accel/gyro/temp.
    // CTRL2=0x23: aFS=010 -> +-8g (4096 LSB/g, matches ACCEL_8G_LSB_DIV), aODR=0011 -> 1000Hz.
    // CTRL3=0x53: gFS=101 -> +-512dps (64 LSB/dps, matches GYRO_512DPS_LSB_DIV), gODR=0011 -> ~896.8Hz (6DOF).
    esp_err_t ret = qmi8658_write_reg(handle, QMI8658_REG_CTRL1, 0x40);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = qmi8658_write_reg(handle, QMI8658_REG_CTRL2, 0x23);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = qmi8658_write_reg(handle, QMI8658_REG_CTRL3, 0x53);
    if (ret != ESP_OK) {
        return ret;
    }
    ret = qmi8658_write_reg(handle, QMI8658_REG_CTRL7, 0x03);
    if (ret != ESP_OK) {
        return ret;
    }

    boost::this_thread::sleep_for(boost::chrono::milliseconds(50));
    return ESP_OK;
}

static esp_err_t qmi8658_read_sample(
    i2c_master_dev_handle_t handle, float &accel_x_mg, float &accel_y_mg, float &accel_z_mg,
    float &gyro_x_dps, float &gyro_y_dps, float &gyro_z_dps, float &temp_c
)
{
    uint8_t temp_raw[2] = {};
    uint8_t motion_raw[12] = {};
    esp_err_t ret = qmi8658_read_regs(handle, QMI8658_REG_TEMP_L, temp_raw, sizeof(temp_raw));
    if (ret != ESP_OK) {
        return ret;
    }
    ret = qmi8658_read_regs(handle, QMI8658_REG_AX_L, motion_raw, sizeof(motion_raw));
    if (ret != ESP_OK) {
        return ret;
    }

    temp_c = static_cast<float>(qmi8658_parse_le_i16(temp_raw)) / QMI8658_TEMP_LSB_DIV;
    accel_x_mg = static_cast<float>(qmi8658_parse_le_i16(&motion_raw[0])) * 1000.0f / QMI8658_ACCEL_8G_LSB_DIV;
    accel_y_mg = static_cast<float>(qmi8658_parse_le_i16(&motion_raw[2])) * 1000.0f / QMI8658_ACCEL_8G_LSB_DIV;
    accel_z_mg = static_cast<float>(qmi8658_parse_le_i16(&motion_raw[4])) * 1000.0f / QMI8658_ACCEL_8G_LSB_DIV;
    gyro_x_dps = static_cast<float>(qmi8658_parse_le_i16(&motion_raw[6])) / QMI8658_GYRO_512DPS_LSB_DIV;
    gyro_y_dps = static_cast<float>(qmi8658_parse_le_i16(&motion_raw[8])) / QMI8658_GYRO_512DPS_LSB_DIV;
    gyro_z_dps = static_cast<float>(qmi8658_parse_le_i16(&motion_raw[10])) / QMI8658_GYRO_512DPS_LSB_DIV;

    return ESP_OK;
}

static int16_t qmi8658_parse_le_i16(const uint8_t *data)
{
    return static_cast<int16_t>((static_cast<uint16_t>(data[1]) << 8) | data[0]);
}

// ---- minimal 5x7 bitmap font (public domain, column-major) ----
// kFont5x7[c - 0x20][col] : 5 columns per glyph, bit0 = top pixel of a 7-row column.
// Covers ASCII 0x20..0x7F. Glyphs outside the table render as a space-like blank.
static constexpr uint8_t kFont5x7Width = 5;
static constexpr uint8_t kFont5x7Height = 7;
static constexpr uint8_t kFont5x7First = 0x20;
static constexpr uint8_t kFont5x7Last = 0x7F;
static const uint8_t kFont5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // ')'
    {0x08, 0x2A, 0x1C, 0x2A, 0x08}, // '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ';'
    {0x00, 0x08, 0x14, 0x22, 0x41}, // '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // '='
    {0x41, 0x22, 0x14, 0x08, 0x00}, // '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 'E'
    {0x7F, 0x09, 0x09, 0x01, 0x01}, // 'F'
    {0x3E, 0x41, 0x41, 0x51, 0x32}, // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 'L'
    {0x7F, 0x02, 0x04, 0x02, 0x7F}, // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 'V'
    {0x7F, 0x20, 0x18, 0x20, 0x7F}, // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 'X'
    {0x03, 0x04, 0x78, 0x04, 0x03}, // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 'Z'
    {0x00, 0x00, 0x7F, 0x41, 0x41}, // '['
    {0x02, 0x04, 0x08, 0x10, 0x20}, // '\'
    {0x41, 0x41, 0x7F, 0x00, 0x00}, // ']'
    {0x04, 0x02, 0x01, 0x02, 0x04}, // '^'
    {0x40, 0x40, 0x40, 0x40, 0x40}, // '_'
    {0x00, 0x01, 0x02, 0x04, 0x00}, // '`'
    {0x20, 0x54, 0x54, 0x54, 0x78}, // 'a'
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // 'b'
    {0x38, 0x44, 0x44, 0x44, 0x20}, // 'c'
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // 'd'
    {0x38, 0x54, 0x54, 0x54, 0x18}, // 'e'
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // 'f'
    {0x08, 0x14, 0x54, 0x54, 0x3C}, // 'g'
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // 'h'
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // 'i'
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // 'j'
    {0x00, 0x7F, 0x10, 0x28, 0x44}, // 'k'
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // 'l'
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // 'm'
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // 'n'
    {0x38, 0x44, 0x44, 0x44, 0x38}, // 'o'
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // 'p'
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // 'q'
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // 'r'
    {0x48, 0x54, 0x54, 0x54, 0x20}, // 's'
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // 't'
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // 'u'
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // 'v'
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // 'w'
    {0x44, 0x28, 0x10, 0x28, 0x44}, // 'x'
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // 'y'
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // 'z'
    {0x00, 0x08, 0x36, 0x41, 0x00}, // '{'
    {0x00, 0x00, 0x7F, 0x00, 0x00}, // '|'
    {0x00, 0x41, 0x36, 0x08, 0x00}, // '}'
    {0x02, 0x01, 0x02, 0x04, 0x02}, // '~'
};

static inline void put_pixel_be(uint8_t *p, uint16_t rgb565)
{
    // Panel expects big-endian RGB565 (high byte first), matching fill_display_panel_rect_solid_color.
    p[0] = static_cast<uint8_t>((rgb565 >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(rgb565 & 0xFF);
}

// Draw `text` at (x, y) with each glyph scaled by `scale` (pixel replication). The glyph block
// is pre-filled with `bg` so re-drawing a line self-erases the previous value (no flicker).
// Returns false if the panel is unavailable.
static bool draw_text(
    hal::DisplayPanelIface *panel, uint32_t x, uint32_t y, std::string_view text, uint8_t scale,
    uint16_t fg_rgb565, uint16_t bg_rgb565
)
{
    BROOKESIA_CHECK_FALSE_RETURN(panel != nullptr, false, "Display panel interface is not available");
    if (scale == 0) {
        scale = 1;
    }
    const uint32_t char_w = kFont5x7Width * scale;
    const uint32_t char_h = kFont5x7Height * scale;
    const uint32_t gap = scale;
    const uint32_t total_w = text.empty() ? 0 : (text.size() * char_w + (text.size() - 1) * gap);
    if (total_w == 0) {
        return true;
    }

    std::vector<uint8_t> buf(total_w * char_h * 2);
    for (uint32_t py = 0; py < char_h; ++py) {
        for (uint32_t px = 0; px < total_w; ++px) {
            put_pixel_be(&buf[(py * total_w + px) * 2], bg_rgb565);
        }
    }

    for (size_t i = 0; i < text.size(); ++i) {
        const uint8_t ch = static_cast<uint8_t>(text[i]);
        const uint8_t *glyph = nullptr;
        if (ch >= kFont5x7First && ch <= kFont5x7Last) {
            glyph = kFont5x7[ch - kFont5x7First];
        } else {
            glyph = kFont5x7[0]; // blank for unsupported chars
        }
        const uint32_t glyph_x = i * (char_w + gap);
        for (uint8_t col = 0; col < kFont5x7Width; ++col) {
            const uint8_t bits = glyph[col];
            for (uint8_t row = 0; row < kFont5x7Height; ++row) {
                if (bits & (1u << row)) {
                    const uint32_t bx = glyph_x + col * scale;
                    const uint32_t by = row * scale;
                    for (uint32_t sy = 0; sy < scale; ++sy) {
                        for (uint32_t sx = 0; sx < scale; ++sx) {
                            put_pixel_be(&buf[((by + sy) * total_w + (bx + sx)) * 2], fg_rgb565);
                        }
                    }
                }
            }
        }
    }

    return panel->draw_bitmap(x, y, x + total_w, y + char_h, buf.data());
}

// Horizontally center `text` within a panel of `panel_w` pixels, at row top `y`. Needed for the
// round display so wide/top/bottom rows are not clipped by the circular bezel.
static bool draw_text_centered(
    hal::DisplayPanelIface *panel, uint32_t panel_w, uint32_t y, std::string_view text, uint8_t scale,
    uint16_t fg_rgb565, uint16_t bg_rgb565
)
{
    const uint8_t eff_scale = (scale == 0) ? 1 : scale;
    const uint32_t char_w = kFont5x7Width * eff_scale;
    const uint32_t gap = eff_scale;
    const uint32_t total_w = text.empty() ? 0 : (text.size() * char_w + (text.size() - 1) * gap);
    const uint32_t x = total_w >= panel_w ? 0 : ((panel_w - total_w) / 2);
    return draw_text(panel, x, y, text, eff_scale, fg_rgb565, bg_rgb565);
}

static bool fill_display_panel_rect_solid_color(
    uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint16_t rgb565, std::string_view name
)
{
    auto [panel_name, panel_iface] = hal::get_first_interface<hal::DisplayPanelIface>();
    BROOKESIA_CHECK_FALSE_RETURN(panel_iface != nullptr, false, "Display panel interface is not available");

    const auto &info = panel_iface->get_info();
    BROOKESIA_CHECK_FALSE_RETURN(
        info.pixel_format == hal::DisplayPanelIface::PixelFormat::RGB565, false,
        "Unsupported display pixel format for solid-color rect: %1%", BROOKESIA_DESCRIBE_TO_STR(info.pixel_format)
    );
    BROOKESIA_CHECK_FALSE_RETURN(
        (x1 < x2) && (y1 < y2) && (x2 <= info.h_res) && (y2 <= info.v_res), false,
        "Invalid solid-color rect: (%1%,%2%)-(%3%,%4%), panel=%5%x%6%",
        x1, y1, x2, y2, info.h_res, info.v_res
    );

    const auto rect_width = x2 - x1;
    const auto line_bytes = static_cast<size_t>(rect_width) * sizeof(uint16_t);
    std::vector<uint8_t> line(line_bytes, 0);
    for (uint32_t x = 0; x < rect_width; ++x) {
        line[static_cast<size_t>(x) * 2] = static_cast<uint8_t>((rgb565 >> 8) & 0xFF);
        line[static_cast<size_t>(x) * 2 + 1] = static_cast<uint8_t>(rgb565 & 0xFF);
    }

    std::vector<uint8_t> block(line_bytes * DISPLAY_COLOR_BAR_REFRESH_LINES, 0);
    for (uint32_t y = y1; y < y2; y += DISPLAY_COLOR_BAR_REFRESH_LINES) {
        const auto refresh_lines = std::min(DISPLAY_COLOR_BAR_REFRESH_LINES, y2 - y);
        for (uint32_t line_index = 0; line_index < refresh_lines; ++line_index) {
            std::memcpy(&block[static_cast<size_t>(line_index) * line_bytes], line.data(), line_bytes);
        }

        BROOKESIA_CHECK_FALSE_RETURN(
            panel_iface->draw_bitmap(x1, y, x2, y + refresh_lines, block.data()), false,
            "Failed to draw solid-color rect: color=%1%, y=%2%, lines=%3%", name, y, refresh_lines
        );
    }

    BROOKESIA_LOGI(
        "Filled display panel rect with solid color: %1% (rgb565=%2%), rect=(%3%,%4%)-(%5%,%6%)",
        name, rgb565, x1, y1, x2, y2
    );
    return true;
}

static std::span<const uint8_t> get_audio_pcm_payload()
{
    static std::vector<uint8_t> pcm_data;
    static bool is_loaded = false;

    if (!is_loaded) {
        auto *file = std::fopen(AUDIO_PCM_FILE_PATH, "rb");
        BROOKESIA_CHECK_NULL_RETURN(file, {}, "Failed to open audio PCM file: %1%", AUDIO_PCM_FILE_PATH);
        lib_utils::FunctionGuard close_file_guard([file]() {
            std::fclose(file);
        });

        BROOKESIA_CHECK_FALSE_RETURN(
            std::fseek(file, 0, SEEK_END) == 0, {}, "Failed to seek audio PCM file end: %1%", AUDIO_PCM_FILE_PATH
        );
        const auto file_size = std::ftell(file);
        BROOKESIA_CHECK_FALSE_RETURN(file_size > 0, {}, "Invalid audio PCM file size: %1%", file_size);
        BROOKESIA_CHECK_FALSE_RETURN(
            std::fseek(file, 0, SEEK_SET) == 0, {}, "Failed to seek audio PCM file start: %1%", AUDIO_PCM_FILE_PATH
        );

        pcm_data.resize(static_cast<size_t>(file_size));
        const auto expected_size = pcm_data.size();
        const auto read_size = std::fread(pcm_data.data(), 1, pcm_data.size(), file);
        if (read_size != expected_size) {
            pcm_data.clear();
            BROOKESIA_LOGE(
                "Failed to read audio PCM file completely: expected=%1%, actual=%2%", expected_size, read_size
            );
            return {};
        }

        is_loaded = true;
    }

    const auto *begin = pcm_data.data();
    const auto size = pcm_data.size();

    if ((size > WAV_HEADER_SIZE) && (std::memcmp(begin, "RIFF", 4) == 0) && (std::memcmp(begin + 8, "WAVE", 4) == 0)) {
        return std::span<const uint8_t>(begin + WAV_HEADER_SIZE, size - WAV_HEADER_SIZE);
    }

    return std::span<const uint8_t>(begin, size);
}

static bool demo_capabilities(DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Capabilities ---\n");

    BROOKESIA_CHECK_FALSE_RETURN(get_capabilities(capabilities), false, "Failed to get capabilities");

    BROOKESIA_LOGI("Raw HAL capabilities reported by the current board:");
    for (const auto &[interface_name, instance_names] : capabilities) {
        BROOKESIA_LOGI("Capability: %1% -> %2%", interface_name, BROOKESIA_DESCRIBE_TO_STR(instance_names));
    }

    BROOKESIA_LOGI("Device helper feature matrix:");
    log_capability_status(capabilities, "Board information query", hal::BoardInfoIface::NAME);
    log_capability_status(capabilities, "Display panel direct validation", hal::DisplayPanelIface::NAME);
    log_capability_status(capabilities, "Display backlight control", hal::DisplayBacklightIface::NAME);
    log_capability_status(capabilities, "Audio player control", hal::AudioCodecPlayerIface::NAME);
    log_capability_status(capabilities, "Storage file-system query", hal::StorageFsIface::NAME);
    log_capability_status(capabilities, "Power battery query/control", hal::PowerBatteryIface::NAME);

    BROOKESIA_LOGI("\n\n--- Demo: Capabilities Completed ---\n");

    return true;
}

static bool demo_board_info(const DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Board Info ---\n");

    if (!has_capability(capabilities, hal::BoardInfoIface::NAME)) {
        BROOKESIA_LOGW("Board info is not available on this board, skip");
        return true;
    }

    DeviceHelper::BoardInfo board_info{};
    BROOKESIA_CHECK_FALSE_RETURN(get_board_info(board_info), false, "Failed to get board info");
    BROOKESIA_LOGI("Board info: %1%", board_info);

    BROOKESIA_LOGI("\n\n--- Demo: Board Info Completed ---\n");

    return true;
}

static bool demo_display_controls(const DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Display Controls ---\n");

    if (!has_capability(capabilities, hal::DisplayBacklightIface::NAME)) {
        BROOKESIA_LOGW("Display backlight is not available, skip");
        return true;
    }

    auto get_brightness_result = DeviceHelper::call_function_sync<double>(
                                     DeviceHelper::FunctionId::GetDisplayBacklightBrightness
                                 );
    BROOKESIA_CHECK_FALSE_RETURN(
        get_brightness_result, false, "Failed to get display backlight brightness: %1%", get_brightness_result.error()
    );

    auto get_on_off_result = DeviceHelper::call_function_sync<bool>(
                                 DeviceHelper::FunctionId::GetDisplayBacklightOnOff
                             );
    BROOKESIA_CHECK_FALSE_RETURN(
        get_on_off_result, false, "Failed to get display backlight on/off: %1%", get_on_off_result.error()
    );

    const auto current_brightness = get_brightness_result.value();
    const auto next_brightness = (current_brightness < 100.0) ? (current_brightness + 1.0) : 99.0;

    BROOKESIA_LOGI("Current brightness: %1%", current_brightness);
    BROOKESIA_LOGI("Current backlight on: %1%", get_on_off_result.value());

    if (!get_on_off_result.value()) {
        auto ensure_on_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetDisplayBacklightOnOff, true);
        BROOKESIA_CHECK_FALSE_RETURN(
            ensure_on_result, false, "Failed to turn display backlight on before color-bar validation: %1%",
            ensure_on_result.error()
        );
        boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));
    }

    DisplayBrightnessEventMonitor brightness_event_monitor;
    BROOKESIA_CHECK_FALSE_RETURN(
        brightness_event_monitor.start(), false, "Failed to start display brightness event monitor"
    );
    DisplayOnOffEventMonitor on_off_event_monitor;
    BROOKESIA_CHECK_FALSE_RETURN(on_off_event_monitor.start(), false, "Failed to start display on/off event monitor");

    if (has_capability(capabilities, hal::DisplayPanelIface::NAME)) {
        BROOKESIA_CHECK_FALSE_RETURN(
            fill_display_panel_color_bars(), false, "Failed to fill display panel with color bars"
        );
    } else {
        BROOKESIA_LOGW("Display panel is not available, skip color-bar validation");
    }

    auto set_brightness_result = DeviceHelper::call_function_sync(
                                     DeviceHelper::FunctionId::SetDisplayBacklightBrightness, next_brightness
                                 );
    BROOKESIA_CHECK_FALSE_RETURN(
        set_brightness_result, false, "Failed to set display backlight brightness: %1%", set_brightness_result.error()
    );
    auto got_brightness_event = brightness_event_monitor.wait_for(std::vector<service::EventItem> {
        next_brightness
    }, DEVICE_WAIT_EVENT_TIMEOUT_MS);
    BROOKESIA_CHECK_FALSE_RETURN(got_brightness_event, false, "Failed to wait for brightness changed event");
    auto last_brightness_event = brightness_event_monitor.get_last<double>();
    if (last_brightness_event.has_value()) {
        BROOKESIA_LOGI("[Monitor] Brightness changed event: %1%", std::get<0>(last_brightness_event.value()));
    }

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));

    get_brightness_result = DeviceHelper::call_function_sync<double>(DeviceHelper::FunctionId::GetDisplayBacklightBrightness);
    BROOKESIA_CHECK_FALSE_RETURN(
        get_brightness_result, false, "Failed to re-get display backlight brightness: %1%", get_brightness_result.error()
    );
    BROOKESIA_LOGI("Updated brightness: %1%", get_brightness_result.value());

    auto set_off_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetDisplayBacklightOnOff, false);
    BROOKESIA_CHECK_FALSE_RETURN(
        set_off_result, false, "Failed to turn display backlight off: %1%", set_off_result.error()
    );
    auto got_off_event = on_off_event_monitor.wait_for(std::vector<service::EventItem> {
        false
    }, DEVICE_WAIT_EVENT_TIMEOUT_MS);
    BROOKESIA_CHECK_FALSE_RETURN(got_off_event, false, "Failed to wait for backlight off event");

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));

    auto set_on_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetDisplayBacklightOnOff, true);
    BROOKESIA_CHECK_FALSE_RETURN(
        set_on_result, false, "Failed to turn display backlight on: %1%", set_on_result.error()
    );
    auto got_on_event = on_off_event_monitor.wait_for(std::vector<service::EventItem> {
        true
    }, DEVICE_WAIT_EVENT_TIMEOUT_MS);
    BROOKESIA_CHECK_FALSE_RETURN(got_on_event, false, "Failed to wait for backlight on event");
    auto last_on_off_event = on_off_event_monitor.get_last<bool>();
    if (last_on_off_event.has_value()) {
        BROOKESIA_LOGI("[Monitor] Backlight on/off event: %1%", std::get<0>(last_on_off_event.value()));
    }

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));

    get_on_off_result = DeviceHelper::call_function_sync<bool>(DeviceHelper::FunctionId::GetDisplayBacklightOnOff);
    BROOKESIA_CHECK_FALSE_RETURN(
        get_on_off_result, false, "Failed to re-get display backlight on/off: %1%", get_on_off_result.error()
    );
    BROOKESIA_LOGI("Backlight on after restore: %1%", get_on_off_result.value());

    BROOKESIA_LOGI("\n\n--- Demo: Display Controls Completed ---\n");

    return true;
}

static bool demo_audio_controls(const DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Audio Controls ---\n");

    if (!has_capability(capabilities, hal::AudioCodecPlayerIface::NAME)) {
        BROOKESIA_LOGW("Audio player is not available, skip");
        return true;
    }

    auto [player_name, player_iface] = hal::get_first_interface<hal::AudioCodecPlayerIface>();
    BROOKESIA_CHECK_NULL_RETURN(player_iface, false, "Failed to get audio player interface");

    hal::AudioCodecPlayerIface::Config player_config{
        .bits = AUDIO_PCM_BITS,
        .channels = AUDIO_PCM_CHANNELS,
        .sample_rate = AUDIO_PCM_SAMPLE_RATE,
    };
    BROOKESIA_CHECK_FALSE_RETURN(player_iface->open(player_config), false, "Failed to open audio player");
    lib_utils::FunctionGuard close_player_guard([player_iface]() {
        player_iface->close();
    });

    auto get_volume_result = DeviceHelper::call_function_sync<double>(DeviceHelper::FunctionId::GetAudioPlayerVolume);
    BROOKESIA_CHECK_FALSE_RETURN(
        get_volume_result, false, "Failed to get audio player volume: %1%", get_volume_result.error()
    );

    auto get_mute_result = DeviceHelper::call_function_sync<bool>(DeviceHelper::FunctionId::GetAudioPlayerMute);
    BROOKESIA_CHECK_FALSE_RETURN(
        get_mute_result, false, "Failed to get audio player mute: %1%", get_mute_result.error()
    );

    const auto current_volume = get_volume_result.value();
    const auto next_volume = (current_volume < 100.0) ? (current_volume + 1.0) : 99.0;
    const auto pcm_payload = get_audio_pcm_payload();

    BROOKESIA_LOGI("Current volume: %1%", current_volume);
    BROOKESIA_LOGI("Current mute: %1%", get_mute_result.value());
    BROOKESIA_CHECK_FALSE_RETURN(!pcm_payload.empty(), false, "Embedded PCM payload is empty");

    AudioVolumeEventMonitor volume_event_monitor;
    BROOKESIA_CHECK_FALSE_RETURN(volume_event_monitor.start(), false, "Failed to start audio volume event monitor");
    AudioMuteEventMonitor mute_event_monitor;
    BROOKESIA_CHECK_FALSE_RETURN(mute_event_monitor.start(), false, "Failed to start audio mute event monitor");

    auto set_volume_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetAudioPlayerVolume, next_volume);
    BROOKESIA_CHECK_FALSE_RETURN(
        set_volume_result, false, "Failed to set audio player volume: %1%", set_volume_result.error()
    );
    auto got_volume_event = volume_event_monitor.wait_for(std::vector<service::EventItem> {
        next_volume
    }, DEVICE_WAIT_EVENT_TIMEOUT_MS);
    BROOKESIA_CHECK_FALSE_RETURN(got_volume_event, false, "Failed to wait for audio volume event");
    auto last_volume_event = volume_event_monitor.get_last<double>();
    if (last_volume_event.has_value()) {
        BROOKESIA_LOGI("[Monitor] Audio volume changed event: %1%", std::get<0>(last_volume_event.value()));
    }

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));
    BROOKESIA_CHECK_FALSE_RETURN(
        player_iface->write_data(pcm_payload.data(), pcm_payload.size()), false, "Failed to write PCM payload"
    );

    get_volume_result = DeviceHelper::call_function_sync<double>(DeviceHelper::FunctionId::GetAudioPlayerVolume);
    BROOKESIA_CHECK_FALSE_RETURN(
        get_volume_result, false, "Failed to re-get audio player volume: %1%", get_volume_result.error()
    );
    BROOKESIA_LOGI("Updated volume: %1%", get_volume_result.value());

    auto set_mute_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetAudioPlayerMute, true);
    BROOKESIA_CHECK_FALSE_RETURN(
        set_mute_result, false, "Failed to mute audio player: %1%", set_mute_result.error()
    );
    auto got_mute_event = mute_event_monitor.wait_for(std::vector<service::EventItem> {
        true
    }, DEVICE_WAIT_EVENT_TIMEOUT_MS);
    BROOKESIA_CHECK_FALSE_RETURN(got_mute_event, false, "Failed to wait for audio mute event");

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));
    BROOKESIA_CHECK_FALSE_RETURN(
        player_iface->write_data(pcm_payload.data(), pcm_payload.size()), false, "Failed to write muted PCM payload"
    );

    auto unset_mute_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::SetAudioPlayerMute, false);
    BROOKESIA_CHECK_FALSE_RETURN(
        unset_mute_result, false, "Failed to unmute audio player: %1%", unset_mute_result.error()
    );
    auto got_unmute_event = mute_event_monitor.wait_for(std::vector<service::EventItem> {
        false
    }, DEVICE_WAIT_EVENT_TIMEOUT_MS);
    BROOKESIA_CHECK_FALSE_RETURN(got_unmute_event, false, "Failed to wait for audio unmute event");
    auto last_mute_event = mute_event_monitor.get_last<bool>();
    if (last_mute_event.has_value()) {
        BROOKESIA_LOGI("[Monitor] Audio mute changed event: %1%", std::get<0>(last_mute_event.value()));
    }

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));
    BROOKESIA_CHECK_FALSE_RETURN(
        player_iface->write_data(pcm_payload.data(), pcm_payload.size()), false, "Failed to write restored PCM payload"
    );

    get_mute_result = DeviceHelper::call_function_sync<bool>(DeviceHelper::FunctionId::GetAudioPlayerMute);
    BROOKESIA_CHECK_FALSE_RETURN(
        get_mute_result, false, "Failed to re-get audio player mute: %1%", get_mute_result.error()
    );
    BROOKESIA_LOGI("Mute after restore: %1%", get_mute_result.value());

    BROOKESIA_LOGI("\n\n--- Demo: Audio Controls Completed ---\n");

    return true;
}

static bool demo_storage_query(const DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Storage Query ---\n");

    if (!has_capability(capabilities, hal::StorageFsIface::NAME)) {
        BROOKESIA_LOGW("Storage file-system is not available, skip");
        return true;
    }

    auto result = DeviceHelper::call_function_sync<boost::json::array>(DeviceHelper::FunctionId::GetStorageFileSystems);
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to get storage file systems: %1%", result.error());

    BROOKESIA_LOGI("Storage file systems: %1%", result);

    for (const auto &item : result.value()) {
        if (!item.is_object()) {
            BROOKESIA_LOGW("Invalid storage file-system info: %1%", item);
            continue;
        }

        const auto &info = item.as_object();
        auto mount_point_it = info.find("mount_point");
        if ((mount_point_it == info.end()) || !mount_point_it->value().is_string()) {
            BROOKESIA_LOGW("Missing storage mount point: %1%", item);
            continue;
        }
        std::string mount_point(mount_point_it->value().as_string().c_str());

        auto capacity_result = DeviceHelper::call_function_sync<boost::json::object>(
                                   DeviceHelper::FunctionId::GetStorageFileSystemCapacity,
                                   mount_point
                               );
        if (!capacity_result) {
            BROOKESIA_LOGW(
                "Failed to get storage capacity for %1%: %2%", mount_point, capacity_result.error()
            );
            continue;
        }

        BROOKESIA_LOGI("Storage capacity for %1%: %2%", mount_point, capacity_result.value());
    }

    BROOKESIA_LOGI("\n\n--- Demo: Storage Query Completed ---\n");

    return true;
}

static bool demo_power_battery(const DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Power Battery ---\n");

    if (!has_capability(capabilities, hal::PowerBatteryIface::NAME)) {
        BROOKESIA_LOGW("Power battery is not available, skip");
        return true;
    }

    PowerBatteryStateEventMonitor state_event_monitor;
    BROOKESIA_CHECK_FALSE_RETURN(
        state_event_monitor.start(), false, "Failed to start power battery state event monitor"
    );
    PowerBatteryChargeConfigEventMonitor charge_config_event_monitor;
    BROOKESIA_CHECK_FALSE_RETURN(
        charge_config_event_monitor.start(), false, "Failed to start power battery charge config event monitor"
    );

    DeviceHelper::PowerBatteryInfo battery_info{};
    BROOKESIA_CHECK_FALSE_RETURN(get_power_battery_info(battery_info), false, "Failed to get power battery info");
    BROOKESIA_LOGI("Battery info: %1%", battery_info);

    DeviceHelper::PowerBatteryState battery_state{};
    BROOKESIA_CHECK_FALSE_RETURN(get_power_battery_state(battery_state), false, "Failed to get power battery state");
    BROOKESIA_LOGI("Battery state: %1%", battery_state);

    DeviceHelper::PowerBatteryChargeConfig charge_config{};
    const auto has_charge_config = battery_info.has_ability(hal::PowerBatteryIface::Ability::ChargeConfig);
    if (has_charge_config) {
        BROOKESIA_CHECK_FALSE_RETURN(
            get_power_battery_charge_config(charge_config), false, "Failed to get power battery charge config"
        );
        BROOKESIA_LOGI("Battery charge config: %1%", charge_config);
    } else {
        BROOKESIA_LOGW("Power battery charge config is not supported by this board, skip charge config query");
    }

    if (battery_info.has_ability(hal::PowerBatteryIface::Ability::ChargerControl) && has_charge_config) {
        auto set_charging_result = DeviceHelper::call_function_sync(
                                       DeviceHelper::FunctionId::SetPowerBatteryChargingEnabled, charge_config.enabled
                                   );
        BROOKESIA_CHECK_FALSE_RETURN(
            set_charging_result, false, "Failed to refresh battery charging state: %1%", set_charging_result.error()
        );

        auto got_state_event = state_event_monitor.wait_for_any(DEVICE_WAIT_EVENT_TIMEOUT_MS);
        if (got_state_event) {
            auto last_state_event = state_event_monitor.get_last<boost::json::object>();
            if (last_state_event.has_value()) {
                BROOKESIA_LOGI("[Monitor] Battery state event: %1%", std::get<0>(last_state_event.value()));
            }
        } else {
            BROOKESIA_LOGW("No battery state event received after charging state refresh");
        }

        auto got_charge_config_event = charge_config_event_monitor.wait_for_any(DEVICE_WAIT_EVENT_TIMEOUT_MS);
        if (got_charge_config_event) {
            auto last_charge_config_event = charge_config_event_monitor.get_last<boost::json::object>();
            if (last_charge_config_event.has_value()) {
                BROOKESIA_LOGI(
                    "[Monitor] Battery charge config event: %1%", std::get<0>(last_charge_config_event.value())
                );
            }
        } else {
            BROOKESIA_LOGW("No battery charge config event received after charging state refresh");
        }
    } else {
        BROOKESIA_LOGW(
            "Power battery charging control or readable charge config is not supported by this board, skip charging "
            "control demo"
        );
    }

    BROOKESIA_LOGI("\n\n--- Demo: Power Battery Completed ---\n");

    return true;
}

static bool demo_reset_data(const DeviceHelper::Capabilities &capabilities)
{
    BROOKESIA_LOGI("\n\n--- Demo: Reset Data ---\n");

    auto reset_result = DeviceHelper::call_function_sync(DeviceHelper::FunctionId::ResetData);
    BROOKESIA_CHECK_FALSE_RETURN(reset_result, false, "Failed to reset device data: %1%", reset_result.error());

    boost::this_thread::sleep_for(boost::chrono::milliseconds(EXAMPLE_TEST_ACTION_DELAY_MS));

    if (has_capability(capabilities, hal::DisplayBacklightIface::NAME)) {
        auto brightness_result = DeviceHelper::call_function_sync<double>(
                                     DeviceHelper::FunctionId::GetDisplayBacklightBrightness
                                 );
        BROOKESIA_CHECK_FALSE_RETURN(
            brightness_result, false, "Failed to get reset display brightness: %1%", brightness_result.error()
        );

        auto on_off_result = DeviceHelper::call_function_sync<bool>(
                                 DeviceHelper::FunctionId::GetDisplayBacklightOnOff
                             );
        BROOKESIA_CHECK_FALSE_RETURN(
            on_off_result, false, "Failed to get reset display on/off: %1%", on_off_result.error()
        );

        BROOKESIA_LOGI(
            "Reset display state: brightness=%1%, is_on=%2%", brightness_result.value(), on_off_result.value()
        );
    }

    if (has_capability(capabilities, hal::AudioCodecPlayerIface::NAME)) {
        auto volume_result = DeviceHelper::call_function_sync<double>(DeviceHelper::FunctionId::GetAudioPlayerVolume);
        BROOKESIA_CHECK_FALSE_RETURN(
            volume_result, false, "Failed to get reset audio volume: %1%", volume_result.error()
        );

        auto mute_result = DeviceHelper::call_function_sync<bool>(DeviceHelper::FunctionId::GetAudioPlayerMute);
        BROOKESIA_CHECK_FALSE_RETURN(
            mute_result, false, "Failed to get reset audio mute: %1%", mute_result.error()
        );

        BROOKESIA_LOGI("Reset audio state: volume=%1%, is_muted=%2%", volume_result.value(), mute_result.value());
    }

    BROOKESIA_LOGI("\n\n--- Demo: Reset Data Completed ---\n");

    return true;
}
