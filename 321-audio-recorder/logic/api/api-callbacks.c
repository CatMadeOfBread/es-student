#include "api/api-commands.h"
#include "api/api.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "block-task/block-task.h"
#include "button-task/button-task.h"
#include "device/device.h"
#include "firmware.h"
#include "led-task/led-task.h"
#include "pi-task/pi-task.h"
#include "platform/platform.h"
#include "profiling/profiling.h"
#include "systime/systime.h"

#define TELEMETRY_DEFAULT_PERIOD_MS 100

static bool parse_u32(const char *text, uint32_t *value)
{
    if (text == NULL || !isdigit((unsigned char)text[0]))
    {
        return false;
    }

    char *end;
    errno = 0;
    unsigned long number = strtoul(text, &end, 10);

    if (*end != '\0' ||
        errno == ERANGE ||
        number > UINT32_MAX)
    {
        return false;
    }

    *value = (uint32_t)number;
    return true;
}

static const char *led_state_name(led_state_t state)
{
    switch (state)
    {
        case LED_STATE_OFF:
            return "off";

        case LED_STATE_ON:
            return "on";

        case LED_STATE_BLINK:
            return "blink";
    }

    return "unknown";
}

static void print_led_state(void)
{
    printf("led: %s, period %u ms\r\n",
           led_state_name(led_task_get_state()),
           (unsigned)led_task_get_period_ms());
}

static void cmd_info(const command_t *command)
{
    (void)command;

    device_info_t info;
    device_get_info(&info);

    printf("name: %s\r\n", FIRMWARE_NAME);
    printf("version: %s\r\n", FIRMWARE_VERSION);
    printf("project: %s\r\n", FIRMWARE_PROJECT);
    printf("repo: %s\r\n", FIRMWARE_REPO);
    printf("board: %s\r\n", info.board);
    printf("serial: %s\r\n", info.serial);
    printf(
        "chip: manufacturer 0x%03x, part 0x%04x, revision %u\r\n",
        (unsigned)info.manufacturer,
        (unsigned)info.part,
        (unsigned)info.revision);
    printf("pico-sdk: %s\r\n", info.sdk_version);
}

static void cmd_uptime(const command_t *command)
{
    (void)command;

    printf("uptime: %llu ms\r\n",
           (unsigned long long)systime_ms());
}

static void cmd_led_enable(const command_t *command)
{
    (void)command;

    led_task_set_state(LED_STATE_ON);
    print_led_state();
}

static void cmd_led_disable(const command_t *command)
{
    (void)command;

    led_task_set_state(LED_STATE_OFF);
    print_led_state();
}

static void cmd_led_blink(const command_t *command)
{
    (void)command;

    led_task_set_state(LED_STATE_BLINK);
    print_led_state();
}

static void cmd_led_period(const command_t *command)
{
    uint32_t period_ms;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &period_ms))
    {
        printf("error: usage led_period <period_ms>\r\n");
        return;
    }

    if (!led_task_set_period_ms(period_ms))
    {
        printf(
            "error: period_ms must be greater than 0\r\n");
        return;
    }

    print_led_state();
}

static void cmd_button(const command_t *command)
{
    (void)command;

    printf("button: %s, presses %u\r\n",
           button_task_is_pressed()
               ? "pressed"
               : "released",
           (unsigned)button_task_get_press_count());
}

static void cmd_pi_start(const command_t *command)
{
    const uint32_t default_terms = 1000000;
    uint32_t terms = default_terms;

    if (command->argc > 1)
    {
        printf("error: usage pi_start [<terms>]\r\n");
        return;
    }

    if (command->argc == 1)
    {
        if (!parse_u32(command->argv[0], &terms))
        {
            printf("error: usage pi_start [<terms>]\r\n");
            return;
        }

        if (terms == 0)
        {
            printf(
                "error: terms must be greater than 0\r\n");
            return;
        }
    }

    if (!pi_task_start(terms))
    {
        printf("error: pi is busy\r\n");
        return;
    }

    printf("pi: started, %u terms\r\n",
           (unsigned)terms);
}

