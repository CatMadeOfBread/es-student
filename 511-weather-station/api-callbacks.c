#include "api-callbacks.h"
#include "api/api-commands.h"
#include "api/api.h"
#include "api-parser/api-parser.h"
#include "weather/weather.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static void version(const command_t *command)
{
    puts(command->argc == 0 ? "OK 511-weather-station" : "ERR_ARGS");
}

static void measure(const command_t *command)
{
    if (command->argc != 0) {
        puts("ERR_ARGS");
        return;
    }
    const weather_sample_t *sample = weather_latest();
    if (sample == NULL) {
        puts("ERR_SENSOR");
        return;
    }

    bool negative = sample->temperature_deci_c < 0;
    uint32_t temperature = (uint32_t)sample->temperature_deci_c;
    if (negative)
        temperature = 0u - temperature;
    uint32_t humidity = sample->humidity_deci_pct;
    printf("OK %s%" PRIu32 ".%" PRIu32 " C, %" PRIu32 " mm Hg, %" PRIu32 ".%" PRIu32 " %%RH\n",
           negative ? "-" : "", temperature / 10u, temperature % 10u,
           sample->pressure_mm_hg, humidity / 10u, humidity % 10u);
}

static void time_set(const command_t *command)
{
    clock_datetime_t datetime;
    puts(api_parse_datetime(command, &datetime) && clock_set(&datetime) ? "OK" : "ERR_ARGS");
}

const api_command_t api_commands[] = {
    {"version", "show firmware name", version},
    {"measure", "show last temperature, pressure and humidity", measure},
    {"time_set", "set date and time YYYY-MM-DD HH:MM:SS", time_set},
};

const uint32_t api_command_count = sizeof api_commands / sizeof api_commands[0];

void weather_api_poll(void)
{
    bool invalid_quotes;
    const command_t *command = stdio_text_protocol_handle_quoted(&invalid_quotes);
    if (invalid_quotes || (command != NULL &&
        (command->truncated || (strcmp(command->name, "help") == 0 && command->argc != 0)))) {
        puts("ERR_ARGS");
    } else if (command != NULL) {
        api_handle(command);
    }
}
