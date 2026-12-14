#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    int32_t temperature_deci_c;
    uint32_t pressure_mm_hg;
    uint32_t humidity_deci_pct;
} weather_sample_t;

struct bme280;

void weather_init(struct bme280 *sensor);
void weather_poll(void);
const weather_sample_t *weather_latest(void);
