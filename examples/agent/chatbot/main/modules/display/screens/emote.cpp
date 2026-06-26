/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */
#include "esp_lv_adapter.h"
#include "private/utils.hpp"
#include "brookesia/service_helper.hpp"
#include "brookesia/agent_helper.hpp"
#include "modules/display/display.hpp"
#include "emote.hpp"

using namespace esp_brookesia;
using EmoteHelper = service::helper::ExpressionEmote;
using AgentHelper = agent::helper::Manager;
using WifiHelper = service::helper::Wifi;

ScreenEmote::ScreenEmote():
    StateBase(BROOKESIA_DESCRIBE_TO_STR(DisplayScreen::Emote))
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();
}

ScreenEmote::~ScreenEmote()
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();
}

bool ScreenEmote::on_enter(const std::string &from_state, const std::string &action)
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();

    BROOKESIA_LOGI("Entering '%1%' from '%2%' with action '%3%'", get_name(), from_state, action);

    if (AgentHelper::is_running() && WifiHelper::is_running()) {
        auto wifi_state_handler = [this](service::FunctionResult && result) {
            BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();

            BROOKESIA_CHECK_FALSE_EXIT(result.success, "Failed to get WiFi state: %1%", result.error_message);

            auto &data = result.get_data<std::string>();
            WifiHelper::GeneralState wifi_state = WifiHelper::GeneralState::Max;
            auto parse_result = BROOKESIA_DESCRIBE_STR_TO_ENUM(data, wifi_state);
            BROOKESIA_CHECK_FALSE_EXIT(parse_result, "Failed to parse WiFi state");

            auto start_agent_result = AgentHelper::call_function_async(
                                          AgentHelper::FunctionId::TriggerGeneralAction,
                                          BROOKESIA_DESCRIBE_TO_STR(AgentHelper::GeneralAction::Start)
                                      );
            BROOKESIA_CHECK_FALSE_EXIT(start_agent_result, "Failed to start agent");

            auto resume_result = AgentHelper::call_function_async(AgentHelper::FunctionId::Resume);
            BROOKESIA_CHECK_FALSE_EXIT(resume_result, "Failed to resume agent");
        };
        auto wifi_state_result = WifiHelper::call_function_async(WifiHelper::FunctionId::GetGeneralState, wifi_state_handler);
        BROOKESIA_CHECK_FALSE_RETURN(wifi_state_result, true, "Failed to get WiFi state");
    }

    lv_display_t *lv_disp = lv_display_get_default();
    BROOKESIA_CHECK_NULL_RETURN(lv_disp, false, "Failed to get default display");

    auto ret = esp_lv_adapter_set_dummy_draw(lv_disp, true);
    BROOKESIA_CHECK_ESP_ERR_RETURN(ret, false, "Failed to set dummy draw");

    auto result = EmoteHelper::call_function_sync(EmoteHelper::FunctionId::RefreshAll);
    BROOKESIA_CHECK_FALSE_RETURN(result, false, "Failed to refresh emotes");

    return true;
}

bool ScreenEmote::on_exit(const std::string &to_state, const std::string &action)
{
    BROOKESIA_LOG_TRACE_GUARD_WITH_THIS();

    BROOKESIA_LOGI("Exiting '%1%' to '%2%' with action '%3%'", get_name(), to_state, action);

    // Tear down the emote animation before relinquishing the screen. The emote
    // animation runs in its own task and keeps publishing FlushReady frames
    // independent of the screen state; without this, a frame in flight during the
    // emote->settings switch races the dummy-draw blit (the "Dummy draw not
    // enabled" P0 carryover). Stop the source, drain the in-flight frame, then
    // release dummy draw so any residual straggler is skipped (see display.cpp
    // flush_ready_event_slot, which downgrades ESP_ERR_INVALID_STATE to LOGD).
    BROOKESIA_CHECK_FALSE_EXECUTE(
        EmoteHelper::call_function_sync(EmoteHelper::FunctionId::StopAnimation), {}, {
            BROOKESIA_LOGD("Failed to stop emote animation on exit (may be idle)");
        }
    );
    BROOKESIA_CHECK_FALSE_EXECUTE(
        EmoteHelper::call_function_sync(EmoteHelper::FunctionId::WaitAnimationFrameDone, 200.0), {}, {
            BROOKESIA_LOGD("WaitAnimationFrameDone timed out on exit (belt-and-suspenders; straggler handled by display.cpp LOGD downgrade)");
        }
    );
    if (lv_display_t *lv_disp = lv_display_get_default()) {
        auto dummy_ret = esp_lv_adapter_set_dummy_draw(lv_disp, false);
        if (dummy_ret != ESP_OK) {
            BROOKESIA_LOGW("Failed to disable dummy draw on emote exit: %1%", esp_err_to_name(dummy_ret));
        }
    }

    if (AgentHelper::is_running()) {
        auto suspend_result = AgentHelper::call_function_async(AgentHelper::FunctionId::Suspend);
        BROOKESIA_CHECK_FALSE_RETURN(suspend_result, false, "Failed to suspend agent");
    }

    return true;
}
