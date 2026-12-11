#include "slave.h"
#include "../../platform/platform.h"

#include <stdatomic.h>

static _Atomic uint8_t led_state;

static uint8_t read_register(uint8_t reg)
{
    return reg == SLAVE_REG_STATE
        ? atomic_load_explicit(&led_state, memory_order_relaxed)
        : 0xFF;
}

static void write_register(uint8_t reg, uint8_t value)
{
    switch (reg) {
    case SLAVE_REG_CMD:
        if (value != 'e' && value != 'd') {
            return;
        }
        value = (value == 'e');
        break;
    case SLAVE_REG_STATE:
        if (value > 1) {
            return;
        }
        break;
    default:
        return;
    }
    atomic_store_explicit(&led_state, value, memory_order_relaxed);
}

void slave_device_init(void)
{
    platform_slave_init(SLAVE_I2C_ADDRESS, read_register, write_register);
}

static enum { WAIT_COMMAND, WAIT_DATA, FRAME_DONE } spi_phase;
static uint8_t spi_reg;
static bool spi_is_read;

static void accept_spi_byte(uint8_t byte)
{
    if (spi_phase == WAIT_COMMAND) {
        spi_reg = byte & 0x7Fu;
        spi_is_read = (byte & 0x80u) != 0;
        if (spi_is_read) {
            platform_spi_slave_reply(read_register(spi_reg));
        } else {
            platform_spi_slave_reply(0);
        }
        spi_phase = WAIT_DATA;
    } else if (spi_phase == WAIT_DATA) {
        if (!spi_is_read) {
            write_register(spi_reg, byte);
        }
        spi_phase = FRAME_DONE;
    }
}

void slave_device_handle(void)
{
    uint8_t byte;
    while (platform_spi_slave_receive(&byte)) {
        accept_spi_byte(byte);
    }
    if (spi_phase != WAIT_COMMAND && !platform_spi_slave_selected()) {
        platform_spi_slave_reset();
        spi_phase = WAIT_COMMAND;
    }
    platform_led_set(atomic_load_explicit(&led_state, memory_order_relaxed) != 0);
}
