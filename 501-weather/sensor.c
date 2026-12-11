#include "sensor.h"
#include "hardware/i2c.h"
#include "pico/stdlib.h"
#include <string.h>

enum { ADDRESS = 0x76, TIMEOUT_US = 30000 };

static uint64_t now_us(void *ctx)
{
    (void)ctx;
    return time_us_64();
}

static bool read_regs(void *ctx, uint8_t reg, uint8_t *dest, size_t count)
{
    (void)ctx;
    absolute_time_t deadline = make_timeout_time_us(TIMEOUT_US);
    return i2c_write_blocking_until(i2c0, ADDRESS, &reg, 1, true, deadline) == 1
        && i2c_read_blocking_until(i2c0, ADDRESS, dest, count, false, deadline) == (int)count;
}

static bool write_regs(void *ctx, uint8_t reg, const uint8_t *src, size_t count)
{
    (void)ctx;
    uint8_t packet[257] = {reg};
    if (!src || count == 0 || count > sizeof packet - 1)
        return false;
    memcpy(packet + 1, src, count);
    return i2c_write_timeout_us(i2c0, ADDRESS, packet, count + 1, false, TIMEOUT_US)
        == (int)(count + 1);
}

static bme280_t sensor = {
    .read = read_regs,
    .write = write_regs,
    .time_us = now_us,
};
static bool initialized;

void sensor_start(void)
{
    i2c_init(i2c0, 100000);
    gpio_set_function(8, GPIO_FUNC_I2C);
    gpio_set_function(9, GPIO_FUNC_I2C);
}

bme280_status_t sensor_measure(bme280_sample_t *sample)
{
    if (!initialized) {
        bme280_status_t rc = bme280_init(&sensor);
        if (rc != BME280_OK)
            return rc;
        initialized = true;
    }
    bme280_status_t rc = bme280_measure(&sensor, sample);
    if (rc != BME280_OK)
        initialized = false;
    return rc;
}
