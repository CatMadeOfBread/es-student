#include "logic.h"
#include "api/api.h"
#include "platform/platform.h"
#include "stdio-text-protocol/stdio-text-protocol.h"

int main(void)
{
    platform_init();
    stdio_text_protocol_init();
    while (1) {
        const command_t *cmd = stdio_text_protocol_handle();
        if (cmd) {
            api_handle(cmd);
        }
        logic_handle();
    }
}