static void cmd_pi(const command_t *command)
{
    (void)command;

    switch (pi_task_get_state())
    {
        case PI_TASK_NOT_STARTED:
            printf("pi: not started\r\n");
            break;

        case PI_TASK_RUNNING:
            printf("pi: running\r\n");
            break;

        case PI_TASK_READY:
        {
            pi_task_result_t result;

            if (pi_task_get_result(&result))
            {
                printf(
                    "pi: %.9f in %llu ms\r\n",
                    result.value,
                    (unsigned long long)result.time_ms);
            }

            break;
        }
    }
}

static void cmd_profiling(const command_t *command)
{
    (void)command;

#if PROFILING_ENABLED

    for (uint32_t id = 0;
         id < PROFILING_STOPWATCH_COUNT;
         id++)
    {
        profiling_result_t result;

        if (!profiling_get(id, &result))
        {
            continue;
        }

        printf(
            "%-10s count %-10u mean %.2f us  max %u us\r\n",
            result.name,
            (unsigned)result.count,
            result.mean_us,
            (unsigned)result.max_us);
    }

#else

    printf("profiling is disabled in this build\r\n");

#endif
}

static void cmd_profiling_reset(
    const command_t *command)
{
    (void)command;

    profiling_reset();
    printf("profiling reset\r\n");
}

void api_print_telemetry(const telemetry_record_t *record)
{
    printf("tm: %llu %.3f %.1f\r\n",
           (unsigned long long)record->time_us,
           record->voltage_v,
           record->temp_c);
}

static void cmd_charge_on(const command_t *command)
{
    (void)command;

    platform_charge_set(true);
    printf("charge: on\r\n");
}

static void cmd_charge_off(const command_t *command)
{
    (void)command;

    platform_charge_set(false);
    printf("charge: off\r\n");
}

static void cmd_tm_start(const command_t *command)
{
    if (platform_adc_busy())
    {
        printf("error: adc busy\r\n");
        return;
    }

    uint32_t period_ms = TELEMETRY_DEFAULT_PERIOD_MS;

    if (command->argc > 1 ||
        (command->argc == 1 &&
         !parse_u32(command->argv[0], &period_ms)))
    {
        printf("error: usage tm_start [<period_ms>]\r\n");
        return;
    }

    if (!telemetry_task_start(period_ms))
    {
        printf("error: period_ms must be at least 10\r\n");
        return;
    }

    printf("telemetry: started, period %u ms\r\n",
           (unsigned)period_ms);
}

static void cmd_tm_stop(const command_t *command)
{
    (void)command;

    telemetry_task_stop();
    printf("telemetry: stopped\r\n");
}

static void cmd_get_temp(const command_t *command)
{
    if (platform_adc_busy())
    {
        printf("error: adc busy\r\n");
        return;
    }

    (void)command;

    printf("temp: %.1f C\r\n", platform_temp_read());
}

static void cmd_get_voltage(const command_t *command)
{
    if (platform_adc_busy())
    {
        printf("error: adc busy\r\n");
        return;
    }

    (void)command;

    printf("voltage: %.3f V\r\n", platform_voltage_read());
}

static void cmd_timer_blink_start(const command_t *command)
{
    uint32_t period_ms;

    if (command->argc != 1 ||
        !parse_u32(command->argv[0], &period_ms))
    {
        printf("error: usage timer_blink_start <period_ms>\r\n");
        return;
    }

    if (!platform_blink_start(period_ms))
    {
        printf("error: period_ms must be 10..60000\r\n");
        return;
    }

    // Обычная задача больше не переключает светодиод.
    led_task_set_state(LED_STATE_OFF);

    printf("timer_blink: started, period %u ms\r\n",
           (unsigned)period_ms);
}

static void cmd_timer_blink_stop(const command_t *command)
{
    (void)command;

    uint32_t toggles = platform_blink_stop();

    printf("timer_blink: stopped, %u toggles\r\n",
           (unsigned)toggles);
}

