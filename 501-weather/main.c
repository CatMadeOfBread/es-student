#include "sensor.h"
#include "platform/platform.h"
#include "middleware/middleware.h"
#include "display/display.h"
#include "display/display-text.h"
#include "pico/stdlib.h"
#include <stdio.h>

static void row(const display_mif_t *lcd, uint16_t y, uint32_t color, const char *text)
{
    char padded[31];
    snprintf(padded, sizeof padded, "%-30.30s", text);
    disp_text(lcd, 12, y, color, 0x101820, padded);
}

int main(void)
{
    middleware_t *mw = middleware_init(platform_init());
    const display_mif_t *lcd = &mw->display;
    sensor_start();
    display_screen(lcd, 0x101820);
    row(lcd, 26, 0x89D9FF, "ROOM WEATHER");
    absolute_time_t next = get_absolute_time();

    for (;;) {
        bme280_sample_t sample;
        bme280_status_t rc = sensor_measure(&sample);
        if (rc == BME280_OK) {
            char t[31], p[31], h[31];
            long tc = sample.temperature_centi_c;
            long mag = tc < 0 ? -tc : tc;
            unsigned long pa = sample.pressure_pa;
            unsigned long rh = sample.humidity_milli_pct;
            snprintf(t, sizeof t, "TEMP  %s%ld.%02ld C",
                     tc < 0 ? "-" : "", mag / 100, mag % 100);
            snprintf(p, sizeof p, "PRES  %lu.%02lu hPa", pa / 100, pa % 100);
            snprintf(h, sizeof h, "HUM   %lu.%lu %%RH", rh / 1000, (rh % 1000) / 100);
            row(lcd, 72, 0xFFFFFF, t);
            row(lcd, 104, 0xFFFFFF, p);
            row(lcd, 136, 0xFFFFFF, h);
            row(lcd, 184, 0x8AED9C, "BME280 OK");
            printf("%s | %s | %s\n", t, p, h);
        } else {
            row(lcd, 72, 0xFFFFFF, "TEMP  --");
            row(lcd, 104, 0xFFFFFF, "PRES  --");
            row(lcd, 136, 0xFFFFFF, "HUM   --");
            row(lcd, 184, 0xFF906A, "BME280 ERROR - RETRY");
            printf("BME280 ERROR %d\n", (int)rc);
        }
        next = delayed_by_ms(next, 1000);
        if (time_reached(next))
            next = delayed_by_ms(get_absolute_time(), 1000);
        sleep_until(next);
    }
}
