/** Main-loop Bluetooth line consumer, non-blocking ASCII responses and debug mirror. */
#include "app_link.h"
#include "app_config.h"
#include "command_parser.h"
#include "bsp_uart.h"

static uint32_t s_rx_count;
/* C 静态存储清零即解析器的空行初始状态；后续分片字节持续推进同一上下文。 */
static Command_Parser_t s_parser;

static ErrorCode_e send_response(Command_ParseResult_t parsed)
{
    const char *text;
    ErrorCode_e result;

    switch (parsed.status) {
    case COMMAND_PARSE_NONE:
        return ERR_OK;
    case COMMAND_PARSE_OK:
        if (parsed.id == COMMAND_ID_PING) {
            text = "PONG\r\n";
        } else if (parsed.id == COMMAND_ID_LEFT_PULSE
                   || parsed.id == COMMAND_ID_RIGHT_PULSE
                   || parsed.id == COMMAND_ID_BOTH_PULSE
                   || parsed.id == COMMAND_ID_STOP) {
            /* 仅确认“已解析为合法指令意图”，不实际启动、停止或设置舵机。 */
            text = "OK,PARSED\r\n";
        } else {
            return ERR_INVALID_STATE;
        }
        break;
    case COMMAND_PARSE_ERR_COMMAND:
        text = "ERR,COMMAND\r\n";
        break;
    case COMMAND_PARSE_ERR_PARAM:
        text = "ERR,PARAM\r\n";
        break;
    default:
        return ERR_INVALID_STATE;
    }

    for (const char *p = text; *p != '\0'; ++p) {
        result = BSP_Uart_WriteByte((uint8_t)*p);
        if (result != ERR_OK) { return result; }
    }
    return ERR_OK;
}

ErrorCode_e App_Link_Poll(void)
{
    uint8_t byte;
    ErrorCode_e result;

    /* 发送完成中断只唤醒主循环；这里继续推进上一轮留下的两个发送队列。 */
    BSP_Uart_TxPoll();
    BSP_DebugUart_Poll();
    result = BSP_Uart_GetError();
    if (result != ERR_OK) { return result; }

    for (uint32_t i = 0U; i < APP_LINK_RX_BUDGET; ++i) {
        result = BSP_Uart_ReadByte(&byte);
        if (result == ERR_NOT_FOUND) { return ERR_OK; }
        if (result != ERR_OK) { return result; }
        ++s_rx_count;
        /* 调试镜像保留原始 RX 字节（含未成行内容），不从响应路径复制。 */
        BSP_DebugUart_WriteByte(byte);
        /* 仅 LF 成行时产生响应；生产发送队列满/错误返回给 App 故障边界。 */
        result = send_response(Command_Parser_FeedByte(&s_parser, byte));
        if (result != ERR_OK) { return result; }
    }
    return ERR_OK;
}

uint32_t App_Link_GetRxCount(void)
{
    return s_rx_count;
}
