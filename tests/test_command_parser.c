#include "test_framework.h"
#include "command_parser.h"
#include <string.h>

static Command_Parser_t parser;

static Command_ParseResult_t feed_bytes(const uint8_t *bytes, size_t count,
                                        unsigned *completed_count)
{
    Command_ParseResult_t result = {COMMAND_PARSE_NONE, COMMAND_ID_NONE, 0U};

    Command_Parser_Init(&parser);
    if (completed_count != NULL) { *completed_count = 0U; }
    for (size_t i = 0U; i < count; ++i) {
        result = Command_Parser_FeedByte(&parser, bytes[i]);
        if (result.status != COMMAND_PARSE_NONE && completed_count != NULL) {
            ++*completed_count;
        }
    }
    return result;
}

static Command_ParseResult_t feed_text(const char *text)
{
    return feed_bytes((const uint8_t *)text, strlen(text), NULL);
}

static void expect_ok(const char *text, Command_Id_e id, uint32_t value)
{
    Command_ParseResult_t result = feed_text(text);
    TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
    TEST_ASSERT_EQ_INT(result.id, id);
    TEST_ASSERT_EQ_INT(result.value, value);
}

static void expect_status(const char *text, Command_ParseStatus_e status)
{
    Command_ParseResult_t result = feed_text(text);
    TEST_ASSERT_EQ_INT(result.status, status);
    TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_NONE);
    TEST_ASSERT_EQ_INT(result.value, 0U);
}

static void test_all_valid_commands_and_line_endings(void)
{
    expect_ok("P\n", COMMAND_ID_PING, 0U);
    expect_ok("P\r\n", COMMAND_ID_PING, 0U);
    expect_ok("S\n", COMMAND_ID_STOP, 0U);
    expect_ok("S\r\n", COMMAND_ID_STOP, 0U);
    expect_ok("STOP\n", COMMAND_ID_STOP, 0U);
    expect_ok("STOP\r\n", COMMAND_ID_STOP, 0U);
    expect_ok("START\n", COMMAND_ID_WING_START, 0U);
    expect_ok("START\r\n", COMMAND_ID_WING_START, 0U);

    expect_ok("L0\n", COMMAND_ID_LEFT_PULSE, 0U);
    expect_ok("L1500\r\n", COMMAND_ID_LEFT_PULSE, 1500U);
    expect_ok("R0001500\n", COMMAND_ID_RIGHT_PULSE, 1500U);
    expect_ok("R2500\r\n", COMMAND_ID_RIGHT_PULSE, 2500U);
    expect_ok("B65535\n", COMMAND_ID_BOTH_PULSE, 65535U);
    expect_ok("B4294967295\r\n", COMMAND_ID_BOTH_PULSE, UINT32_MAX);
    expect_ok("L999999\n", COMMAND_ID_LEFT_PULSE, 999999U);
    expect_ok("R0000000000000000000000000000012\n", COMMAND_ID_RIGHT_PULSE, 12U);
}

