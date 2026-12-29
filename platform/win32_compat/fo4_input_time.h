#pragma once
/*
 * Portable XINPUT1_3 (ordinals 2/3/4) + WINMM timer compatibility layer for fo4-nx.
 *
 * Maps Nintendo Switch libnx `PadState` directly to Win32 XINPUT_GAMEPAD layout
 * and WINMM multimedia timers to `fo4_get_tick_count()`.
 */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FO4_ERROR_SUCCESS              0u
#define FO4_ERROR_DEVICE_NOT_CONNECTED 1167u
#define FO4_ERROR_INVALID_PARAMETER    87u

#define FO4_XINPUT_GAMEPAD_DPAD_UP        0x0001u
#define FO4_XINPUT_GAMEPAD_DPAD_DOWN      0x0002u
#define FO4_XINPUT_GAMEPAD_DPAD_LEFT      0x0004u
#define FO4_XINPUT_GAMEPAD_DPAD_RIGHT     0x0008u
#define FO4_XINPUT_GAMEPAD_START          0x0010u
#define FO4_XINPUT_GAMEPAD_BACK           0x0020u
#define FO4_XINPUT_GAMEPAD_LEFT_THUMB     0x0040u
#define FO4_XINPUT_GAMEPAD_RIGHT_THUMB    0x0080u
#define FO4_XINPUT_GAMEPAD_LEFT_SHOULDER  0x0100u
#define FO4_XINPUT_GAMEPAD_RIGHT_SHOULDER 0x0200u
#define FO4_XINPUT_GAMEPAD_A              0x1000u
#define FO4_XINPUT_GAMEPAD_B              0x2000u
#define FO4_XINPUT_GAMEPAD_X              0x4000u
#define FO4_XINPUT_GAMEPAD_Y              0x8000u

typedef struct fo4_xinput_gamepad {
    uint16_t wButtons;
    uint8_t  bLeftTrigger;
    uint8_t  bRightTrigger;
    int16_t  sThumbLX;
    int16_t  sThumbLY;
    int16_t  sThumbRX;
    int16_t  sThumbRY;
} fo4_xinput_gamepad;

typedef struct fo4_xinput_state {
    uint32_t           dwPacketNumber;
    fo4_xinput_gamepad Gamepad;
} fo4_xinput_state;

typedef struct fo4_xinput_vibration {
    uint16_t wLeftMotorSpeed;
    uint16_t wRightMotorSpeed;
} fo4_xinput_vibration;

typedef struct fo4_timecaps {
    uint32_t wPeriodMin;
    uint32_t wPeriodMax;
} fo4_timecaps;

/* XINPUT1_3 ordinals: 2 = GetState, 3 = SetState, 4 = Enable */
void     fo4_xinput_enable(int32_t enable);
uint32_t fo4_xinput_get_state(uint32_t user_index, fo4_xinput_state* out_state);
uint32_t fo4_xinput_set_state(uint32_t user_index, const fo4_xinput_vibration* vibration);

/* WINMM timer imports */
uint32_t fo4_time_begin_period(uint32_t period_ms);
uint32_t fo4_time_end_period(uint32_t period_ms);
uint32_t fo4_time_get_time(void);
uint32_t fo4_time_get_dev_caps(fo4_timecaps* out_caps, uint32_t size);

#ifdef __cplusplus
}
#endif
