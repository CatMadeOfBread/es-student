#include "platform/platform.h"

#include "pico/stdlib.h"
#include "hardware/adc.h"
#include "hardware/uart.h"
#include "hardware/regs/uart.h"
#include "hardware/irq.h"
#include "hardware/dma.h"

static int block_channel;
static uint16_t block_samples[PLATFORM_BLOCK_MAX];
static bool block_active;
static volatile bool block_ready;
static uint32_t block_start_us;
static volatile uint32_t block_end_us;

static void on_block_done(void)
{
    dma_channel_acknowledge_irq1(block_channel);
    adc_run(false);
    block_end_us = time_us_32();
    block_ready = true;
}

bool platform_block_start(uint32_t count)
{
    if (block_active || count == 0 || count > PLATFORM_BLOCK_MAX)
        return false;
    adc_select_input(0);
    adc_fifo_drain();
    adc_fifo_setup(true, true, 1, false, false);
    adc_set_clkdiv(0);
    dma_channel_config cfg = dma_channel_get_default_config(block_channel);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);
    block_ready = false;
    block_active = true;
    dma_channel_configure(block_channel, &cfg, block_samples, &adc_hw->fifo, count, true);
    block_start_us = time_us_32();
    adc_run(true);
    return true;
}

bool platform_block_done(void)
{
    if (!block_ready)
        return false;
    adc_fifo_drain();
    adc_fifo_setup(false, false, 0, false, false);
    block_ready = false;
    block_active = false;
    return true;
}

const uint16_t *platform_block_samples(void)
{
    return block_samples;
}

uint32_t platform_block_time_us(void)
{
    return block_end_us - block_start_us;
}
#include "hardware/sync.h"

#define RX_BUFFER_SIZE 128u
static volatile uint8_t rx_buffer[RX_BUFFER_SIZE];
static volatile size_t rx_count;

static void on_uart0_rx(void)
{
    while (uart_is_readable(uart0)) {
        const uint8_t byte = (uint8_t)uart_get_hw(uart0)->dr;
        if (rx_count < RX_BUFFER_SIZE)
            rx_buffer[rx_count++] = byte;
    }
}

void platform_uart_rx_irq_set(bool on)
{
    uart_set_irqs_enabled(uart0, on, false);
}

#define UART0_TX_PIN 0
#define UART0_RX_PIN 1
#define UART1_TX_PIN 8
#define UART1_RX_PIN 9
#define UART_BAUD 115200

static uart_inst_t *uart_of(platform_uart_t uart)
{
    return uart == PLATFORM_UART0 ? uart0 : uart1;
}

uint32_t platform_uart_baud_set(platform_uart_t uart, uint32_t baud)
{
    return uart_set_baudrate(uart_of(uart), baud);
}

void platform_uart_parity_set(platform_uart_t uart, platform_parity_t parity)
{
    static const uart_parity_t values[] = {
        UART_PARITY_NONE, UART_PARITY_EVEN, UART_PARITY_ODD
    };
    uart_set_format(uart_of(uart), 8, 1, values[parity]);
}

void platform_uart_loop_set(bool internal)
{
    if (internal) {
        gpio_set_function(UART0_TX_PIN, GPIO_FUNC_NULL);
        gpio_set_function(UART0_RX_PIN, GPIO_FUNC_NULL);
        hw_set_bits(&uart_get_hw(uart0)->cr, UART_UARTCR_LBE_BITS);
    } else {
        hw_clear_bits(&uart_get_hw(uart0)->cr, UART_UARTCR_LBE_BITS);
        gpio_set_function(UART0_TX_PIN, GPIO_FUNC_UART);
        gpio_set_function(UART0_RX_PIN, GPIO_FUNC_UART);
    }
}

void platform_uart_clear(platform_uart_t uart)
{
    uart_inst_t *u = uart_of(uart);
    for (size_t i = 0; i < 32 && uart_is_readable(u); ++i)
        (void)uart_get_hw(u)->dr;
    uart_get_hw(u)->rsr = 0;
    if (uart == PLATFORM_UART0)
        rx_count = 0;
}

