#include "weather/weather.h"

#include "bme280-driver.h"

static weather_sample_t to_weather_sample(const bme280_sample_t *raw)
{
    bool negative = raw->temperature_centi_c < 0;
    uint32_t centi = (uint32_t)raw->temperature_centi_c;
    uint32_t deci = ((negative ? 0u - centi : centi) + 5u) / 10u;

    return (weather_sample_t){
        .temperature_deci_c = negative ? -(int32_t)deci : (int32_t)deci,
        .pressure_mm_hg = (raw->pressure_pa * 1000u + 66661u) / 133322u,
        .humidity_deci_pct = raw->humidity_milli_pct / 100u + (raw->humidity_milli_pct % 100u >= 50u),
    };
}

static bme280_t *device;
static weather_sample_t latest;
static bool initialized;
static bool available;

void weather_init(struct bme280 *sensor)
{
    device = sensor;
    initialized = false;
    available = false;
}

void weather_poll(void)
{
    if (!initialized)
        initialized = bme280_init(device) == BME280_OK;

    bme280_sample_t raw;
    available = initialized && bme280_measure(device, &raw) == BME280_OK;
    if (available)
        latest = to_weather_sample(&raw);
    else
        initialized = false;
}

const weather_sample_t *weather_latest(void)
{
    return available ? &latest : NULL;
}
