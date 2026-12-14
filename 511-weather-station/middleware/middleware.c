#include "middleware.h"

static middleware_t middleware = {0};

middleware_t *middleware_init(pif_t *pif)
{
    middleware.sensor = (bme280_t){
        .interface = pif->i2c.context,
        .read = pif->i2c.read,
        .write = pif->i2c.write,
        .time_us = pif->now_us,
    };

    ili9341_init(&middleware.ili9341, &middleware.display, &pif->spi, &pif->cs, &pif->dc,
                 &pif->reset, &pif->backlight, &pif->time);

    ili9341_start(&middleware.ili9341);

    return &middleware;
}