bool platform_uart_put(platform_uart_t uart, uint8_t byte)
{
    uart_inst_t *u = uart_of(uart);
    if (!uart_is_writable(u))
        return false;
    uart_get_hw(u)->dr = byte;
    return true;
}

bool platform_uart_busy(platform_uart_t uart)
{
    return (uart_get_hw(uart_of(uart))->fr & UART_UARTFR_BUSY_BITS) != 0;
}

size_t platform_uart_read(platform_uart_t uart, uint8_t *data, size_t size)
{
    uart_inst_t *u = uart_of(uart);
    size_t n = 0;
    if (uart == PLATFORM_UART0) {
        const uint32_t saved = save_and_disable_interrupts();
        const size_t count = rx_count;
        const size_t take = count < size ? count : size;
        for (; n < take; ++n)
            data[n] = rx_buffer[n];
        for (size_t i = take; i < count; ++i)
            rx_buffer[i - take] = rx_buffer[i];
        rx_count = count - take;
        while (n < size && uart_is_readable(u))
            data[n++] = (uint8_t)uart_get_hw(u)->dr;
        restore_interrupts(saved);
        return n;
    }
    while (n < size && uart_is_readable(u))
        data[n++] = (uint8_t)uart_get_hw(u)->dr;
    return n;
}

uint32_t platform_uart_errors(platform_uart_t uart)
{
    return uart_get_hw(uart_of(uart))->rsr & 0x0fu;
}

#define LINE_PIN 22
#define LINE_ADC_PIN 26

void platform_line_set(platform_line_mode_t mode, bool high)
{
    if (mode == PLATFORM_LINE_PUSH_PULL) {
        gpio_disable_pulls(LINE_PIN);
        gpio_put(LINE_PIN, high);
        gpio_set_dir(LINE_PIN, GPIO_OUT);
    } else {
        gpio_pull_up(LINE_PIN);
        gpio_put(LINE_PIN, false);
        gpio_set_dir(LINE_PIN, high ? GPIO_IN : GPIO_OUT);
    }
}

float platform_voltage_read(void)
{
    adc_select_input(0);
    return adc_read() * (3.3f / 4096.0f);
}

#define LED_PIN 25
#define BUTTON_PIN 15

void platform_init(void)
{
    stdio_init_all();

    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, false);

    gpio_init(BUTTON_PIN);
    gpio_set_dir(BUTTON_PIN, GPIO_IN);
    gpio_pull_up(BUTTON_PIN);

    adc_init();
    adc_gpio_init(LINE_ADC_PIN);
    gpio_init(LINE_PIN);
    platform_line_set(PLATFORM_LINE_PUSH_PULL, false);

    uart_init(uart0, UART_BAUD);
    uart_set_format(uart0, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(uart0, true);
    platform_uart_loop_set(false);

    uart_init(uart1, UART_BAUD);
    uart_set_format(uart1, 8, 1, UART_PARITY_NONE);
    uart_set_fifo_enabled(uart1, true);
    gpio_set_function(UART1_TX_PIN, GPIO_FUNC_UART);
    gpio_set_function(UART1_RX_PIN, GPIO_FUNC_UART);

    platform_uart_rx_irq_set(false);
    irq_set_exclusive_handler(UART0_IRQ, on_uart0_rx);
    irq_set_enabled(UART0_IRQ, true);

    block_channel = dma_claim_unused_channel(true);
    irq_set_exclusive_handler(DMA_IRQ_1, on_block_done);
    dma_channel_set_irq1_enabled(block_channel, true);
    irq_set_enabled(DMA_IRQ_1, true);
}

void platform_led_set(bool on)
{
    gpio_put(LED_PIN, on);
}

bool platform_button_read(void)
{
    // Кнопка замыкает GP15 на землю.
    return gpio_get(BUTTON_PIN) == 0;
}