static void test_empty_unknown_and_illegal_command(void)
{
    expect_status("\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("\r\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("\r\r\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("X\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("p\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("s\r\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("l1000\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("?123\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status(" P\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("P \n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("P1\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("S1\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("PONG\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("STARTX\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("XSTART\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("START \n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("STOP1\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("stop\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("STAR\r\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("P\rX\n", COMMAND_PARSE_ERR_COMMAND);
    expect_status("P\r\r\n", COMMAND_PARSE_ERR_COMMAND);
    static const uint8_t embedded_nul[] = {'P', 0x00U, '\n'};
    TEST_ASSERT_EQ_INT(feed_bytes(embedded_nul, sizeof(embedded_nul), NULL).status,
                       COMMAND_PARSE_ERR_COMMAND);
    static const uint8_t non_ascii[] = {0x80U, 'P', '\n'};
    TEST_ASSERT_EQ_INT(feed_bytes(non_ascii, sizeof(non_ascii), NULL).status,
                       COMMAND_PARSE_ERR_COMMAND);
}

static void test_missing_extra_and_bad_parameters(void)
{
    expect_status("L\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("R\r\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("B", COMMAND_PARSE_NONE);

    expect_status("L1500 2000\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L1500,2000\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("R1500R\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("B12-34\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("B12.5\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L+10\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L-1\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L 1\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L1 \n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L1\t2\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L1\rX\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L1\r\r\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L12a\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("R0x10\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("B1_000\n", COMMAND_PARSE_ERR_PARAM);
    static const uint8_t embedded_nul[] = {'L', '1', 0x00U, '2', '\n'};
    TEST_ASSERT_EQ_INT(feed_bytes(embedded_nul, sizeof(embedded_nul), NULL).status,
                       COMMAND_PARSE_ERR_PARAM);
    static const uint8_t non_ascii[] = {'R', 0xFFU, '\n'};
    TEST_ASSERT_EQ_INT(feed_bytes(non_ascii, sizeof(non_ascii), NULL).status,
                       COMMAND_PARSE_ERR_PARAM);
}

static void test_numeric_bounds(void)
{
    expect_ok("L4294967295\n", COMMAND_ID_LEFT_PULSE, UINT32_MAX);
    expect_ok("R0000000004294967295\n", COMMAND_ID_RIGHT_PULSE, UINT32_MAX);
    expect_status("L4294967296\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("R9999999999\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("B18446744073709551616\n", COMMAND_PARSE_ERR_PARAM);
    expect_status("L4294967295x\n", COMMAND_PARSE_ERR_PARAM);
}

static void test_bounded_length_crlf_and_recovery(void)
{
    char max_line[COMMAND_PARSER_MAX_LINE_LENGTH + 4U];
    size_t pos = 0U;

    max_line[pos++] = 'L';
    while (pos < COMMAND_PARSER_MAX_LINE_LENGTH) { max_line[pos++] = '0'; }
    max_line[pos++] = '\n';
    max_line[pos] = '\0';
    {
        Command_ParseResult_t result = feed_text(max_line);
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_LEFT_PULSE);
        TEST_ASSERT_EQ_INT(result.value, 0U);
    }

    /* 32 个命令字符 + CRLF：内部额外 CR 槽不能导致误拒绝。 */
    pos = 0U;
    max_line[pos++] = 'B';
    while (pos < COMMAND_PARSER_MAX_LINE_LENGTH) { max_line[pos++] = '0'; }
    max_line[pos++] = '\r';
    max_line[pos++] = '\n';
    max_line[pos] = '\0';
    {
        Command_ParseResult_t result = feed_text(max_line);
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_BOTH_PULSE);
        TEST_ASSERT_EQ_INT(result.value, 0U);
    }

    /* 第 33 个命令字符即使仍是数字也整行拒绝；LF 后下一行立即恢复。 */
    Command_Parser_Init(&parser);
    for (unsigned i = 0U; i < COMMAND_PARSER_MAX_LINE_LENGTH + 1U; ++i) {
        uint8_t byte = (i == 0U) ? (uint8_t)'L' : (uint8_t)'0';
        TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, byte).status,
                           COMMAND_PARSE_NONE);
    }
    {
        Command_ParseResult_t overflow = Command_Parser_FeedByte(&parser, (uint8_t)'\n');
        TEST_ASSERT_EQ_INT(overflow.status, COMMAND_PARSE_ERR_COMMAND);
        TEST_ASSERT_EQ_INT(overflow.id, COMMAND_ID_NONE);
        TEST_ASSERT_EQ_INT(overflow.value, 0U);
    }
    {
        const char *next = "P\r\n";
        Command_ParseResult_t result = {COMMAND_PARSE_NONE, COMMAND_ID_NONE, 0U};
        for (size_t i = 0U; i < strlen(next); ++i) {
            result = Command_Parser_FeedByte(&parser, (uint8_t)next[i]);
            if (i + 1U < strlen(next)) {
                TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_NONE);
            }
        }
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_PING);
    }

    /* 更长的垃圾在 LF 前全部忽略，不会滚动截断成看似合法的尾段。 */
    for (unsigned i = 0U; i < 80U; ++i) {
        TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'Z').status,
                           COMMAND_PARSE_NONE);
    }
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'\n').status,
                       COMMAND_PARSE_ERR_COMMAND);
    {
        Command_ParseResult_t result = {COMMAND_PARSE_NONE, COMMAND_ID_NONE, 0U};
        const char *next = "R42\n";
        for (size_t i = 0U; i < strlen(next); ++i) {
            result = Command_Parser_FeedByte(&parser, (uint8_t)next[i]);
        }
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_RIGHT_PULSE);
        TEST_ASSERT_EQ_INT(result.value, 42U);
    }
}

static void test_fragmented_and_consecutive_commands(void)
{
    static const char input[] = "P\r\nL1500\nR2500\r\nB1000\nS\n\nX\nL\nL12x\nP\n";
    static const struct {
        Command_ParseStatus_e status;
        Command_Id_e id;
        uint32_t value;
    } expected[] = {
        {COMMAND_PARSE_OK, COMMAND_ID_PING, 0U},
        {COMMAND_PARSE_OK, COMMAND_ID_LEFT_PULSE, 1500U},
        {COMMAND_PARSE_OK, COMMAND_ID_RIGHT_PULSE, 2500U},
        {COMMAND_PARSE_OK, COMMAND_ID_BOTH_PULSE, 1000U},
        {COMMAND_PARSE_OK, COMMAND_ID_STOP, 0U},
        {COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U},
        {COMMAND_PARSE_ERR_COMMAND, COMMAND_ID_NONE, 0U},
        {COMMAND_PARSE_ERR_PARAM, COMMAND_ID_NONE, 0U},
        {COMMAND_PARSE_ERR_PARAM, COMMAND_ID_NONE, 0U},
        {COMMAND_PARSE_OK, COMMAND_ID_PING, 0U}
    };
    unsigned found = 0U;

    Command_Parser_Init(&parser);
    for (size_t i = 0U; i < strlen(input); ++i) {
        Command_ParseResult_t result = Command_Parser_FeedByte(&parser, (uint8_t)input[i]);
        if (input[i] != '\n') {
            TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_NONE);
        } else {
            TEST_ASSERT(found < sizeof(expected) / sizeof(expected[0]));
            TEST_ASSERT_EQ_INT(result.status, expected[found].status);
            TEST_ASSERT_EQ_INT(result.id, expected[found].id);
            TEST_ASSERT_EQ_INT(result.value, expected[found].value);
            ++found;
        }
    }
    TEST_ASSERT_EQ_INT(found, sizeof(expected) / sizeof(expected[0]));

    /* 一次只给部分内容不响应；拆开 CR/LF 仍只到 LF 才完成。 */
    Command_Parser_Init(&parser);
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'B').status,
                       COMMAND_PARSE_NONE);
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'1').status,
                       COMMAND_PARSE_NONE);
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'2').status,
                       COMMAND_PARSE_NONE);
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'\r').status,
                       COMMAND_PARSE_NONE);
    {
        Command_ParseResult_t result = Command_Parser_FeedByte(&parser, (uint8_t)'\n');
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_BOTH_PULSE);
        TEST_ASSERT_EQ_INT(result.value, 12U);
    }
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(&parser, (uint8_t)'S').status,
                       COMMAND_PARSE_NONE);
    {
        Command_ParseResult_t result = Command_Parser_FeedByte(&parser, (uint8_t)'\n');
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_STOP);
    }
}

