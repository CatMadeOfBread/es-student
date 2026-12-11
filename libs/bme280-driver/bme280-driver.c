#include "bme280-driver.h"
#include "bme280-regs.h"

static bme280_status_t initialized(const bme280_t *s)
{
    if (!s)
        return BME280_BAD_ARGUMENT;
    return s->_init ? BME280_OK : BME280_NOT_INITIALIZED;
}

static bme280_status_t probe_id(bme280_t *s)
{
    uint8_t id;
    if (!s->read)
        return BME280_BAD_ARGUMENT;
    if (!s->read(s->interface, REG_ID, &id, sizeof id))
        return BME280_IO_ERROR;
    return id == CHIP_ID ? BME280_OK : BME280_WRONG_DEVICE;
}

enum { RESET_SETTLE_US = 2000, READY_LIMIT_US = 20000 };

static bool write_byte(bme280_t *s, uint8_t reg, uint8_t value)
{
    return s->write(s->interface, reg, &value, 1);
}

static bme280_status_t wait_ready(bme280_t *s, bool reset)
{
    const uint64_t start = s->time_us(s->interface);
    if (reset) {
        while (s->time_us(s->interface) - start < RESET_SETTLE_US) {}
    }
    while (s->time_us(s->interface) - start < READY_LIMIT_US) {
        uint8_t state[2] = {0, 0};
        if (!s->read(s->interface, REG_STATUS, state, reset ? 1u : 2u)) {
            return BME280_IO_ERROR;
        }
        if (reset ? !(state[0] & NVM_BUSY)
                  : !(state[0] & MEAS_BUSY) && !(state[1] & MODE_MASK)) {
            return BME280_OK;
        }
    }
    if (!reset && s->log) {
        s->log(s->interface, "Истекло время ожидания измерения");
    }
    return BME280_TIMEOUT;
}

