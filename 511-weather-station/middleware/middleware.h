#pragma once

#include "interfaces/pif.h"
#include "bme280-driver.h"
#include "ili9341/ili9341-driver.h"

typedef struct
{
    bme280_t sensor;
    ili9341_driver_t ili9341;
    display_mif_t display;
} middleware_t;

middleware_t *middleware_init(pif_t *pif);
