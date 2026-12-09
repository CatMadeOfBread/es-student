#include "api/api-commands.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "edge-task/edge-task.h"
#include "uart-task/uart-task.h"
#include "block-task/block-task.h"

static bool scope_active;

#include "button-task/button-task.h"
#include "device/device.h"
#include "firmware.h"
#include "led-task/led-task.h"
#include "pi-task/pi-task.h"
#include "profiling/profiling.h"
#include "systime/systime.h"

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

static void print_edge(platform_line_mode_t mode, bool ok,
                       uint32_t rise_us, uint32_t fall_us)
{
    const char *label = mode == PLATFORM_LINE_PUSH_PULL ? "pp" : "od";
    if (ok)
        printf("edge %s: rise %.1f ms, fall %.1f ms\r\n",
               label, rise_us / 1000.0, fall_us / 1000.0);
    else
        printf("edge %s: timeout\r\n", label);
}

static void cmd_edge(const command_t *command)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    platform_line_mode_t mode;
    if (command->argc == 1 && strcmp(command->argv[0], "pp") == 0)
        mode = PLATFORM_LINE_PUSH_PULL;
    else if (command->argc == 1 && strcmp(command->argv[0], "od") == 0)
        mode = PLATFORM_LINE_OPEN_DRAIN;
    else {
        printf("error: usage edge pp|od\r\n");
        return;
    }
    if (!edge_task_start(mode, print_edge))
        printf("error: edge is busy\r\n");
}

#define ECHO_MAX 32u

static void print_uart_errors(uint32_t errors)
{
    printf("err:");
    if (!errors) printf(" none");
    if (errors & PLATFORM_UART_FE) printf(" FE");
    if (errors & PLATFORM_UART_PE) printf(" PE");
    if (errors & PLATFORM_UART_BE) printf(" BE");
    if (errors & PLATFORM_UART_OE) printf(" OE");
    printf("\r\n");
}

static void print_uart_payload(const uint8_t *data, size_t n, uint32_t errors)
{
    for (size_t i = 0; i < n; ++i)
        putchar(isprint(data[i]) ? data[i] : '.');
    putchar(' ');
    print_uart_errors(errors);
}

static void print_echo(const uint8_t *data, size_t n, uint32_t errors)
{
    printf("rx: ");
    print_uart_payload(data, n, errors);
}

static void cmd_loop(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    if (cmd->argc != 1 ||
        (strcmp(cmd->argv[0], "internal") != 0 && strcmp(cmd->argv[0], "pins") != 0)) {
        printf("error: usage loop internal|pins\r\n");
        return;
    }
    if (uart_task_busy()) {
        printf("error: uart is busy\r\n");
        return;
    }
    platform_uart_loop_set(strcmp(cmd->argv[0], "internal") == 0);
    printf("loop: %s\r\n", cmd->argv[0]);
}

static void cmd_echo(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    if (cmd->argc != 1) {
        printf("error: usage echo <text>\r\n");
        return;
    }
    size_t n = strlen(cmd->argv[0]);
    if (n > ECHO_MAX) {
        printf("error: text longer than 32\r\n");
        return;
    }
    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART0,
                         (const uint8_t *)cmd->argv[0], n, print_echo))
        printf("error: uart is busy\r\n");
}

static const uint8_t text_line[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

static void print_link_back(const uint8_t *data, size_t n, uint32_t errors)
{
    printf("1->0: ");
    print_uart_payload(data, n, errors);
}

static void print_link_forth(const uint8_t *data, size_t n, uint32_t errors)
{
    printf("0->1: ");
    print_uart_payload(data, n, errors);
    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0, data, n, print_link_back))
        printf("error: uart is busy\r\n");
}

static void cmd_link(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    if (cmd->argc != 1) {
        printf("error: usage link <text>\r\n");
        return;
    }
    const size_t n = strlen(cmd->argv[0]);
    if (n > ECHO_MAX) {
        printf("error: text longer than 32\r\n");
        return;
    }
    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART1,
                         (const uint8_t *)cmd->argv[0], n, print_link_forth))
        printf("error: uart is busy\r\n");
}

