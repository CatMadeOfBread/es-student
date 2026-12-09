#include "edge-task/edge-task.h"
#include "systime/systime.h"

#define TIMEOUT_US 2000000u

typedef enum { IDLE, DISCHARGE, RISE, CHARGE, FALL } phase_t;

static phase_t phase;
static platform_line_mode_t mode;
static edge_task_callback_t done;
static uint64_t phase_start_us;
static uint32_t rise_us;

static void drive(phase_t next, bool high)
{
    platform_line_set(mode, high);
    phase_start_us = systime_us();
    phase = next;
}

static void finish(bool ok, uint32_t fall_us)
{
    phase = IDLE;
    done(mode, ok, rise_us, fall_us);
}

bool edge_task_start(platform_line_mode_t requested, edge_task_callback_t callback)
{
    if (phase != IDLE || !callback)
        return false;
    mode = requested;
    done = callback;
    rise_us = 0;
    drive(DISCHARGE, false);
    return true;
}

bool edge_task_busy(void)
{
    return phase != IDLE;
}

void edge_task_handle(void)
{
    if (phase == IDLE)
        return;

    const float volts = platform_voltage_read();
    const uint64_t elapsed = systime_us() - phase_start_us;
    if (elapsed >= TIMEOUT_US) {
        platform_line_set(mode, false);
        finish(false, 0);
        return;
    }

    switch (phase) {
    case DISCHARGE:
        if (volts < 0.05f)
            drive(RISE, true);
        break;
    case RISE:
        if (volts >= 2.0f) {
            rise_us = (uint32_t)elapsed;
            phase_start_us = systime_us();
            phase = CHARGE;
        }
        break;
    case CHARGE:
        if (volts >= 3.2f)
            drive(FALL, false);
        break;
    case FALL:
        if (volts <= 1.3f)
            finish(true, (uint32_t)elapsed);
        break;
    case IDLE:
        break;
    }
}
