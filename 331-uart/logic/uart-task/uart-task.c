#include "uart-task/uart-task.h"
#include "systime/systime.h"
#include <string.h>

#define QUIET_US 1000u
typedef enum { IDLE, SEND, QUIET } uart_state_t;
static uart_state_t state;
static platform_uart_t tx_port, rx_port;
static uint8_t pending[UART_TASK_MAX];
static size_t length, sent;
static uint64_t quiet_since;
static uart_task_callback_t done;

bool uart_task_busy(void)
{
    return state != IDLE;
}

bool uart_task_start(platform_uart_t tx, platform_uart_t rx, const uint8_t *data,
                     size_t size, uart_task_callback_t on_done)
{
    if (uart_task_busy() || !data || !on_done || size > sizeof(pending))
        return false;
    platform_uart_clear(rx);
    memcpy(pending, data, size);
    length = size;
    sent = 0;
    tx_port = tx;
    rx_port = rx;
    done = on_done;
    state = SEND;
    return true;
}

void uart_task_handle(void)
{
    if (state == SEND) {
        while (sent < length && platform_uart_put(tx_port, pending[sent]))
            ++sent;
        if (sent == length && !platform_uart_busy(tx_port)) {
            quiet_since = systime_us();
            state = QUIET;
        }
    } else if (state == QUIET && systime_us() - quiet_since >= QUIET_US) {
        uint8_t received[UART_TASK_MAX];
        size_t n = platform_uart_read(rx_port, received, sizeof(received));
        uint32_t errors = platform_uart_errors(rx_port);
        state = IDLE;
        done(received, n, errors);
    }
}
