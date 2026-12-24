/** Pure bounded ASCII command parser. It has no HAL, PWM or servo dependency. */
#include "command_parser.h"
#include <stddef.h>

static Command_ParseResult_t make_result(Command_ParseStatus_e status, Command_Id_e id,
                                         uint32_t value)
{
    Command_ParseResult_t result;
    result.status = status;
    result.id = id;
    result.value = value;
    return result;
}

static Command_ParseResult_t parse_parameter_line(const uint8_t *digits, uint8_t digit_count,
                                                   Command_Id_e id)
{
    uint32_t value = 0U;

    if (digit_count == 0U) {
        return make_result(COMMAND_PARSE_ERR_PARAM, COMMAND_ID_NONE, 0U);
    }
    for (uint8_t i = 0U; i < digit_count; ++i) {
        uint8_t ch = digits[i];
        uint32_t digit;

        if (ch < (uint8_t)'0' || ch > (uint8_t)'9') {
            return make_result(COMMAND_PARSE_ERR_PARAM, COMMAND_ID_NONE, 0U);
        }
        digit = (uint32_t)(ch - (uint8_t)'0');
        if (value > (UINT32_MAX - digit) / 10U) {
            return make_result(COMMAND_PARSE_ERR_PARAM, COMMAND_ID_NONE, 0U);
        }
        value = value * 10U + digit;
    }
    return make_result(COMMAND_PARSE_OK, id, value);
}

static Command_ParseResult_t parse_line(const uint8_t *line, uint8_t length)
{
    Command_Id_e id;

    if (length == 0U) {
        return make_result(COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U);
    }
    if (length == 5U && line[0] == (uint8_t)'S' && line[1] == (uint8_t)'T'
        && line[2] == (uint8_t)'A' && line[3] == (uint8_t)'R'
        && line[4] == (uint8_t)'T') {
        return make_result(COMMAND_PARSE_OK, COMMAND_ID_WING_START, 0U);
    }
    if (length == 4U && line[0] == (uint8_t)'S' && line[1] == (uint8_t)'T'
        && line[2] == (uint8_t)'O' && line[3] == (uint8_t)'P') {
        return make_result(COMMAND_PARSE_OK, COMMAND_ID_STOP, 0U);
    }
    switch (line[0]) {
    case (uint8_t)'P':
        if (length == 1U) {
            return make_result(COMMAND_PARSE_OK, COMMAND_ID_PING, 0U);
        }
        return make_result(COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U);
    case (uint8_t)'S':
        if (length == 1U) {
            return make_result(COMMAND_PARSE_OK, COMMAND_ID_STOP, 0U);
        }
        return make_result(COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U);
    case (uint8_t)'L':
        id = COMMAND_ID_LEFT_PULSE;
        break;
    case (uint8_t)'R':
        id = COMMAND_ID_RIGHT_PULSE;
        break;
    case (uint8_t)'B':
        id = COMMAND_ID_BOTH_PULSE;
        break;
    default:
        return make_result(COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U);
    }
    return parse_parameter_line(&line[1], (uint8_t)(length - 1U), id);
}

void Command_Parser_Init(Command_Parser_t *parser)
{
    if (parser == NULL) { return; }
    parser->length = 0U;
    parser->overflow = false;
}

Command_ParseResult_t Command_Parser_FeedByte(Command_Parser_t *parser, uint8_t byte)
{
    Command_ParseResult_t result = make_result(COMMAND_PARSE_NONE, COMMAND_ID_NONE, 0U);

    if (parser == NULL) { return result; }

    if (byte == (uint8_t)'\n') {
        if (!parser->overflow && parser->length > 0U
            && parser->buffer[parser->length - 1U] == (uint8_t)'\r') {
            --parser->length;
        }
        if (parser->overflow || parser->length > COMMAND_PARSER_MAX_LINE_LENGTH) {
            result = make_result(COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U);
        } else {
            result = parse_line(parser->buffer, parser->length);
        }
        parser->length = 0U;
        parser->overflow = false;
        return result;
    }

    if (parser->overflow) { return result; }
    if (parser->length < (uint8_t)(COMMAND_PARSER_MAX_LINE_LENGTH + 1U)) {
        parser->buffer[parser->length] = byte;
        ++parser->length;
    } else {
        /* 保留 overflow 直到 LF，防止把截断内容误当成另一条合法命令。 */
        parser->overflow = true;
    }
    return result;
}
