#include "logic/slave/slave.h"
#include "api/api.h"
#include "platform/platform.h"
#include "stdio-text-protocol/stdio-text-protocol.h"

static void slave_core(void)
{
    slave_device_init();
    while (1) {
        slave_device_handle();
    }
}

int main(void)
{
    platform_master_init();
    stdio_text_protocol_init();
    platform_start_core1(slave_core);
    while (1) {
        const command_t *cmd = stdio_text_protocol_handle();
        if (cmd)
            api_handle(cmd);
    }
}