static void cmd_baud_shift(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    if (cmd->argc != 1) {
        printf("error: usage baud_shift <percent>\r\n");
        return;
    }
    char *end;
    errno = 0;
    const char *arg = cmd->argv[0];
    const long percent = strtol(arg, &end, 10);
    if (end == arg || *end != '\0') {
        printf("error: usage baud_shift <percent>\r\n");
        return;
    }
    if (errno == ERANGE || percent < -50 || percent > 50) {
        printf("error: percent must be -50..50\r\n");
        return;
    }
    if (uart_task_busy()) {
        printf("error: uart is busy\r\n");
        return;
    }
    uint32_t baud = platform_uart_baud_set(PLATFORM_UART1,
                    115200u * (uint32_t)(100 + percent) / 100u);
    printf("baud_shift: uart1 %u baud\r\n", (unsigned)baud);
}

static void print_text(const uint8_t *data, size_t n, uint32_t errors)
{
    printf("text: %u chars ", (unsigned)n);
    print_uart_payload(data, n, errors);
}

static void cmd_text(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    if (cmd->argc != 0) {
        printf("error: usage text\r\n");
        return;
    }
    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0,
                         text_line, sizeof(text_line) - 1, print_text))
        printf("error: uart is busy\r\n");
}

static bool parse_parity(const char *arg, platform_parity_t *out)
{
    if (strcmp(arg, "none") == 0) *out = PLATFORM_PARITY_NONE;
    else if (strcmp(arg, "even") == 0) *out = PLATFORM_PARITY_EVEN;
    else if (strcmp(arg, "odd") == 0) *out = PLATFORM_PARITY_ODD;
    else return false;
    return true;
}

static void cmd_parity(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    platform_parity_t rx, tx;
    if (cmd->argc != 2 || !parse_parity(cmd->argv[0], &rx) ||
        !parse_parity(cmd->argv[1], &tx)) {
        printf("error: usage parity none|even|odd none|even|odd\r\n");
        return;
    }
    if (uart_task_busy()) {
        printf("error: uart is busy\r\n");
        return;
    }
    platform_uart_parity_set(PLATFORM_UART0, rx);
    platform_uart_parity_set(PLATFORM_UART1, tx);
    printf("parity: uart0 %s, uart1 %s\r\n", cmd->argv[0], cmd->argv[1]);
}

#define BLOCK_SIZE 64u
static uint8_t block_data[BLOCK_SIZE];
static bool block_irq;

static void print_block(const uint8_t *data, size_t n, uint32_t errors)
{
    platform_uart_rx_irq_set(false);
    const bool match = n > 0 && n <= sizeof(block_data) &&
                       memcmp(data, block_data, n) == 0;
    printf("block %s: %u/%u %s, ", block_irq ? "irq" : "poll",
           (unsigned)n, BLOCK_SIZE, match ? "match" : "mismatch");
    print_uart_errors(errors);
}

static void cmd_block(const command_t *cmd)
{
    if (scope_active) {
        printf("error: scope is busy\r\n");
        return;
    }
    if (cmd->argc != 1 ||
        (strcmp(cmd->argv[0], "irq") != 0 && strcmp(cmd->argv[0], "poll") != 0)) {
        printf("error: usage block irq|poll\r\n");
        return;
    }
    if (uart_task_busy()) {
        printf("error: uart is busy\r\n");
        return;
    }
    platform_uart_rx_irq_set(false);
    for (size_t i = 0; i < sizeof(block_data); ++i)
        block_data[i] = (uint8_t)i;
    block_irq = strcmp(cmd->argv[0], "irq") == 0;
    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0,
                         block_data, sizeof(block_data), print_block)) {
        printf("error: uart is busy\r\n");
        return;
    }
    // Передача начнётся на следующей итерации суперцикла.
    platform_uart_rx_irq_set(block_irq);
}

#define SCOPE_BAUD_MIN 9600u
#define SCOPE_BAUD_MAX 115200u
#define SCOPE_TEXT_MAX 4u

static uint32_t scope_baud;
static uint64_t scope_ready_us;
static bool scope_pending;
static uint8_t scope_tx[SCOPE_TEXT_MAX];
static size_t scope_tx_count;
static const uint16_t *scope_samples;
static uint32_t scope_count;
static bool scope_uart_done;
static uint8_t scope_rx[SCOPE_TEXT_MAX];
static size_t scope_rx_count;
static uint32_t scope_errors;