static void cmd_cap_start(const command_t *command)
{
    uint32_t count;
    uint32_t period_us;

    if (command->argc != 2 ||
        !parse_u32(command->argv[0], &count) ||
        !parse_u32(command->argv[1], &period_us))
    {
        printf("error: usage cap_start <N> <period_us>\r\n");
        return;
    }

    if (count == 0 || count > PLATFORM_CAPTURE_MAX || period_us < 10)
    {
        printf("error: N must be 1..2000, period_us at least 10\r\n");
        return;
    }

    if (telemetry_task_get_state() == TELEMETRY_STATE_RUN ||
        !platform_capture_start(count, period_us))
    {
        printf("error: adc busy\r\n");
        return;
    }

    printf("capture: started, %u samples, period %u us\r\n",
           (unsigned)count, (unsigned)period_us);
}

static void cmd_cap_dump(const command_t *command)
{
    (void)command;

    if (!platform_capture_done())
    {
        printf("error: no capture\r\n");
        return;
    }

    platform_capture_t capture;
    platform_capture_get(&capture);

    printf("capture: %u samples, period %u us, interval %u..%u us, handler %.1f %%\r\n",
           (unsigned)capture.count, (unsigned)capture.period_us,
           (unsigned)capture.min_interval_us, (unsigned)capture.max_interval_us,
           capture.handler_percent);

    for (uint32_t i = 0; i < capture.count; i++)
    {
        if (i % 16 == 0)
        {
            printf("cap:");
        }

        printf(" %u", (unsigned)capture.samples[i]);

        if (i % 16 == 15 || i + 1 == capture.count)
        {
            printf("\r\n");
        }
    }
}

static void print_dma_cap(const uint16_t *samples, uint32_t count,
                          uint32_t time_us)
{
    uint16_t min = samples[0];
    uint16_t max = samples[0];
    uint32_t sum = 0;

    for (uint32_t i = 0; i < count; i++)
    {
        uint16_t sample = samples[i];
        if (sample < min)
        {
            min = sample;
        }
        if (sample > max)
        {
            max = sample;
        }
        sum += sample;
    }

    uint32_t expected_us =
        (uint32_t)((uint64_t)count * 1000000 / PLATFORM_SAMPLE_RATE_HZ);
    float mean = (float)sum / count;

    printf("dma_cap: %u samples in %u us, expected %u us, min %u max %u mean %.1f\r\n",
           (unsigned)count, (unsigned)time_us, (unsigned)expected_us,
           (unsigned)min, (unsigned)max, mean);
}

static void start_block(uint32_t count, block_task_callback_t on_block)
{
    if (telemetry_task_get_state() == TELEMETRY_STATE_RUN ||
        !block_task_start(count, on_block))
    {
        printf("error: adc busy\r\n");
    }
}

static void cmd_dma_cap(const command_t *command)
{
    uint32_t count;

    if (command->argc != 1 || !parse_u32(command->argv[0], &count))
    {
        printf("error: usage dma_cap <N>\r\n");
        return;
    }

    if (count == 0 || count > PLATFORM_BLOCK_MAX)
    {
        printf("error: N must be 1..8192\r\n");
        return;
    }

    start_block(count, print_dma_cap);
}

#define STREAM_BLINK_PERIOD_MS 250

void api_send_frame(const stream_header_t *header,
                    const uint8_t *data, uint32_t bytes)
{
    platform_write(header, sizeof(*header));
    platform_write(data, bytes);
}

static void cmd_stream_start(const command_t *command)
{
    uint32_t bits = 16;

    if (command->argc > 1 ||
        (command->argc == 1 &&
         (!parse_u32(command->argv[0], &bits) || (bits != 8 && bits != 16))))
    {
        printf("error: usage stream_start [8|16]\r\n");
        return;
    }

    if (telemetry_task_get_state() == TELEMETRY_STATE_RUN ||
        !stream_task_start((uint8_t)bits))
    {
        printf("error: adc busy\r\n");
        return;
    }

    printf("stream: started, %u Hz, %u bit\r\n",
           (unsigned)PLATFORM_SAMPLE_RATE_HZ, (unsigned)stream_task_get_bits());

    led_task_set_state(LED_STATE_OFF);
    platform_blink_start(STREAM_BLINK_PERIOD_MS);
}

