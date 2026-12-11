#include "logic.h"
#include "api/api-commands.h"
#include "bme280-driver.h"
#include "platform/platform.h"
#include <stdio.h>
#include <inttypes.h>
#include <string.h>

static platform_bme_bus_t bus = {.address = 0x76};
static bme280_t sensor = {.interface = &bus, .read = platform_bme_read,
                          .write = platform_bme_write, .time_us = platform_bme_time_us,
                          .log = platform_bme_log};

static uint32_t period_ms;
static uint64_t next_poll_us;
static bool telemetry_needs_init = true;

static const char *status_name(bme280_status_t s)
{
    switch (s) {
    case BME280_OK: return "BME280_OK";
    case BME280_BAD_ARGUMENT: return "BME280_BAD_ARGUMENT";
    case BME280_IO_ERROR: return "BME280_IO_ERROR";
    case BME280_WRONG_DEVICE: return "BME280_WRONG_DEVICE";
    case BME280_TIMEOUT: return "BME280_TIMEOUT";
    case BME280_UNIMPLEMENTED: return "BME280_UNIMPLEMENTED";
    case BME280_NOT_INITIALIZED: return "BME280_NOT_INITIALIZED";
    }
    return "BME280_BAD_ARGUMENT";
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool byte_arg(const char *arg, uint8_t *value)
{
    if (strlen(arg) != 4 || arg[0] != '0' || arg[1] != 'x')
        return false;
    const int hi = hex_digit(arg[2]), lo = hex_digit(arg[3]);
    if (hi < 0 || lo < 0)
        return false;
    *value = (uint8_t)(hi * 16 + lo);
    return true;
}

static bool count_arg(const char *arg, unsigned max, unsigned *out)
{
    unsigned v = 0;
    for (; *arg; ++arg) {
        if (*arg < '0' || *arg > '9') return false;
        v = v * 10u + (unsigned)(*arg - '0');
        if (v > max) return false;
    }
    *out = v;
    return v != 0;
}

static void cmd_init(const command_t *cmd)
{
    uint8_t address = bus.address;
    if (cmd->argc > 1 || (cmd->argc == 1 &&
        (!byte_arg(cmd->argv[0], &address) || (address != 0x76 && address != 0x77)))) {
        puts(status_name(BME280_BAD_ARGUMENT));
        return;
    }
    bus.address = address;
    const bme280_status_t status = bme280_init(&sensor);
    telemetry_needs_init = status != BME280_OK;
    puts(status_name(status));
}

static void cmd_id(const command_t *cmd)
{
    puts(status_name(cmd->argc ? BME280_BAD_ARGUMENT : bme280_check_id(&sensor)));
}

static void cmd_read_regs(const command_t *cmd)
{
    uint8_t reg, data[256];
    unsigned count;
    if (cmd->argc != 2 || !byte_arg(cmd->argv[0], &reg) ||
        !count_arg(cmd->argv[1], 256u - reg, &count)) {
        puts(status_name(BME280_BAD_ARGUMENT));
        return;
    }
    const bme280_status_t status = bme280_read_reg(&sensor, reg, data, count);
    if (status != BME280_OK) {
        puts(status_name(status));
        return;
    }
    static char line[sizeof "BME280_OK" + 5u * 256u];
    static const char hex[] = "0123456789ABCDEF";
    memcpy(line, "BME280_OK", sizeof "BME280_OK" - 1);
    char *out = line + sizeof "BME280_OK" - 1;
    for (unsigned i = 0; i < count; ++i) {
        *out++ = ' ';
        *out++ = '0';
        *out++ = 'x';
        *out++ = hex[data[i] >> 4];
        *out++ = hex[data[i] & 15u];
    }
    *out = '\0';
    puts(line);
}

static void cmd_write_reg(const command_t *cmd)
{
    uint8_t reg, value;
    if (cmd->argc != 2 || !byte_arg(cmd->argv[0], &reg) ||
        !byte_arg(cmd->argv[1], &value)) {
        puts(status_name(BME280_BAD_ARGUMENT));
        return;
    }
    puts(status_name(bme280_write_reg(&sensor, reg, value)));
}

static void cmd_raw(const command_t *cmd)
{
    bme280_raw_t raw;
    const bme280_status_t status = cmd->argc
        ? BME280_BAD_ARGUMENT : bme280_measure_raw(&sensor, &raw);
    if (status != BME280_OK) {
        puts(status_name(status));
        return;
    }
    char line[64];
    snprintf(line, sizeof line, "BME280_OK %" PRIu32 " %" PRIu32 " %u",
             raw.temperature, raw.pressure, (unsigned)raw.humidity);
    puts(line);
}

static void print_sample(const char *prefix, bme280_status_t status,
                         const bme280_sample_t *sample)
{
    char line[96];
    if (status != BME280_OK) {
        snprintf(line, sizeof line, "%s%s", prefix, status_name(status));
    } else {
        const int32_t t = sample->temperature_centi_c;
        const uint32_t abs_t = (uint32_t)(t < 0 ? -(int64_t)t : t);
        const uint32_t h = sample->humidity_milli_pct;
        snprintf(line, sizeof line,
                 "%sBME280_OK %s%" PRIu32 ".%02" PRIu32 " °C, %" PRIu32
                 " Pa, %" PRIu32 ".%03" PRIu32 " %%RH",
                 prefix, t < 0 ? "-" : "", abs_t / 100, abs_t % 100,
                 sample->pressure_pa, h / 1000, h % 1000);
    }
    puts(line);
}

static void cmd_measure(const command_t *cmd)
{
    bme280_sample_t sample;
    const bme280_status_t status = cmd->argc
        ? BME280_BAD_ARGUMENT : bme280_measure(&sensor, &sample);
    print_sample("", status, &sample);
}

static bool parse_period(const char *arg, uint32_t *out)
{
    if (!*arg) return false;
    uint32_t value = 0;
    for (; *arg; ++arg) {
        if (*arg < '0' || *arg > '9') return false;
        const uint32_t digit = (uint32_t)(*arg - '0');
        if (value > (UINT32_MAX - digit) / 10u) return false;
        value = value * 10u + digit;
    }
    *out = value;
    return true;
}

static void cmd_tm(const command_t *cmd)
{
    uint32_t value;
    if (cmd->argc != 1 || !parse_period(cmd->argv[0], &value)) {
        puts(status_name(BME280_BAD_ARGUMENT));
        return;
    }
    period_ms = value;
    next_poll_us = platform_bme_time_us(NULL) + (uint64_t)value * 1000u;
    puts(status_name(BME280_OK));
}

void logic_handle(void)
{
    if (period_ms == 0) return;
    const uint64_t now = platform_bme_time_us(NULL);
    if (now < next_poll_us) return;
    next_poll_us = now + (uint64_t)period_ms * 1000u;

    bme280_status_t status = BME280_OK;
    if (telemetry_needs_init) {
        status = bme280_init(&sensor);
    }
    bme280_sample_t sample;
    if (status == BME280_OK) {
        status = bme280_measure(&sensor, &sample);
    }
    telemetry_needs_init = status != BME280_OK;
    print_sample("TM ", status, &sample);
}

const api_command_t api_commands[] = {
    {"bme_tm", "<period_ms>", cmd_tm},
    {"measure", "T, P and H", cmd_measure},
    {"write_reg", "<register> <value>", cmd_write_reg},
    {"bme_raw", "raw T, P and H", cmd_raw},
    {"bme_init", "[address]", cmd_init},
    {"bme_id", "check chip ID", cmd_id},
    {"read_regs", "<register> <count>", cmd_read_regs},
};
const uint32_t api_command_count = sizeof api_commands / sizeof api_commands[0];
