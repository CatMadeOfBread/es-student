#include "platform.h"

#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "pico/stdlib.h"

#include <string.h>

#define PLATFORM_MISO_PIN 16
#define PLATFORM_CS_PIN 17
#define PLATFORM_SCK_PIN 18
#define PLATFORM_MOSI_PIN 19
#define PLATFORM_DC_PIN 20
#define PLATFORM_RESET_PIN 21
#define PLATFORM_BACKLIGHT_PIN 22
#define PLATFORM_SPI_HZ 10000000

enum {
    BME280_ADDRESS = 0x76,
    I2C_TIMEOUT_US = 30000,
    I2C_SDA_PIN = 8,
    I2C_SCL_PIN = 9
};

typedef enum
{
    PLATFORM_GPIO_PULL_DISABLE = 0,
    PLATFORM_GPIO_PULL_UP = 1,
    PLATFORM_GPIO_PULL_DOWN = 2,
} platform_gpio_pull_t;

typedef struct
{
    uint pin;
    int dir;
    bool init_level;
    platform_gpio_pull_t pull;
} platform_gpio_t;

typedef struct
{
    platform_gpio_t cs;
    platform_gpio_t dc;
    platform_gpio_t reset;
    platform_gpio_t backlight;
} platform_t;

static pif_t pif = {0};
static platform_t platform = {0};

static void platform_gpio_set(void *context, bool high);
static bool platform_gpio_get(void *context);

static bool platform_init_gpio(gpio_pif_t *gpio_pif, platform_gpio_t *gpio,
                               uint pin, int dir, bool init_level,
                               platform_gpio_pull_t pull)
{
    if (pin >= NUM_BANK0_GPIOS)
        return false;

    *gpio = (platform_gpio_t){
        .pin = pin,
        .dir = dir,
        .init_level = init_level,
        .pull = pull,
    };

    gpio_init(pin);
    gpio_set_pulls(pin, pull == PLATFORM_GPIO_PULL_UP, pull == PLATFORM_GPIO_PULL_DOWN);
    if (dir == GPIO_OUT)
        gpio_put(pin, init_level);
    gpio_set_dir(pin, dir);

    gpio_pif->context = gpio;
    gpio_pif->get = platform_gpio_get;
    gpio_pif->set = platform_gpio_set;

    return true;
}

static void platform_gpio_set(void *context, bool high)
{
    if (context == NULL)
        return;

    const platform_gpio_t *gpio = context;
    gpio_put(gpio->pin, high);
}

static bool platform_gpio_get(void *context)
{
    if (context == NULL)
        return false;

    const platform_gpio_t *gpio = context;
    return gpio_get(gpio->pin);
}

static void platform_delay_ms(void *context, uint32_t ms)
{
    (void)context;
    sleep_ms(ms);
}

static uint64_t platform_now_ms(void *context)
{
    (void)context;
    return time_us_64() / 1000u;
}

static size_t platform_spi_read(void *context, uint8_t *buffer, size_t length)
{
    return (size_t)spi_read_blocking(context, 0, buffer, length);
}

static size_t platform_spi_write(void *context, const uint8_t *data, size_t size)
{
    return (size_t)spi_write_blocking(context, data, size);
}

static uint64_t platform_now_us(void *context)
{
    (void)context;
    return time_us_64();
}

static bool platform_read_regs(void *context, uint8_t reg, uint8_t *dest, size_t count)
{
    i2c_inst_t *bus = context;
    absolute_time_t deadline = make_timeout_time_us(I2C_TIMEOUT_US);
    return i2c_write_blocking_until(bus, BME280_ADDRESS, &reg, 1, true, deadline) == 1
        && i2c_read_blocking_until(bus, BME280_ADDRESS, dest, count, false, deadline) == (int)count;
}

static bool platform_write_regs(void *context, uint8_t reg, const uint8_t *src, size_t count)
{
    uint8_t packet[257] = {reg};
    if (src == NULL || count == 0 || count > sizeof packet - 1)
        return false;
    memcpy(packet + 1, src, count);
    return i2c_write_timeout_us(context, BME280_ADDRESS, packet, count + 1, false,
                                I2C_TIMEOUT_US) == (int)(count + 1);
}

pif_t *platform_init(void)
{
    i2c_init(i2c0, 100000);
    gpio_set_function(I2C_SDA_PIN, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_PIN, GPIO_FUNC_I2C);
    pif.i2c = (i2c_pif_t){
        .context = i2c0, .read = platform_read_regs, .write = platform_write_regs,
    };
    pif.now_us = platform_now_us;

    spi_init(spi0, PLATFORM_SPI_HZ);
    gpio_set_function(PLATFORM_MISO_PIN, GPIO_FUNC_SPI);
    gpio_set_function(PLATFORM_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(PLATFORM_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_pull_down(PLATFORM_MISO_PIN);

    pif.spi.context = spi0;
    pif.spi.read = platform_spi_read;
    pif.spi.write = platform_spi_write;

    platform_init_gpio(&pif.cs, &platform.cs, PLATFORM_CS_PIN, GPIO_OUT, true, PLATFORM_GPIO_PULL_DISABLE);
    platform_init_gpio(&pif.dc, &platform.dc, PLATFORM_DC_PIN, GPIO_OUT, false, PLATFORM_GPIO_PULL_DISABLE);
    platform_init_gpio(&pif.reset, &platform.reset, PLATFORM_RESET_PIN, GPIO_OUT, true, PLATFORM_GPIO_PULL_DISABLE);
    platform_init_gpio(&pif.backlight, &platform.backlight, PLATFORM_BACKLIGHT_PIN, GPIO_OUT, false, PLATFORM_GPIO_PULL_DISABLE);

    pif.time.delay_ms = platform_delay_ms;
    pif.time.now_ms = platform_now_ms;

    stdio_init_all();

    return &pif;
}