static void cmd_stream_stop(const command_t *command)
{
    (void)command;

    if (stream_task_get_state() == STREAM_STATE_RUN)
    {
        stream_task_stop();
        platform_blink_stop();
    }

    printf("stream: stopped, %u frames, %u samples, %u overruns\r\n",
           (unsigned)stream_task_get_frames(),
           (unsigned)stream_task_get_samples(),
           (unsigned)stream_task_get_overruns());
}

static void cmd_generate_tone(const command_t *command)
{
    uint32_t freq_hz;

    if (command->argc != 1 || !parse_u32(command->argv[0], &freq_hz))
    {
        printf("error: usage generate_tone <Hz>\r\n");
        return;
    }

    if (!platform_tone_set(freq_hz))
    {
        printf("error: Hz must be 0 or 20..20000\r\n");
        return;
    }

    if (freq_hz == 0)
    {
        printf("tone: off\r\n");
        return;
    }

    printf("tone: %u Hz\r\n", (unsigned)freq_hz);
}

static void cmd_wdt_enable(const command_t *command)
{
    uint32_t timeout_ms;

    if (command->argc != 1 || !parse_u32(command->argv[0], &timeout_ms))
    {
        printf("error: usage wdt_enable <timeout_ms>\r\n");
        return;
    }

    if (!platform_watchdog_enable(timeout_ms))
    {
        printf("error: timeout_ms must be 1..8388\r\n");
        return;
    }

    printf("wdt: enabled, timeout %u ms\r\n", (unsigned)timeout_ms);
}

static void cmd_hang(const command_t *command)
{
    (void)command;
    printf("hang: superloop stopped\r\n");

    // Суперцикл остановлен, прерывания продолжают работать.
    while (1)
    {
    }
}

static void cmd_reset_reason(const command_t *command)
{
    (void)command;
    uint32_t restarts;
    bool watchdog_reset = platform_watchdog_caused_reset(&restarts);

    printf("reset: %s, restarts %u\r\n",
           watchdog_reset ? "watchdog" : "other", (unsigned)restarts);
}

#define MIC_DEFAULT_WINDOW_MS 100u
#define MIC_MAX_WINDOW_MS 185u

static void block_stats(const uint16_t *samples, uint32_t count,
                        float *mean, float *rms, float *peak)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        sum += samples[i];
    }
    int32_t center = (int32_t)(sum / count);

    uint64_t squares = 0;
    uint32_t largest = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        int32_t deviation = (int32_t)samples[i] - center;
        uint32_t magnitude = (uint32_t)(deviation < 0 ? -deviation : deviation);
        squares += (uint64_t)(deviation * deviation);
        if (magnitude > largest)
        {
            largest = magnitude;
        }
    }

    *mean = (float)sum / count;
    *rms = sqrtf((float)squares / count);
    *peak = (float)largest;
}

static void print_mic_bias(const uint16_t *samples, uint32_t count,
                           uint32_t time_us)
{
    (void)time_us;
    float mean, rms, peak;
    block_stats(samples, count, &mean, &rms, &peak);

    printf("mic: bias %.3f V\r\n", platform_adc_volts(mean));
}

static void print_mic_level(const uint16_t *samples, uint32_t count,
                            uint32_t time_us)
{
    (void)time_us;
    float mean, rms, peak;
    block_stats(samples, count, &mean, &rms, &peak);

    // Округляем, чтобы 8158 отсчётов отображались как окно 185 мс.
    uint32_t window_ms =
        (count * 1000u + PLATFORM_SAMPLE_RATE_HZ / 2u) / PLATFORM_SAMPLE_RATE_HZ;

    printf("mic: level %.1f mV rms, peak %.1f mV, %u ms\r\n",
           1000.0f * platform_adc_volts(rms),
           1000.0f * platform_adc_volts(peak),
           (unsigned)window_ms);
}

