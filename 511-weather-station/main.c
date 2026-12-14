#include "api-callbacks.h"
#include "clock/clock.h"
#include "middleware/middleware.h"
#include "platform/platform.h"
#include "stdio-text-protocol/stdio-text-protocol.h"
#include "ui/ui.h"
#include "weather/weather.h"

#include <string.h>

static void refresh_clock(const ui_t *screen)
{
    static char previous_date[24];
    static char previous_time[9];
    clock_datetime_t now;
    if (!clock_get(&now))
        return;

    char date[24], time[9];
    clock_format(&now, date, sizeof date, time, sizeof time);
    if ((strcmp(date, previous_date) != 0 || strcmp(time, previous_time) != 0) &&
        ui_draw_clock(screen, date, time)) {
        strcpy(previous_date, date);
        strcpy(previous_time, time);
    }
}

int main(void)
{
    pif_t *platform = platform_init();
    middleware_t *devices = middleware_init(platform);
    weather_init(&devices->sensor);
    clock_init(&platform->time);
    stdio_text_protocol_init();

    ui_t screen;
    bool screen_ready = ui_init(&screen, &devices->display, "CatMadeOfBread");
    uint64_t next_measurement = 0;
    uint64_t next_clock_update = 0;
    for (;;) {
        weather_api_poll();
        uint64_t now = platform->time.now_ms(platform->time.context);
        if (now >= next_measurement) {
            next_measurement = now + 1000;
            weather_poll();
            if (screen_ready)
                ui_draw_measurements(&screen, weather_latest());
        }
        if (screen_ready && now >= next_clock_update) {
            next_clock_update = now + 100;
            refresh_clock(&screen);
        }
    }
}
