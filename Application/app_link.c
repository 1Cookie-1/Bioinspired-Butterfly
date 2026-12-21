/** Main-loop Bluetooth line consumer, non-blocking ASCII responses and debug mirror. */
#include "app_link.h"
#include "app_config.h"
#include "command_parser.h"
#include "bsp_uart.h"
#include "servo_control.h"

static uint32_t s_rx_count;
/* C 静态存储清零即解析器的空行初始状态；后续分片字节持续推进同一上下文。 */
static Command_Parser_t s_parser;

static ErrorCode_e send_text(const char *text)
{
    ErrorCode_e result;

    for (const char *p = text; *p != '\0'; ++p) {
        result = BSP_Uart_WriteByte((uint8_t)*p);
        if (result != ERR_OK) { return result; }
    }
    return ERR_OK;
}

static ErrorCode_e handle_parsed_command(Command_ParseResult_t parsed)
{
    ErrorCode_e execution;

    switch (parsed.status) {
    case COMMAND_PARSE_NONE:
        return ERR_OK;
    case COMMAND_PARSE_OK:
        if (parsed.id == COMMAND_ID_PING) {
            return send_text("PONG\r\n");
        } else if (parsed.id == COMMAND_ID_LEFT_PULSE
                   || parsed.id == COMMAND_ID_RIGHT_PULSE
                   || parsed.id == COMMAND_ID_BOTH_PULSE
                   || parsed.id == COMMAND_ID_STOP) {
            /*
             * 执行层是唯一动作入口。未配置安全范围/超出已验证范围/正在
             * 非阻塞启动等待都不是硬件故障，仍只回复语法已解析；真正硬件
             * 失败返回给 App 进入执行故障边界，不回复成功文本。
             */
            execution = ServoControl_Execute(&parsed);
            if (execution != ERR_OK && execution != ERR_NOT_SUPPORTED
                && execution != ERR_INVALID_PARAM && execution != ERR_BUSY) {
                return execution;
            }
            /* 该应答只证明语法，不代表已动作或舵机到位。 */
            return send_text("OK,PARSED\r\n");
        } else {
            return ERR_INVALID_STATE;
        }
    case COMMAND_PARSE_ERR_COMMAND:
        return send_text("ERR,COMMAND\r\n");
    case COMMAND_PARSE_ERR_PARAM:
        return send_text("ERR,PARAM\r\n");
    default:
        return ERR_INVALID_STATE;
    }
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
        result = handle_parsed_command(Command_Parser_FeedByte(&s_parser, byte));
        if (result != ERR_OK) { return result; }
    }
    return ERR_OK;
}

uint32_t App_Link_GetRxCount(void)
{
    return s_rx_count;
}