static void cmd_mic_bias(const command_t *command)
{
    (void)command;
    start_block(PLATFORM_SAMPLE_RATE_HZ * MIC_DEFAULT_WINDOW_MS / 1000u,
                print_mic_bias);
}

static void cmd_mic_level(const command_t *command)
{
    uint32_t window_ms = MIC_DEFAULT_WINDOW_MS;

    if (command->argc > 1 ||
        (command->argc == 1 && !parse_u32(command->argv[0], &window_ms)))
    {
        printf("error: usage mic_level [<ms>]\r\n");
        return;
    }

    uint64_t count = (uint64_t)window_ms * PLATFORM_SAMPLE_RATE_HZ / 1000u;
    if (window_ms > MIC_MAX_WINDOW_MS || count == 0 || count > PLATFORM_BLOCK_MAX)
    {
        printf("error: ms must be 1..185\r\n");
        return;
    }

    start_block((uint32_t)count, print_mic_level);
}

const api_command_t api_commands[] = {
    {
        "mic_bias",
        "measure microphone DC bias",
        cmd_mic_bias,
    },
    {
        "mic_level",
        "measure microphone level: mic_level [<ms>]",
        cmd_mic_level,
    },
    {
        "wdt_enable",
        "enable watchdog: wdt_enable <timeout_ms>",
        cmd_wdt_enable,
    },
    {
        "hang",
        "stop the superloop to test watchdog",
        cmd_hang,
    },
    {
        "reset_reason",
        "show reset reason and watchdog restart count",
        cmd_reset_reason,
    },
    {
        "generate_tone",
        "set PWM tone: generate_tone <Hz>",
        cmd_generate_tone,
    },
    {
        "stream_start",
        "start ADC stream: stream_start [8|16]",
        cmd_stream_start,
    },
    {
        "stream_stop",
        "stop ADC stream and show counters",
        cmd_stream_stop,
    },
    {
        "dma_cap",
        "capture ADC block through DMA: dma_cap <N>",
        cmd_dma_cap,
    },
    {
        "cap_start",
        "capture ADC samples: cap_start <N> <period_us>",
        cmd_cap_start,
    },
    {
        "cap_dump",
        "print captured samples and timing",
        cmd_cap_dump,
    },
    {
        "timer_blink_start",
        "blink led by timer: timer_blink_start <period_ms>",
        cmd_timer_blink_start,
    },
    {
        "timer_blink_stop",
        "stop timer blink, number of toggles",
        cmd_timer_blink_stop,
    },
    {
        "charge_on",
        "charge RC circuit",
        cmd_charge_on,
    },
    {
        "charge_off",
        "discharge RC circuit",
        cmd_charge_off,
    },
    {
        "tm_start",
        "start telemetry: tm_start [<period_ms>]",
        cmd_tm_start,
    },
    {
        "tm_stop",
        "stop telemetry",
        cmd_tm_stop,
    },
    {
        "get_temp",
        "chip temperature, degrees Celsius",
        cmd_get_temp,
    },
    {
        "get_voltage",
        "voltage on GP26, ADC input 0",
        cmd_get_voltage,
    },
    {
        "info",
        "device passport",
        cmd_info,
    },
    {
        "uptime",
        "time since reset",
        cmd_uptime,
    },
    {
        "led_enable",
        "turn led on",
        cmd_led_enable,
    },
    {
        "led_disable",
        "turn led off",
        cmd_led_disable,
    },
    {
        "led_blink",
        "blink led",
        cmd_led_blink,
    },
    {
        "led_period",
        "set blink period: led_period <period_ms>",
        cmd_led_period,
    },
    {
        "button",
        "button state and press count",
        cmd_button,
    },
    {
        "pi_start",
        "start pi calculation: pi_start [<terms>]",
        cmd_pi_start,
    },
    {
        "pi",
        "pi calculation result or state",
        cmd_pi,
    },
    {
        "profiling",
        "profiling results",
        cmd_profiling,
    },
    {
        "profiling_reset",
        "reset profiling results",
        cmd_profiling_reset,
    },
};

const uint32_t api_command_count =
    sizeof(api_commands) / sizeof(api_commands[0]);
