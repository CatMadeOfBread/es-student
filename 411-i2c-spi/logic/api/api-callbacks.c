#include "api/api-commands.h"
#include "platform/platform.h"
#include <stdio.h>
#include <string.h>

static int nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool byte_arg(const char *s, uint8_t *out)
{
    if (strlen(s) != 4 || s[0] != '0' || s[1] != 'x')
        return false;
    int hi = nibble(s[2]), lo = nibble(s[3]);
    if (hi < 0 || lo < 0)
        return false;
    *out = (uint8_t)(hi * 16 + lo);
    return true;
}

static bool address_arg(const char *s, uint8_t *out)
{
    return byte_arg(s, out) && *out >= 0x08 && *out <= 0x77;
}

static void cmd_read(const command_t *cmd)
{
    uint8_t addr, reg, value;
    if (cmd->argc != 2 || !address_arg(cmd->argv[0], &addr) ||
        !byte_arg(cmd->argv[1], &reg)) {
        puts("error: usage i2c_read_reg <address> <register>");
        return;
    }
    if (!platform_i2c_read(addr, reg, &value)) {
        puts("error: i2c transfer");
        return;
    }
    printf("i2c: addr 0x%02X reg 0x%02X value 0x%02X\n",
           (unsigned)addr, (unsigned)reg, (unsigned)value);
}

static void cmd_write(const command_t *cmd)
{
    uint8_t addr, reg, value;
    if (cmd->argc != 3 || !address_arg(cmd->argv[0], &addr) ||
        !byte_arg(cmd->argv[1], &reg) || !byte_arg(cmd->argv[2], &value)) {
        puts("error: usage i2c_write_reg <address> <register> <value>");
        return;
    }
    if (!platform_i2c_write(addr, reg, value)) {
        puts("error: i2c transfer");
        return;
    }
    printf("i2c: addr 0x%02X reg 0x%02X sent 0x%02X\n",
           (unsigned)addr, (unsigned)reg, (unsigned)value);
}

static bool spi_byte_arg(const char *arg, uint8_t *value)
{
    if (!byte_arg(arg, value)) {
        return false;
    }
    for (const char *p = arg + 2; *p; ++p) {
        if (*p >= 'a' && *p <= 'f') {
            return false;
        }
    }
    return true;
}

static bool spi_cs_arg(const char *arg, uint8_t *cs)
{
    return spi_byte_arg(arg, cs) && *cs < PLATFORM_SPI_CS_COUNT;
}

static void cmd_spi_write(const command_t *c)
{
    uint8_t cs, cmd, value;
    if (c->argc != 3 || !spi_cs_arg(c->argv[0], &cs) ||
        !spi_byte_arg(c->argv[1], &cmd) || !spi_byte_arg(c->argv[2], &value)) {
        puts("error: usage spi_write <cs> <command> <value>");
        return;
    }
    platform_spi_write(cs, cmd, value);
    printf("spi: cs 0x%02X command 0x%02X sent 0x%02X\n", cs, cmd, value);
}

static void cmd_spi_read(const command_t *c)
{
    uint8_t cs, cmd, pause = 0;
    if ((c->argc != 2 && c->argc != 3) || !spi_cs_arg(c->argv[0], &cs) ||
        !spi_byte_arg(c->argv[1], &cmd) ||
        (c->argc == 3 && !spi_byte_arg(c->argv[2], &pause))) {
        puts("error: usage spi_read <cs> <command> [pause_us]");
        return;
    }
    const uint8_t value = platform_spi_read(cs, cmd, pause);
    printf("spi: cs 0x%02X command 0x%02X value 0x%02X\n", cs, cmd, value);
}

const api_command_t api_commands[] = {
    {"spi_write", "<cs> <command> <value>", cmd_spi_write},
    {"spi_read", "<cs> <command> [pause_us]", cmd_spi_read},
    {"i2c_write_reg", "<address> <register> <value>", cmd_write},
    {"i2c_read_reg", "<address> <register>", cmd_read},
};
const uint32_t api_command_count = sizeof(api_commands) / sizeof(api_commands[0]);
