#pragma once

#include "bme280-driver.h"

void sensor_start(void);
bme280_status_t sensor_measure(bme280_sample_t *sample);