static void test_null_and_init_reset(void)
{
    Command_Parser_Init(NULL);
    TEST_ASSERT_EQ_INT(Command_Parser_FeedByte(NULL, (uint8_t)'P').status,
                       COMMAND_PARSE_NONE);
    Command_Parser_Init(&parser);
    (void)Command_Parser_FeedByte(&parser, (uint8_t)'L');
    (void)Command_Parser_FeedByte(&parser, (uint8_t)'1');
    Command_Parser_Init(&parser);
    {
        const char *input = "P\n";
        Command_ParseResult_t result = {COMMAND_PARSE_NONE, COMMAND_ID_NONE, 0U};
        for (size_t i = 0U; i < strlen(input); ++i) {
            result = Command_Parser_FeedByte(&parser, (uint8_t)input[i]);
        }
        TEST_ASSERT_EQ_INT(result.status, COMMAND_PARSE_OK);
        TEST_ASSERT_EQ_INT(result.id, COMMAND_ID_PING);
    }
}

int main(void)
{
    test_all_valid_commands_and_line_endings();
    test_empty_unknown_and_illegal_command();
    test_missing_extra_and_bad_parameters();
    test_numeric_bounds();
    test_bounded_length_crlf_and_recovery();
    test_fragmented_and_consecutive_commands();
    test_null_and_init_reset();
    TEST_SUMMARY();
}
