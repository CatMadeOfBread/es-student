#include "ili9341/ili9341-bus.h"

void ili9341_bus_end(const ili9341_bus_t *b)
{
    b->cs->set(b->cs->context, true);
}

bool ili9341_bus_write_data(const ili9341_bus_t *b, const uint8_t *data, size_t n)
{
    return n == 0 || (data && b->spi->write(b->spi->context, data, n) == n);
}

static bool begin(const ili9341_bus_t *b, uint8_t cmd)
{
    b->cs->set(b->cs->context, false);
    b->dc->set(b->dc->context, false);
    if (ili9341_bus_write_data(b, &cmd, 1)) return true;
    ili9341_bus_end(b);
    return false;
}

bool ili9341_bus_begin_write(const ili9341_bus_t *b, uint8_t cmd)
{
    if (!begin(b, cmd)) return false;
    b->dc->set(b->dc->context, true);
    return true;
}

bool ili9341_bus_write_command(const ili9341_bus_t *b, uint8_t cmd,
                               const uint8_t *data, size_t n)
{
    if (!(n ? ili9341_bus_begin_write(b, cmd) : begin(b, cmd))) return false;
    const bool ok = ili9341_bus_write_data(b, data, n);
    ili9341_bus_end(b);
    return ok;
}

bool ili9341_bus_read_command(const ili9341_bus_t *b, uint8_t cmd,
                              uint8_t *data, size_t n)
{
    if (!data || !n || !ili9341_bus_begin_write(b, cmd)) return false;
    const bool ok = b->spi->read(b->spi->context, data, n) == n;
    ili9341_bus_end(b);
    return ok;
}