static uint16_t u16le(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static int16_t signed_bits(uint16_t v, uint16_t sign)
{
    return (int16_t)((int32_t)(v ^ sign) - sign);
}

static int16_t s16le(const uint8_t *p)
{
    return signed_bits(u16le(p), 0x8000);
}

static bool read_calibration(bme280_t *s, bme280_calibration_t *c)
{
    uint8_t tp[26], h[7];
    if (!s->read(s->interface, REG_CAL_TEMP_PRESS, tp, sizeof tp) ||
        !s->read(s->interface, REG_CAL_HUM, h, sizeof h)) {
        return false;
    }
    *c = (bme280_calibration_t){
        .dig_T1 = u16le(tp),       .dig_T2 = s16le(tp + 2),  .dig_T3 = s16le(tp + 4),
        .dig_P1 = u16le(tp + 6),   .dig_P2 = s16le(tp + 8),  .dig_P3 = s16le(tp + 10),
        .dig_P4 = s16le(tp + 12),  .dig_P5 = s16le(tp + 14), .dig_P6 = s16le(tp + 16),
        .dig_P7 = s16le(tp + 18),  .dig_P8 = s16le(tp + 20), .dig_P9 = s16le(tp + 22),
        .dig_H1 = tp[25],         .dig_H2 = s16le(h),       .dig_H3 = h[2],
        .dig_H4 = signed_bits((uint16_t)(h[3] * 16u + (h[4] & 15u)), 0x800),
        .dig_H5 = signed_bits((uint16_t)(h[5] * 16u + (h[4] >> 4)), 0x800),
        .dig_H6 = (int8_t)signed_bits(h[6], 0x80),
    };
    return true;
}

bme280_status_t bme280_init(bme280_t *s)
{
    if (!s) return BME280_BAD_ARGUMENT;
    s->_init = false;
    s->ready = false;
    if (!s->read || !s->write || !s->time_us) return BME280_BAD_ARGUMENT;

    bme280_status_t status = probe_id(s);
    if (status != BME280_OK) {
        if (status == BME280_IO_ERROR && s->log) {
            s->log(s->interface, "Не удалось прочитать регистр ID");
        }
        return status;
    }
    if (!write_byte(s, REG_RESET, RESET_CODE)) return BME280_IO_ERROR;
    status = wait_ready(s, true);
    if (status != BME280_OK) return status;
    bme280_calibration_t calibration;
    if (!read_calibration(s, &calibration)) return BME280_IO_ERROR;
    if (!write_byte(s, REG_CONFIG, 0) ||
        !write_byte(s, REG_HUM_CTRL, HUM_X1) ||
        !write_byte(s, REG_MEAS_CTRL, TEMP_PRESS_X1)) {
        return BME280_IO_ERROR;
    }
    s->calibration = calibration;
    s->_init = true;
    s->ready = true;
    return BME280_OK;
}

bme280_status_t bme280_check_id(bme280_t *s)
{
    const bme280_status_t status = initialized(s);
    return status == BME280_OK ? probe_id(s) : status;
}

bme280_status_t bme280_read_reg(bme280_t *s, uint8_t reg, uint8_t *buf, size_t n)
{
    const bme280_status_t status = initialized(s);
    if (status != BME280_OK)
        return status;
    if (!s->read || !buf || !n || n > 256u - reg)
        return BME280_BAD_ARGUMENT;
    return s->read(s->interface, reg, buf, n) ? BME280_OK : BME280_IO_ERROR;
}

bme280_status_t bme280_write_reg(bme280_t *s, uint8_t reg, uint8_t value)
{
    const bme280_status_t status = initialized(s);
    if (status != BME280_OK) return status;
    if (!s->write) return BME280_BAD_ARGUMENT;
    s->ready = false;
    return write_byte(s, reg, value) ? BME280_OK : BME280_IO_ERROR;
}

static uint32_t adc20(const uint8_t *p)
{
    return (((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]) >> 4;
}

bme280_status_t bme280_measure_raw(bme280_t *s, bme280_raw_t *out)
{
    bme280_status_t status = initialized(s);
    if (status != BME280_OK) return status;
    if (!out || !s->ready || !s->read || !s->write || !s->time_us)
        return BME280_BAD_ARGUMENT;

    s->ready = false;
    if (!write_byte(s, REG_MEAS_CTRL, TEMP_PRESS_X1 | MODE_FORCED))
        return BME280_IO_ERROR;
    status = wait_ready(s, false);
    if (status != BME280_OK) return status;
    uint8_t sample[8];
    if (!s->read(s->interface, REG_DATA, sample, sizeof sample))
        return BME280_IO_ERROR;
    out->pressure = adc20(sample);
    out->temperature = adc20(sample + 3);
    out->humidity = (uint16_t)(256u * sample[6] + sample[7]);
    s->ready = true;
    return BME280_OK;
}

/* Bosch fixed-point compensation, using a fine temperature shared by P and H. */
static int32_t fine_temperature(uint32_t adc, const bme280_calibration_t *c)
{
    int64_t x = (int64_t)(adc >> 3) - 2 * c->dig_T1;
    int64_t y = (int64_t)(adc >> 4) - c->dig_T1;
    return (int32_t)(((x * c->dig_T2) >> 11) +
                     ((((y * y) >> 12) * c->dig_T3) >> 14));
}

static uint32_t pressure_pa(uint32_t adc, int32_t fine, const bme280_calibration_t *c)
{
    const int64_t x = (int64_t)fine - 128000;
    const int64_t xx = x * x;
    const int64_t offset = xx * c->dig_P6 + x * c->dig_P5 * 131072LL
                           + c->dig_P4 * 34359738368LL;
    int64_t gain = ((xx * c->dig_P3) >> 8) + x * c->dig_P2 * 4096LL;
    gain = (((1LL << 47) + gain) * c->dig_P1) >> 33;
    if (gain == 0) return 0;
    int64_t p = (((1048576LL - adc) * 2147483648LL - offset) * 3125) / gain;
    const int64_t p13 = p >> 13;
    p += ((c->dig_P9 * p13 * p13) >> 25) + ((c->dig_P8 * p) >> 19);
    const int64_t q8 = (p >> 8) + c->dig_P7 * 16;
    return q8 <= 0 ? 0u : (uint32_t)((q8 + 128) / 256);
}

static uint32_t humidity_milli(uint16_t adc, int32_t fine, const bme280_calibration_t *c)
{
    const int64_t x = (int64_t)fine - 76800;
    const int64_t left = (adc * 16384LL - c->dig_H4 * 1048576LL
                          - c->dig_H5 * x + 16384) >> 15;
    int64_t right = (((x * c->dig_H6) >> 10) *
                    (((x * c->dig_H3) >> 11) + 32768)) >> 10;
    right = ((right + 2097152) * c->dig_H2 + 8192) >> 14;
    int64_t h = left * right;
    const int64_t h15 = h >> 15;
    h -= ((((h15 * h15) >> 7) * c->dig_H1) >> 4);
    if (h <= 0) return 0;
    if (h >= (100LL << 22)) return 100000;
    return (uint32_t)(((h >> 12) * 1000 + 512) / 1024);
}

bme280_status_t bme280_measure(bme280_t *s, bme280_sample_t *out)
{
    bme280_status_t status = initialized(s);
    if (status != BME280_OK) return status;
    if (!out) return BME280_BAD_ARGUMENT;
    bme280_raw_t raw;
    status = bme280_measure_raw(s, &raw);
    if (status != BME280_OK) return status;
    const int32_t fine = fine_temperature(raw.temperature, &s->calibration);
    *out = (bme280_sample_t){
        .temperature_centi_c = (fine * 5 + 128) >> 8,
        .pressure_pa = pressure_pa(raw.pressure, fine, &s->calibration),
        .humidity_milli_pct = humidity_milli(raw.humidity, fine, &s->calibration),
    };
    return BME280_OK;
}
