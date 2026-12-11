#include "pico/i2c_slave.h"
#include "pico/multicore.h"
#include "platform/platform.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "pico/time.h"
#include "pico/stdlib.h"

enum { SPI_CS_HOLD_US = 2 };
static const uint spi_cs_pins[PLATFORM_SPI_CS_COUNT] = {16, 5};

void platform_master_init(void)
{
    stdio_init_all();
    i2c_init(i2c0, 100000);
    gpio_disable_pulls(8);
    gpio_disable_pulls(9);
    gpio_set_function(8, GPIO_FUNC_I2C);
    gpio_set_function(9, GPIO_FUNC_I2C);

    for (unsigned cs = 0; cs < PLATFORM_SPI_CS_COUNT; ++cs) {
        const uint pin = spi_cs_pins[cs];
        gpio_init(pin);
        gpio_put(pin, true);
        gpio_set_dir(pin, GPIO_OUT);
    }

    spi_init(spi0, 100000);
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(2, GPIO_FUNC_SPI);
    gpio_set_function(3, GPIO_FUNC_SPI);
    gpio_set_function(4, GPIO_FUNC_SPI);
    gpio_pull_down(4);
}

bool platform_i2c_read(uint8_t addr, uint8_t reg, uint8_t *value)
{
    return i2c_write_timeout_us(i2c0, addr, &reg, 1, true, 10000) == 1 &&
           i2c_read_timeout_us(i2c0, addr, value, 1, false, 10000) == 1;
}

bool platform_i2c_write(uint8_t addr, uint8_t reg, uint8_t value)
{
    const uint8_t bytes[] = {reg, value};
    return i2c_write_timeout_us(i2c0, addr, bytes, 2, false, 10000) == 2;
}

static void spi_finish(uint pin)
{
    busy_wait_us_32(SPI_CS_HOLD_US);
    gpio_put(pin, true);
}

void platform_spi_write(uint8_t cs, uint8_t cmd, uint8_t value)
{
    const uint pin = spi_cs_pins[cs];
    const uint8_t frame[2] = {cmd, value};
    gpio_put(pin, false);
    spi_write_blocking(spi0, frame, sizeof frame);
    spi_finish(pin);
}

uint8_t platform_spi_read(uint8_t cs, uint8_t cmd, uint8_t pause_us)
{
    const uint pin = spi_cs_pins[cs];
    uint8_t reply = 0;
    gpio_put(pin, false);
    spi_write_blocking(spi0, &cmd, 1);
    if (pause_us) {
        busy_wait_us_32(pause_us);
    }
    spi_read_blocking(spi0, 0, &reply, 1);
    spi_finish(pin);
    return reply;
}

void platform_start_core1(void (*entry)(void))
{
    multicore_launch_core1(entry);
}

static platform_register_read_t read_selected;
static platform_register_write_t write_selected;
static uint8_t selected;
static enum { RX_REG, RX_VALUE, RX_IGNORE } phase;

static void on_slave_i2c(i2c_inst_t *bus, i2c_slave_event_t event)
{
    switch (event) {
    case I2C_SLAVE_RECEIVE:
        while (i2c_get_read_available(bus) != 0) {
            const uint8_t byte = i2c_read_byte_raw(bus);
            switch (phase) {
            case RX_REG:
                selected = byte;
                phase = RX_VALUE;
                break;
            case RX_VALUE:
                write_selected(selected, byte);
                phase = RX_IGNORE;
                break;
            case RX_IGNORE:
                break;
            }
        }
        break;
    case I2C_SLAVE_REQUEST:
        i2c_write_byte_raw(bus, read_selected(selected));
        break;
    case I2C_SLAVE_FINISH:
        phase = RX_REG;  // Keep the register selected across a repeated START.
        break;
    }
}

void platform_slave_init(uint8_t address, platform_register_read_t read,
                         platform_register_write_t write)
{
    const uint led_pin = PICO_DEFAULT_LED_PIN;
    gpio_init(led_pin);
    gpio_put(led_pin, false);
    gpio_set_dir(led_pin, GPIO_OUT);

    read_selected = read;
    write_selected = write;
    i2c_init(i2c1, 100000);
    for (uint pin = 6; pin <= 7; ++pin) {
        gpio_disable_pulls(pin);
        gpio_set_function(pin, GPIO_FUNC_I2C);
    }
    i2c_slave_init(i2c1, address, on_slave_i2c);

    gpio_pull_up(13);
    platform_spi_slave_reset();
    for (uint pin = 10; pin <= 13; ++pin) {
        gpio_set_function(pin, GPIO_FUNC_SPI);
    }
}

void platform_led_set(bool on)
{
    gpio_put(PICO_DEFAULT_LED_PIN, on);
}

void platform_spi_slave_reset(void)
{
    spi_init(spi1, 100000);
    spi_set_format(spi1, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    spi_set_slave(spi1, true);
    platform_spi_slave_reply(0);
}

bool platform_spi_slave_selected(void)
{
    return gpio_get(13) == 0;
}

bool platform_spi_slave_receive(uint8_t *byte)
{
    if (!spi_is_readable(spi1)) {
        return false;
    }
    *byte = (uint8_t)spi_get_hw(spi1)->dr;
    return true;
}

void platform_spi_slave_reply(uint8_t byte)
{
    spi_get_hw(spi1)->dr = byte;
}
