#include "platform/platform.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include <stdio.h>

void platform_init(void)
{
    stdio_init_all();
    i2c_init(i2c0, 100000);
    gpio_set_function(8, GPIO_FUNC_I2C);
    gpio_set_function(9, GPIO_FUNC_I2C);
}

bool platform_bme_read(void *ctx, uint8_t reg, uint8_t *buf, size_t count)
{
    const platform_bme_bus_t *bus = ctx;
    const absolute_time_t until = make_timeout_time_us(30000);
    int sent = i2c_write_blocking_until(i2c0, bus->address, &reg, 1, true, until);
    return sent == 1 &&
        i2c_read_blocking_until(i2c0, bus->address, buf, count, false, until) == (int)count;
}

void platform_bme_log(void *ctx, const char *message)
{
    (void)ctx;
    puts(message);
}

bool platform_bme_write(void *ctx, uint8_t reg, const uint8_t *data, size_t count)
{
    if (!data || count == 0 || count > 256u - reg)
        return false;
    const platform_bme_bus_t *bus = ctx;
    uint8_t tx[257];
    tx[0] = reg;
    for (size_t i = 0; i < count; ++i)
        tx[i + 1] = data[i];
    return i2c_write_timeout_us(i2c0, bus->address, tx, count + 1, false, 30000)
        == (int)(count + 1);
}

uint64_t platform_bme_time_us(void *ctx)
{
    (void)ctx;
    return time_us_64();
}
