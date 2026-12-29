#include <assert.h>
#include <stdio.h>
#include "fo4_input_time.h"

int main(void) {
    fo4_timecaps caps = {0, 0};
    assert(fo4_time_get_dev_caps(&caps, sizeof(caps)) == 0u);
    assert(caps.wPeriodMin == 1u && caps.wPeriodMax == 1000u);
    assert(fo4_time_begin_period(1u) == 0u);
    uint32_t t0 = fo4_time_get_time();
    assert(fo4_time_end_period(1u) == 0u);

    fo4_xinput_state st;
    assert(fo4_xinput_get_state(1u, &st) == FO4_ERROR_DEVICE_NOT_CONNECTED);
    assert(fo4_xinput_get_state(0u, NULL) == FO4_ERROR_INVALID_PARAMETER);
    fo4_xinput_enable(0);
    assert(fo4_xinput_get_state(0u, &st) == FO4_ERROR_SUCCESS);
    assert(st.Gamepad.wButtons == 0u);
    fo4_xinput_enable(1);

    fo4_xinput_vibration vib = {0, 0};
    assert(fo4_xinput_set_state(0u, &vib) == FO4_ERROR_SUCCESS);
    printf("ALL INPUT & WINMM CHECKS PASS (t0=%u, period=%u..%u)\n", t0, caps.wPeriodMin, caps.wPeriodMax);
    return 0;
}
