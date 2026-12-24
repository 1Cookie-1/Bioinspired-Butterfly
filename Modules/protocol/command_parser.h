/**
 * @file    command_parser.h
 * @brief   有界 ASCII 短指令行解析器；只识别和保存意图，不执行任何动作。
 *
 * 一条命令以 LF 结束，兼容 LF 和 CRLF（仅在 LF 前的一个 CR 属于行结束）。
 * 行缓冲最多 32 个命令字符；内部另留一字节容纳 CRLF 的 CR。超长行返回
 * COMMAND_PARSE_ERR_COMMAND，丢弃到下一个 LF 后自动恢复。
 *
 * L/R/B 参数为非空无符号十进制数字串，值域仅为 uint32_t 表示范围。
 * 解析器不定义、不检查舵机允许脉宽或安全范围；0、日常行程之外的数字只要
 * 格式合法且不溢出也返回 COMMAND_PARSE_OK。阶段输出不驱动 Servo/Actuator。
 */
#ifndef COMMAND_PARSER_H
#define COMMAND_PARSER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 一行允许的命令字符数，不包含 LF 和与其配对的末尾 CR。 */
#define COMMAND_PARSER_MAX_LINE_LENGTH 32U

/** 命令解析状态；NONE 表示尚未收到行结束符。 */
typedef enum {
    COMMAND_PARSE_NONE = 0,
    COMMAND_PARSE_OK,
    COMMAND_PARSE_ERR_COMMAND,
    COMMAND_PARSE_ERR_PARAM
} Command_ParseStatus_e;

/** 已解析的指令种类；本层只返回意图，不执行任何舵机或 PWM 动作。 */
typedef enum {
    COMMAND_ID_NONE = 0,
    COMMAND_ID_PING,
    COMMAND_ID_LEFT_PULSE,
    COMMAND_ID_RIGHT_PULSE,
    COMMAND_ID_BOTH_PULSE,
    COMMAND_ID_STOP,
    COMMAND_ID_WING_START
} Command_Id_e;

/** 一次解析的结果；仅 OK 时 id 有效，L/R/B 时 value 有效，其余为 0。 */
typedef struct {
    Command_ParseStatus_e status;
    Command_Id_e id;
    uint32_t value;
} Command_ParseResult_t;

/**
 * @brief  有界流式命令上下文。零初始化等价于 Init；也可显式调用 Init。
 *         buffer 比对外声明的最大行多一字节，用于保存待判定的末尾 CR。
 */
typedef struct {
    uint8_t buffer[COMMAND_PARSER_MAX_LINE_LENGTH + 1U];
    uint8_t length;
    bool overflow;
} Command_Parser_t;

/** @brief 清空行缓冲和超长状态；parser 为空时安全返回。 */
void Command_Parser_Init(Command_Parser_t *parser);

/**
 * @brief  在主循环喂入一个接收字节；不等待、不阻塞、不访问硬件。
 * @return 未收到 LF 时 status=NONE；收到 LF 时恰好返回一次结果并复位行上下文。
 *         超长行只在 LF 时返回 ERR_COMMAND；丢弃该行后续字符直到 LF。
 */
Command_ParseResult_t Command_Parser_FeedByte(Command_Parser_t *parser, uint8_t byte);

#ifdef __cplusplus
}
#endif

#endif /* COMMAND_PARSER_H */
