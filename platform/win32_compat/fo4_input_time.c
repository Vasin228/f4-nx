#include "fo4_input_time.h"
#include "fo4_win32_core.h"

#include <string.h>

#if defined(__SWITCH__)
#include <switch.h>
static PadState g_pad;
static int      g_pad_init = 0;
#endif

static int32_t  g_xinput_enabled = 1;
static uint32_t g_packet_seq     = 0u;
static uint32_t g_timer_period   = 1u;

void fo4_xinput_enable(int32_t enable) {
    g_xinput_enabled = enable ? 1 : 0;
}

uint32_t fo4_xinput_get_state(uint32_t user_index, fo4_xinput_state* out_state) {
    if (out_state == NULL) {
        return FO4_ERROR_INVALID_PARAMETER;
    }
    if (user_index != 0u) {
        return FO4_ERROR_DEVICE_NOT_CONNECTED;
    }
    memset(out_state, 0, sizeof(*out_state));
    out_state->dwPacketNumber = ++g_packet_seq;

    if (!g_xinput_enabled) {
        return FO4_ERROR_SUCCESS;
    }

#if defined(__SWITCH__)
    if (!g_pad_init) {
        padConfigureInput(1, HidNpadStyleSet_NpadStandard);
        padInitializeDefault(&g_pad);
        g_pad_init = 1;
    }
    padUpdate(&g_pad);
    u64 held = padGetButtons(&g_pad);
    uint16_t btns = 0u;
    if (held & HidNpadButton_Up)     btns |= FO4_XINPUT_GAMEPAD_DPAD_UP;
    if (held & HidNpadButton_Down)   btns |= FO4_XINPUT_GAMEPAD_DPAD_DOWN;
    if (held & HidNpadButton_Left)   btns |= FO4_XINPUT_GAMEPAD_DPAD_LEFT;
    if (held & HidNpadButton_Right)  btns |= FO4_XINPUT_GAMEPAD_DPAD_RIGHT;
    if (held & HidNpadButton_Plus)   btns |= FO4_XINPUT_GAMEPAD_START;
    if (held & HidNpadButton_Minus)  btns |= FO4_XINPUT_GAMEPAD_BACK;
    if (held & HidNpadButton_StickL) btns |= FO4_XINPUT_GAMEPAD_LEFT_THUMB;
    if (held & HidNpadButton_StickR) btns |= FO4_XINPUT_GAMEPAD_RIGHT_THUMB;
    if (held & HidNpadButton_L)      btns |= FO4_XINPUT_GAMEPAD_LEFT_SHOULDER;
    if (held & HidNpadButton_R)      btns |= FO4_XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if (held & HidNpadButton_A)      btns |= FO4_XINPUT_GAMEPAD_A;
    if (held & HidNpadButton_B)      btns |= FO4_XINPUT_GAMEPAD_B;
    if (held & HidNpadButton_X)      btns |= FO4_XINPUT_GAMEPAD_X;
    if (held & HidNpadButton_Y)      btns |= FO4_XINPUT_GAMEPAD_Y;

    HidAnalogStickState ls = padGetStickPos(&g_pad, 0);
    HidAnalogStickState rs = padGetStickPos(&g_pad, 1);

    out_state->Gamepad.wButtons      = btns;
    out_state->Gamepad.bLeftTrigger  = (held & HidNpadButton_ZL) ? 255u : 0u;
    out_state->Gamepad.bRightTrigger = (held & HidNpadButton_ZR) ? 255u : 0u;
    out_state->Gamepad.sThumbLX      = (int16_t)ls.x;
    out_state->Gamepad.sThumbLY      = (int16_t)ls.y;
    out_state->Gamepad.sThumbRX      = (int16_t)rs.x;
    out_state->Gamepad.sThumbRY      = (int16_t)rs.y;
    return FO4_ERROR_SUCCESS;
#else
    return FO4_ERROR_DEVICE_NOT_CONNECTED;
#endif
}

uint32_t fo4_xinput_set_state(uint32_t user_index, const fo4_xinput_vibration* vibration) {
    if (vibration == NULL) {
        return FO4_ERROR_INVALID_PARAMETER;
    }
    if (user_index != 0u) {
        return FO4_ERROR_DEVICE_NOT_CONNECTED;
    }
    (void)vibration;
    return FO4_ERROR_SUCCESS;
}

uint32_t fo4_time_begin_period(uint32_t period_ms) {
    if (period_ms == 0u || period_ms > 1000u) {
        return 97u; /* TIMERR_NOCANDO */
    }
    g_timer_period = period_ms;
    return 0u; /* TIMERR_NOERROR */
}

uint32_t fo4_time_end_period(uint32_t period_ms) {
    if (period_ms == 0u || period_ms > 1000u) {
        return 97u;
    }
    (void)g_timer_period;
    return 0u;
}

uint32_t fo4_time_get_time(void) {
    return fo4_get_tick_count();
}

uint32_t fo4_time_get_dev_caps(fo4_timecaps* out_caps, uint32_t size) {
    if (out_caps == NULL || size < sizeof(*out_caps)) {
        return 97u;
    }
    out_caps->wPeriodMin = 1u;
    out_caps->wPeriodMax = 1000u;
    return 0u;
}
