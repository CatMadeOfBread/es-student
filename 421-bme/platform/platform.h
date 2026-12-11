#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { uint8_t address; } platform_bme_bus_t;

void platform_init(void);
bool platform_bme_read(void *ctx, uint8_t reg, uint8_t *buf, size_t count);
void platform_bme_log(void *ctx, const char *message);

bool platform_bme_write(void *ctx, uint8_t reg, const uint8_t *data, size_t count);
uint64_t platform_bme_time_us(void *ctx);