static void scope_baud_set(uint32_t baud)
{
    platform_uart_baud_set(PLATFORM_UART0, baud);
    platform_uart_baud_set(PLATFORM_UART1, baud);
}

static void scope_finish_if_ready(void)
{
    if (!scope_samples || !scope_uart_done)
        return;
    scope_baud_set(SCOPE_BAUD_MAX);
    printf("scope: %u samples, %u Hz, %u baud, uart1 ",
           (unsigned)scope_count, PLATFORM_SAMPLE_RATE_HZ, (unsigned)scope_baud);
    print_uart_payload(scope_rx, scope_rx_count, scope_errors);
    for (uint32_t i = 0; i < scope_count; ++i) {
        const bool end = (i % 16 == 15) || (i + 1 == scope_count);
        printf("%u%s", (unsigned)scope_samples[i], end ? "\r\n" : " ");
    }
    printf("scope: end\r\n");
    scope_active = false;
}

static void on_scope_rx(const uint8_t *data, size_t n, uint32_t errors)
{
    scope_rx_count = n < sizeof(scope_rx) ? n : sizeof(scope_rx);
    memcpy(scope_rx, data, scope_rx_count);
    scope_errors = errors;
    scope_uart_done = true;
    scope_finish_if_ready();
}

static void on_scope_capture(const uint16_t *samples, uint32_t n, uint32_t time_us)
{
    (void)time_us;
    scope_samples = samples;
    scope_count = n;
    scope_finish_if_ready();
}

static void cmd_scope(const command_t *cmd)
{
    uint32_t baud;
    if (cmd->argc != 2 || !parse_u32(cmd->argv[0], &baud) ||
        baud < SCOPE_BAUD_MIN || baud > SCOPE_BAUD_MAX ||
        strlen(cmd->argv[1]) == 0 || strlen(cmd->argv[1]) > SCOPE_TEXT_MAX) {
        printf("error: usage scope <baud> <text>\r\n");
        return;
    }
    if (scope_active || edge_task_busy()) {
        printf("error: adc busy\r\n");
        return;
    }
    if (uart_task_busy()) {
        printf("error: uart is busy\r\n");
        return;
    }

    platform_uart_loop_set(false);
    platform_uart_parity_set(PLATFORM_UART0, PLATFORM_PARITY_NONE);
    platform_uart_parity_set(PLATFORM_UART1, PLATFORM_PARITY_NONE);
    scope_baud_set(baud);
    scope_baud = baud;
    scope_samples = NULL;
    scope_uart_done = false;
    scope_rx_count = 0;
    scope_errors = 0;
    scope_tx_count = strlen(cmd->argv[1]);
    memcpy(scope_tx, cmd->argv[1], scope_tx_count);
    scope_ready_us = systime_us() + 2000u;
    scope_pending = true;
    scope_active = true;
}

void api_scope_handle(void)
{
    if (!scope_pending || systime_us() < scope_ready_us)
        return;

    scope_pending = false;
    if (!block_task_start(PLATFORM_BLOCK_MAX, on_scope_capture)) {
        scope_baud_set(SCOPE_BAUD_MAX);
        scope_active = false;
        printf("error: adc busy\r\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART1,
                         scope_tx, scope_tx_count, on_scope_rx)) {
        scope_uart_done = true;
        printf("error: uart is busy\r\n");
    }
}

const api_command_t api_commands[] = {
    { "scope", "UART0 line on ADC: scope <baud> <text>", cmd_scope },
    { "block", "64 bytes from UART1 to UART0: block irq|poll", cmd_block },
    { "link", "text between UART0 and UART1: link <text>", cmd_link },
    { "baud_shift", "shift UART1 speed: baud_shift <percent>", cmd_baud_shift },
    { "text", "send 32 characters from UART1 to UART0", cmd_text },
    { "parity", "set parity of both UARTs: parity <rx> <tx>", cmd_parity },
    { "loop", "UART0 loopback: loop internal|pins", cmd_loop },
    { "echo", "text through UART0 and back: echo <text>", cmd_echo },
    { "edge", "rise and fall of the RC line: edge pp|od", cmd_edge },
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
