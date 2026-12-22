#include "test_framework.h"
#include "response_resources.h"

static const uint8_t payload_a[] = {0x52U, 0x45U, 0x4AU, 0x45U, 0x43U, 0x54U};
static const uint8_t payload_b[] = {0x90U, 0x00U, 0xFFU, 0x55U};
static const uint8_t payload_c[] = {0xAAU, 0xBBU};
static const uint8_t payload_d[] = {0x11U, 0x22U, 0x33U, 0x44U, 0x55U};

static Response_NormalSnapshot_t normal_snapshot(uint8_t slot)
{
    Response_NormalSnapshot_t snapshot;
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(slot, &snapshot), RESPONSE_RESULT_OK);
    return snapshot;
}

static Response_EmergencySnapshot_t emergency_snapshot(void)
{
    Response_EmergencySnapshot_t snapshot;
    TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&snapshot), RESPONSE_RESULT_OK);
    return snapshot;
}

static Response_TerminalSnapshot_t terminal_snapshot(void)
{
    Response_TerminalSnapshot_t snapshot;
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&snapshot), RESPONSE_RESULT_OK);
    return snapshot;
}

static Response_ResourceStats_t stats_snapshot(void)
{
    Response_ResourceStats_t stats;
    TEST_ASSERT_EQ_INT(ResponseResources_GetStats(&stats), RESPONSE_RESULT_OK);
    return stats;
}

static Response_MotionToken_t acquired_motion(void)
{
    Response_MotionToken_t token;
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&token), RESPONSE_RESULT_OK);
    return token;
}

static Response_OrdinaryToken_t acquired_ordinary(uint8_t expected_slot)
{
    Response_OrdinaryToken_t token;
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireOrdinary(&token), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(token.slot, expected_slot);
    return token;
}

static void check_payload(const uint8_t *actual, const uint8_t *expected, uint16_t length)
{
    TEST_ASSERT(memcmp(actual, expected, length) == 0);
    for (uint16_t i = length; i < RESPONSE_RESOURCE_FRAME_CAPACITY; ++i) {
        TEST_ASSERT_EQ_INT(actual[i], 0U);
    }
}

static void check_normal_cleared(Response_NormalSnapshot_t snapshot)
{
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(snapshot.txn_id, 0U);
    TEST_ASSERT_EQ_INT(snapshot.length, 0U);
    check_payload(snapshot.payload, snapshot.payload, 0U);
}

static void test_init_and_all_ordinary_slots_lifecycle(void)
{
    Response_OrdinaryToken_t first;
    Response_OrdinaryToken_t second;
    Response_OrdinaryToken_t third;
    Response_OrdinaryToken_t rejected;
    Response_OrdinaryToken_t reused;
    Response_ResourceStats_t stats;
    Response_NormalSnapshot_t before;
    uint8_t full[RESPONSE_RESOURCE_FRAME_CAPACITY];

    ResponseResources_Init();
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        before = normal_snapshot(i);
        check_normal_cleared(before);
        TEST_ASSERT_EQ_INT(before.generation, 0U);
    }
    check_payload(emergency_snapshot().payload, emergency_snapshot().payload, 0U);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_FREE);
    check_payload(terminal_snapshot().payload, terminal_snapshot().payload, 0U);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.motion_reservations, 0U);
    TEST_ASSERT_EQ_INT(stats.ordinary_acquisitions, 0U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0U);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 0U);

    TEST_ASSERT_EQ_INT(ResponseResources_AcquireOrdinary(NULL), RESPONSE_RESULT_INVALID_PARAM);
    first = acquired_ordinary(0U);
    second = acquired_ordinary(1U);
    third = acquired_ordinary(2U);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal_snapshot(1U).state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal_snapshot(2U).state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).txn_id, 0U);
    TEST_ASSERT(first.generation != second.generation);
    TEST_ASSERT(second.generation != third.generation);
    memset(&rejected, 0xEE, sizeof(rejected));
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireOrdinary(&rejected),
                       RESPONSE_RESULT_NO_RESOURCE);
    TEST_ASSERT_EQ_INT(rejected.slot, 0U);
    TEST_ASSERT_EQ_INT(rejected.generation, 0U);

    for (uint8_t i = 0U; i < sizeof(full); ++i) { full[i] = (uint8_t)(0x80U + i); }
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&first, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&second, full, 32U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&third, payload_c, 2U), RESPONSE_RESULT_OK);
    before = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(before.length, 6U);
    check_payload(before.payload, payload_a, 6U);
    before = normal_snapshot(1U);
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(before.length, 32U);
    check_payload(before.payload, full, 32U);
    before = normal_snapshot(2U);
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(before.length, 2U);
    check_payload(before.payload, payload_c, 2U);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);

    before = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&first), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, before.generation + 1U);
    check_normal_cleared(normal_snapshot(0U));
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&first), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, before.generation + 1U);
    TEST_ASSERT_EQ_INT(normal_snapshot(1U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal_snapshot(2U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&second), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&third), RESPONSE_RESULT_OK);

    reused = acquired_ordinary(0U);
    TEST_ASSERT(reused.generation != first.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&first), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, reused.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&reused, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&reused), RESPONSE_RESULT_OK);
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        check_normal_cleared(normal_snapshot(i));
    }
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.ordinary_acquisitions, 4U);
    TEST_ASSERT_EQ_INT(stats.motion_reservations, 0U);
}

static void test_payload_bounds_and_invalid_arguments(void)
{
    Response_OrdinaryToken_t ordinary;
    Response_MotionToken_t motion;
    Response_EmergencyToken_t emergency;
    Response_NormalSnapshot_t normal_before;
    Response_TerminalSnapshot_t terminal_before;
    Response_EmergencySnapshot_t emergency_before;
    Response_TerminalSnapshot_t terminal;
    Response_EmergencySnapshot_t urgent;
    Response_ResourceStats_t stats;
    uint8_t full[RESPONSE_RESOURCE_FRAME_CAPACITY];
    uint8_t forty[RESPONSE_RESOURCE_FRAME_CAPACITY + 1U];
    Response_NormalSnapshot_t snapshot;
    Response_ResourceStats_t invalid_stats;

    for (uint8_t i = 0U; i < sizeof(full); ++i) {
        full[i] = (uint8_t)(i == 0U ? 0x00U : i == 31U ? 0xFFU : (uint8_t)(i + 0x40U));
        forty[i] = 0x5AU;
    }
    forty[sizeof(full)] = 0x5AU;
    ResponseResources_Init();
    ordinary = acquired_ordinary(0U);
    normal_before = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, NULL, 1U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, payload_a, 0U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, forty, 33U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(NULL, payload_a, 1U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, full, 32U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, payload_a, 6U),
                       RESPONSE_RESULT_INVALID_STATE);
    check_payload(normal_snapshot(0U).payload, full, 32U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary, (Response_BspOutcome_e)99),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(NULL), RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary), RESPONSE_RESULT_OK);
    (void)normal_before;

    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(3U, &snapshot),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, NULL),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(NULL),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(NULL),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_GetStats(NULL), RESPONSE_RESULT_INVALID_PARAM);
    invalid_stats.emergency_overflows = 0xFFFFFFFFU;
    TEST_ASSERT_EQ_INT(ResponseResources_GetStats(&invalid_stats), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(invalid_stats.emergency_overflows, 0U);

    motion = acquired_motion();
    normal_before = normal_snapshot(motion.slot);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(NULL, payload_a, 1U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, NULL, 1U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 0U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, forty, 33U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(normal_snapshot(motion.slot).state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal_snapshot(motion.slot).generation, normal_before.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, full, 32U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    terminal_before = terminal_snapshot();
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, NULL, 1U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_a, 0U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, forty, 33U),
                       RESPONSE_RESULT_INVALID_PARAM);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(terminal.length, 0U);
    TEST_ASSERT_EQ_INT(terminal.generation, terminal_before.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, full, 32U), RESPONSE_RESULT_OK);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal.length, 32U);
    check_payload(terminal.payload, full, 32U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, (Response_BspOutcome_e)99),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FILLED);

    emergency_before = emergency_snapshot();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(NULL, 1U, &emergency),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_a, 1U, NULL),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_a, 0U, &emergency),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(forty, 33U, &emergency),
                       RESPONSE_RESULT_INVALID_PARAM);
    urgent = emergency_snapshot();
    TEST_ASSERT_EQ_INT(urgent.state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(urgent.generation, emergency_before.generation);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 0U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(full, 32U, &emergency), RESPONSE_RESULT_OK);
    urgent = emergency_snapshot();
    TEST_ASSERT_EQ_INT(urgent.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(urgent.length, 32U);
    check_payload(urgent.payload, full, 32U);
}

static void test_emergency_never_overwrites_and_counts_overflow(void)
{
    Response_EmergencyToken_t old_token;
    Response_EmergencyToken_t new_token;
    Response_EmergencyToken_t sentinel;
    Response_EmergencySnapshot_t before;
    Response_EmergencySnapshot_t after;
    Response_ResourceStats_t stats;

    ResponseResources_Init();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_a, 6U, &old_token),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(old_token.txn_id, 1U);
    before = emergency_snapshot();
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(before.txn_id, old_token.txn_id);
    TEST_ASSERT_EQ_INT(before.length, 6U);
    check_payload(before.payload, payload_a, 6U);
    memset(&sentinel, 0xA5, sizeof(sentinel));
    new_token = sentinel;
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_b, 4U, &new_token),
                       RESPONSE_RESULT_OVERFLOW);
    TEST_ASSERT(memcmp(&new_token, &sentinel, sizeof(sentinel)) != 0);
    TEST_ASSERT_EQ_INT(new_token.generation, 0U);
    TEST_ASSERT_EQ_INT(new_token.txn_id, 0U);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, before.state);
    TEST_ASSERT_EQ_INT(after.generation, before.generation);
    TEST_ASSERT_EQ_INT(after.txn_id, before.txn_id);
    TEST_ASSERT_EQ_INT(after.length, before.length);
    check_payload(after.payload, payload_a, 6U);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 1U);

    for (unsigned i = 0U; i < 4U; ++i) {
        TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_c, 2U, &new_token),
                           RESPONSE_RESULT_OVERFLOW);
    }
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 5U);
    check_payload(emergency_snapshot().payload, payload_a, 6U);

    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&old_token, RESPONSE_BSP_NO_SPACE),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&old_token,
                                                               RESPONSE_BSP_CHANNEL_ERROR),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&old_token, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_EMERGENCY_BSP_OWNED);
    TEST_ASSERT_EQ_INT(after.generation, before.generation);
    check_payload(after.payload, payload_a, 6U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_b, 4U, &new_token),
                       RESPONSE_RESULT_OVERFLOW);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 6U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 1U);

    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&old_token), RESPONSE_RESULT_OK);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(after.txn_id, 0U);
    TEST_ASSERT_EQ_INT(after.length, 0U);
    TEST_ASSERT_EQ_INT(after.generation, before.generation + 1U);
    check_payload(after.payload, after.payload, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&old_token), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&old_token, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_b, 4U, &new_token),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(new_token.txn_id, 2U);
    TEST_ASSERT(new_token.generation != old_token.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&old_token),
                       RESPONSE_RESULT_INVALID_TOKEN);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(after.txn_id, new_token.txn_id);
    check_payload(after.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&new_token,
                                                               RESPONSE_BSP_START_FAILED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&new_token), RESPONSE_RESULT_OK);
}

static void test_emergency_failed_publish_always_clears_reused_output_token(void)
{
    Response_EmergencyToken_t token;
    Response_EmergencyToken_t saved_token;
    Response_EmergencySnapshot_t before;
    Response_EmergencySnapshot_t after;
    Response_ResourceStats_t stats;

    ResponseResources_Init();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_a, 6U, &token),
                       RESPONSE_RESULT_OK);
    saved_token = token;
    before = emergency_snapshot();

    /* 参数错误：复用原有效Token作为输出，失败后它必须被清零。 */
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(NULL, 6U, &token),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(token.generation, 0U);
    TEST_ASSERT_EQ_INT(token.txn_id, 0U);
    /* 故意恢复旧Token，再在E满的失败路径复用它。 */
    token = saved_token;
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_b, 4U, &token),
                       RESPONSE_RESULT_OVERFLOW);
    TEST_ASSERT_EQ_INT(token.generation, 0U);
    TEST_ASSERT_EQ_INT(token.txn_id, 0U);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(after.generation, before.generation);
    TEST_ASSERT_EQ_INT(after.txn_id, before.txn_id);
    TEST_ASSERT_EQ_INT(after.length, before.length);
    check_payload(after.payload, payload_a, 6U);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 1U);

    /* 两阶段接口：Reserve给ID，填入含该ID的文本后才能READY并交接所有权。 */
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&saved_token), RESPONSE_RESULT_OK);
    memset(&token, 0xCC, sizeof(token));
    TEST_ASSERT_EQ_INT(ResponseResources_ReserveEmergency(&token), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(token.txn_id, 2U);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_EMERGENCY_RESERVED);
    TEST_ASSERT_EQ_INT(after.txn_id, token.txn_id);
    TEST_ASSERT_EQ_INT(after.length, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergencyPayload(&token, NULL, 1U),
                       RESPONSE_RESULT_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_RESERVED);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergencyPayload(&token, payload_c, 2U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergencyPayload(&token, payload_b, 4U),
                       RESPONSE_RESULT_INVALID_STATE);
    after = emergency_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(after.txn_id, token.txn_id);
    TEST_ASSERT_EQ_INT(after.length, 2U);
    check_payload(after.payload, payload_c, 2U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&token, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&token), RESPONSE_RESULT_OK);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 2U);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 1U);
}

static void test_ordinary_cannot_occupy_e_or_t_or_forge_motion_owner(void)
{
    Response_OrdinaryToken_t tokens[RESPONSE_RESOURCE_NORMAL_SLOTS];
    Response_MotionToken_t forged;
    Response_EmergencyToken_t forged_emergency;
    Response_NormalSnapshot_t normal;
    Response_TerminalSnapshot_t terminal;
    Response_EmergencySnapshot_t emergency;

    ResponseResources_Init();
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        tokens[i] = acquired_ordinary(i);
        TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&tokens[i], payload_a, 6U),
                           RESPONSE_RESULT_OK);
    }
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal.generation, 0U);
    emergency = emergency_snapshot();
    TEST_ASSERT_EQ_INT(emergency.state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(emergency.generation, 0U);
    memset(&forged, 0, sizeof(forged));
    forged.generation = tokens[0].generation;
    forged.slot = tokens[0].slot;
    forged.txn_id = 1U;
    forged.state = RESPONSE_MOTION_RESERVED;
    TEST_ASSERT(!ResponseResources_IsMotionTokenValid(&forged));
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&forged, payload_b, 4U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&forged, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&forged), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&forged, payload_b, 4U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&forged, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&forged), RESPONSE_RESULT_INVALID_TOKEN);
    memset(&forged_emergency, 0, sizeof(forged_emergency));
    forged_emergency.generation = tokens[0].generation;
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&forged_emergency,
                                                               RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&forged_emergency),
                       RESPONSE_RESULT_INVALID_TOKEN);
    normal = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal.length, 6U);
    check_payload(normal.payload, payload_a, 6U);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal.generation, 0U);
    emergency = emergency_snapshot();
    TEST_ASSERT_EQ_INT(emergency.state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(stats_snapshot().emergency_overflows, 0U);
}

static void test_reserved_and_filled_terminal_block_second_motion(void)
{
    Response_MotionToken_t first;
    Response_MotionToken_t second;
    Response_MotionToken_t stale;
    Response_MotionToken_t wrong_txn;
    Response_MotionToken_t wrong_generation;
    Response_NormalSnapshot_t normal_before;
    Response_TerminalSnapshot_t terminal_before;
    Response_TerminalSnapshot_t terminal;
    Response_ResourceStats_t stats;

    ResponseResources_Init();
    first = acquired_motion();
    TEST_ASSERT_EQ_INT(first.txn_id, 1U);
    TEST_ASSERT_EQ_INT(first.slot, 0U);
    TEST_ASSERT_EQ_INT(first.state, RESPONSE_MOTION_RESERVED);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&first), 1);
    normal_before = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(normal_before.state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal_before.txn_id, 1U);
    TEST_ASSERT_EQ_INT(normal_before.generation, first.generation);
    terminal_before = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal_before.state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(terminal_before.txn_id, 1U);
    TEST_ASSERT_EQ_INT(terminal_before.generation, first.generation);
    TEST_ASSERT_EQ_INT(terminal_before.length, 0U);

    memset(&second, 0xA5, sizeof(second));
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&second), RESPONSE_RESULT_NO_RESOURCE);
    TEST_ASSERT_EQ_INT(second.state, 0U);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, normal_before.generation);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, terminal_before.generation);
    TEST_ASSERT_EQ_INT(stats_snapshot().motion_reservations, 1U);

    stale = first;
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&first, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(first.state, RESPONSE_MOTION_PENDING_REPLY);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    check_payload(normal_snapshot(0U).payload, payload_a, 6U);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().length, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&stale, payload_b, 4U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    check_payload(normal_snapshot(0U).payload, payload_a, 6U);
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&second), RESPONSE_RESULT_NO_RESOURCE);

    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&first, RESPONSE_BSP_NO_SPACE),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&first, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, normal_before.generation);
    check_payload(normal_snapshot(0U).payload, payload_a, 6U);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);

    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&first, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(first.state, RESPONSE_MOTION_TERMINAL_FILLED);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 1U);
    TEST_ASSERT_EQ_INT(terminal.length, 4U);
    TEST_ASSERT_EQ_INT(terminal.generation, terminal_before.generation);
    check_payload(terminal.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&second), RESPONSE_RESULT_NO_RESOURCE);
    TEST_ASSERT_EQ_INT(stats_snapshot().motion_reservations, 1U);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, terminal.generation);
    check_payload(terminal_snapshot().payload, payload_b, 4U);

    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&first, payload_c, 2U),
                       RESPONSE_RESULT_INVALID_STATE);
    stale.state = RESPONSE_MOTION_PENDING_REPLY;
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&stale, payload_c, 2U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    wrong_txn = first;
    wrong_txn.txn_id = (uint16_t)(wrong_txn.txn_id + 1U);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&wrong_txn, payload_c, 2U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    wrong_generation = first;
    ++wrong_generation.generation;
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&wrong_generation, payload_c, 2U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, terminal.generation);
    TEST_ASSERT_EQ_INT(terminal_snapshot().length, 4U);
    check_payload(terminal_snapshot().payload, payload_b, 4U);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.motion_reservations, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0U);

    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&first, RESPONSE_BSP_NO_SPACE),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&first, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    terminal_before = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal_before.state, RESPONSE_TERMINAL_BSP_OWNED);
    TEST_ASSERT_EQ_INT(terminal_before.generation, terminal.generation);
    check_payload(terminal_before.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&first), RESPONSE_RESULT_OK);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 0U);
    TEST_ASSERT_EQ_INT(terminal.length, 0U);
    TEST_ASSERT_EQ_INT(terminal.generation, terminal_before.generation + 1U);
    check_payload(terminal.payload, terminal.payload, 0U);
    TEST_ASSERT_EQ_INT(first.state, RESPONSE_MOTION_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&first), 1);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&second), RESPONSE_RESULT_NO_RESOURCE);

    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&first), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(first.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&first), 0);
    check_normal_cleared(normal_snapshot(0U));
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&first), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&first), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);

    second = acquired_motion();
    TEST_ASSERT(second.txn_id != first.txn_id);
    TEST_ASSERT(second.generation != first.generation);
    TEST_ASSERT_EQ_INT(second.txn_id, 2U);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&first), 0);
    TEST_ASSERT_EQ_INT(stats_snapshot().motion_reservations, 2U);
}

static void test_atomic_shortage_rollback_for_normal_slot_and_terminal(void)
{
    Response_OrdinaryToken_t ordinary[RESPONSE_RESOURCE_NORMAL_SLOTS];
    Response_MotionToken_t rejected;
    Response_MotionToken_t motion;
    Response_NormalSnapshot_t normals_before[RESPONSE_RESOURCE_NORMAL_SLOTS];
    Response_TerminalSnapshot_t terminal_before;
    Response_ResourceStats_t stats_before;
    Response_EmergencyToken_t urgent;
    uint32_t generation_before;

    ResponseResources_Init();
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        ordinary[i] = acquired_ordinary(i);
        TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary[i], payload_a, 6U),
                           RESPONSE_RESULT_OK);
        normals_before[i] = normal_snapshot(i);
    }
    terminal_before = terminal_snapshot();
    stats_before = stats_snapshot();
    memset(&rejected, 0xA5, sizeof(rejected));
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&rejected), RESPONSE_RESULT_NO_RESOURCE);
    TEST_ASSERT_EQ_INT(rejected.generation, 0U);
    TEST_ASSERT_EQ_INT(rejected.txn_id, 0U);
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        TEST_ASSERT_EQ_INT(normal_snapshot(i).state, RESPONSE_SLOT_READY);
        TEST_ASSERT_EQ_INT(normal_snapshot(i).generation, normals_before[i].generation);
        check_payload(normal_snapshot(i).payload, payload_a, 6U);
    }
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, terminal_before.generation);
    TEST_ASSERT_EQ_INT(stats_snapshot().motion_reservations, 0U);
    TEST_ASSERT_EQ_INT(stats_snapshot().txn_id_skips, stats_before.txn_id_skips);

    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary[2]), RESPONSE_RESULT_OK);
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(motion.txn_id, 1U); /* 失败的预约未消耗ID。 */
    TEST_ASSERT_EQ_INT(motion.slot, 2U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(2U).state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_PENDING_REPLY);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&motion), 1);
    for (uint8_t i = 0U; i < 2U; ++i) {
        TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary[i]), RESPONSE_RESULT_OK);
    }
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        check_normal_cleared(normal_snapshot(i));
    }
    terminal_before = terminal_snapshot();
    stats_before = stats_snapshot();
    generation_before = terminal_before.generation;
    memset(&rejected, 0xA5, sizeof(rejected));
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&rejected), RESPONSE_RESULT_NO_RESOURCE);
    TEST_ASSERT_EQ_INT(rejected.generation, 0U);
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        check_normal_cleared(normal_snapshot(i));
    }
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().txn_id, 1U);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, generation_before);
    TEST_ASSERT_EQ_INT(stats_snapshot().motion_reservations, stats_before.motion_reservations);
    TEST_ASSERT_EQ_INT(stats_snapshot().ordinary_acquisitions,
                       stats_before.ordinary_acquisitions);
    TEST_ASSERT_EQ_INT(stats_snapshot().txn_id_skips, stats_before.txn_id_skips);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_c, 2U, &urgent),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(urgent.txn_id, 2U); /* 缺T失败也未消耗ID。 */
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&urgent), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_d, 5U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().txn_id, 1U);
    check_payload(terminal_snapshot().payload, payload_d, 5U);
}

static void test_terminal_is_independent_when_ordinary_slots_are_full(void)
{
    Response_MotionToken_t motion;
    Response_OrdinaryToken_t other[2];
    Response_NormalSnapshot_t occupied_before;
    Response_TerminalSnapshot_t terminal;

    ResponseResources_Init();
    motion = acquired_motion(); /* slot 0 + T */
    other[0] = acquired_ordinary(1U);
    other[1] = acquired_ordinary(2U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&other[0], payload_b, 4U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&other[1], payload_c, 2U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal_snapshot(1U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal_snapshot(2U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_START_FAILED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);
    occupied_before = normal_snapshot(1U);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_d, 5U),
                       RESPONSE_RESULT_OK);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal.length, 5U);
    TEST_ASSERT_EQ_INT(terminal.txn_id, motion.txn_id);
    check_payload(terminal.payload, payload_d, 5U);
    TEST_ASSERT_EQ_INT(normal_snapshot(1U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal_snapshot(1U).generation, occupied_before.generation);
    check_payload(normal_snapshot(1U).payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(normal_snapshot(2U).state, RESPONSE_SLOT_READY);
    check_payload(normal_snapshot(2U).payload, payload_c, 2U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_START_FAILED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    check_payload(terminal_snapshot().payload, terminal_snapshot().payload, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&other[0]), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&other[1]), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(normal_snapshot(1U).state, RESPONSE_SLOT_FREE);
    check_normal_cleared(normal_snapshot(1U));
    check_normal_cleared(normal_snapshot(2U));
}

static void test_immediate_terminal_releases_t_and_blocks_second_terminal(void)
{
    Response_MotionToken_t motion;
    Response_NormalSnapshot_t slot;
    Response_TerminalSnapshot_t reserved;
    Response_TerminalSnapshot_t free_terminal;
    Response_ResourceStats_t stats;

    ResponseResources_Init();
    motion = acquired_motion();
    reserved = terminal_snapshot();
    TEST_ASSERT_EQ_INT(reserved.state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(reserved.generation, motion.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_a, 6U),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishImmediate(&motion, payload_b, 4U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_IMMEDIATE_TERMINAL);
    slot = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(slot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(slot.length, 4U);
    TEST_ASSERT_EQ_INT(slot.txn_id, motion.txn_id);
    check_payload(slot.payload, payload_b, 4U);
    free_terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(free_terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(free_terminal.txn_id, 0U);
    TEST_ASSERT_EQ_INT(free_terminal.generation, reserved.generation + 1U);
    TEST_ASSERT_EQ_INT(free_terminal.length, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_a, 6U),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishImmediate(&motion, payload_a, 6U),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    check_payload(normal_snapshot(0U).payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_START_FAILED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_IMMEDIATE_TERMINAL);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&motion), 0);
    check_normal_cleared(normal_snapshot(0U));
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_INVALID_TOKEN);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.motion_reservations, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0U);
}

static void test_bsp_outcome_ownership_matrix_and_release_rules(void)
{
    Response_OrdinaryToken_t ordinary;
    Response_MotionToken_t motion;
    Response_NormalSnapshot_t normal;
    Response_TerminalSnapshot_t terminal;
    Response_OrdinaryToken_t protected_slot;

    ResponseResources_Init();
    ordinary = acquired_ordinary(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary), RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, payload_a, 6U), RESPONSE_RESULT_OK);
    normal = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary, RESPONSE_BSP_NO_SPACE),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, normal.generation);
    check_payload(normal_snapshot(0U).payload, payload_a, 6U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary,
                                                               RESPONSE_BSP_CHANNEL_ERROR),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary), RESPONSE_RESULT_OK);
    normal = normal_snapshot(0U);
    check_normal_cleared(normal);

    ordinary = acquired_ordinary(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&ordinary, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary,
                                                               RESPONSE_BSP_START_FAILED),
                       RESPONSE_RESULT_OK);
    normal = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_BSP_OWNED);
    check_payload(normal.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary,
                                                               RESPONSE_BSP_CHANNEL_ERROR),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_FREE);

    /* A fresh token on the same slot is protected from every stale ordinary operation. */
    protected_slot = acquired_ordinary(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&protected_slot, payload_c, 2U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&ordinary), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_OnOrdinaryBspOutcome(&ordinary, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    normal = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal.generation, protected_slot.generation);
    check_payload(normal.payload, payload_c, 2U);

    ResponseResources_Init();
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_NO_SPACE),
                       RESPONSE_RESULT_OK);
    normal = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(normal.generation, motion.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_CHANNEL_ERROR),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).generation, normal.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FILLED);
    terminal = terminal_snapshot();
    check_payload(terminal.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_NO_SPACE),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion,
                                                               RESPONSE_BSP_CHANNEL_ERROR),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_START_FAILED),
                       RESPONSE_RESULT_OK);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_BSP_OWNED);
    TEST_ASSERT_EQ_INT(terminal.generation, motion.generation);
    check_payload(terminal.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(normal_snapshot(0U).state, RESPONSE_SLOT_FREE);
}

static void test_terminal_token_stale_after_token_advance(void)
{
    Response_MotionToken_t motion;
    Response_MotionToken_t stale;
    Response_TerminalSnapshot_t terminal;

    ResponseResources_Init();
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    stale = motion;
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&stale, payload_c, 2U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal.length, 4U);
    check_payload(terminal.payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, terminal.generation + 1U);
    check_payload(terminal_snapshot().payload, terminal_snapshot().payload, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&motion), 0);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&stale), 0);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&stale, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
}

static void test_transaction_id_wrap_never_returns_zero(void)
{
    Response_EmergencyToken_t token;
    Response_EmergencySnapshot_t snapshot;
    Response_ResourceStats_t stats;

    ResponseResources_Init();
    for (uint32_t expected = 1U; expected <= 0xFFFFU; ++expected) {
        TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_a, 1U, &token),
                           RESPONSE_RESULT_OK);
        if (token.txn_id != (uint16_t)expected) {
            TEST_ASSERT_EQ_INT(token.txn_id, (uint16_t)expected);
            break;
        }
        TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&token), RESPONSE_RESULT_OK);
    }
    TEST_ASSERT_EQ_INT(token.txn_id, 0xFFFFU);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0xFFFFU);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_b, 2U, &token), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(token.txn_id, 1U); /* 65535之后回到1，不是0。 */
    snapshot = emergency_snapshot();
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(snapshot.txn_id, 1U);
    check_payload(snapshot.payload, payload_b, 2U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&token), RESPONSE_RESULT_OK);
}

static void test_transaction_id_skips_live_motion_and_does_not_hold_completed_tickets(void)
{
    Response_MotionToken_t motion;
    Response_EmergencyToken_t token;
    Response_ResourceStats_t stats;

    ResponseResources_Init();
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(motion.txn_id, 1U);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_RESERVED);
    for (uint32_t expected = 2U; expected <= 0xFFFFU; ++expected) {
        TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_a, 1U, &token),
                           RESPONSE_RESULT_OK);
        if (token.txn_id != (uint16_t)expected) {
            TEST_ASSERT_EQ_INT(token.txn_id, (uint16_t)expected);
            break;
        }
        TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&token), RESPONSE_RESULT_OK);
    }
    TEST_ASSERT_EQ_INT(token.txn_id, 0xFFFFU);
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.txn_id_skips, 0U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0xFFFEU);

    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_b, 2U, &token), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(token.txn_id, 2U); /* 候选1被仍存活的motion占用，跳过。 */
    stats = stats_snapshot();
    TEST_ASSERT_EQ_INT(stats.txn_id_skips, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 0xFFFFU);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&token), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&motion), 1);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_b, 4U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(ResponseResources_AcquireMotion(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.txn_id, 3U);
}

static void test_init_invalidates_all_old_tokens_without_reusing_generation(void)
{
    Response_OrdinaryToken_t old_ordinary;
    Response_MotionToken_t old_motion;
    Response_EmergencyToken_t old_emergency;
    Response_OrdinaryToken_t new_ordinary;
    Response_MotionToken_t new_motion;
    Response_EmergencyToken_t new_emergency;
    Response_NormalSnapshot_t normal;
    Response_TerminalSnapshot_t terminal;
    Response_EmergencySnapshot_t urgent;

    ResponseResources_Init();
    old_ordinary = acquired_ordinary(0U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&old_ordinary, payload_a, 6U),
                       RESPONSE_RESULT_OK);
    old_motion = acquired_motion();
    TEST_ASSERT_EQ_INT(old_motion.slot, 1U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&old_motion, payload_b, 4U),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_c, 2U, &old_emergency),
                       RESPONSE_RESULT_OK);

    ResponseResources_Init();
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        check_normal_cleared(normal_snapshot(i));
    }
    terminal = terminal_snapshot();
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 0U);
    urgent = emergency_snapshot();
    TEST_ASSERT_EQ_INT(urgent.state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(urgent.txn_id, 0U);
    TEST_ASSERT_EQ_INT(stats_snapshot().motion_reservations, 0U);
    TEST_ASSERT_EQ_INT(stats_snapshot().ordinary_acquisitions, 0U);
    TEST_ASSERT_EQ_INT(stats_snapshot().emergency_results_stored, 0U);
    TEST_ASSERT_EQ_INT(stats_snapshot().emergency_overflows, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&old_motion), 0);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&old_ordinary, payload_d, 5U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseOrdinary(&old_ordinary), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&old_motion, payload_d, 5U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&old_motion, payload_d, 5U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&old_motion), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&old_motion), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&old_emergency), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_OnEmergencyBspOutcome(&old_emergency,
                                                               RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_INVALID_TOKEN);
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        check_normal_cleared(normal_snapshot(i));
    }
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(emergency_snapshot().state, RESPONSE_EMERGENCY_FREE);

    new_ordinary = acquired_ordinary(0U);
    new_motion = acquired_motion();
    TEST_ASSERT_EQ_INT(new_motion.slot, 1U);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishEmergency(payload_d, 5U, &new_emergency),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT(new_ordinary.generation != old_ordinary.generation);
    TEST_ASSERT(new_motion.generation != old_motion.generation);
    TEST_ASSERT(new_emergency.generation != old_emergency.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_PublishOrdinary(&old_ordinary, payload_a, 6U),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&old_motion), RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseEmergency(&old_emergency), RESPONSE_RESULT_INVALID_TOKEN);
    normal = normal_snapshot(0U);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal.generation, new_ordinary.generation);
    normal = normal_snapshot(1U);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_RESERVED);
    TEST_ASSERT_EQ_INT(normal.generation, new_motion.generation);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_RESERVED);
    urgent = emergency_snapshot();
    TEST_ASSERT_EQ_INT(urgent.state, RESPONSE_EMERGENCY_READY);
    check_payload(urgent.payload, payload_d, 5U);
    TEST_ASSERT_EQ_INT(new_ordinary.slot, 0U);
}

static void test_abandon_unsent_terminal_only_and_reject_bsp_owned(void)
{
    Response_MotionToken_t motion;
    Response_MotionToken_t stale;
    Response_TerminalSnapshot_t before;
    Response_TerminalSnapshot_t after;
    Response_NormalSnapshot_t normal;

    /* 尚未填终态的T RESERVED可在确认不交BSP时放弃。 */
    ResponseResources_Init();
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    before = terminal_snapshot();
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    after = terminal_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(after.txn_id, 0U);
    TEST_ASSERT_EQ_INT(after.generation, before.generation + 1U);
    check_payload(after.payload, after.payload, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, after.generation);

    /* 普通槽未释放时放弃FILLED只结束T，Token仍可释放原普通槽。 */
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    stale = motion;
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_b, 4U), RESPONSE_RESULT_OK);
    before = terminal_snapshot();
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&stale),
                       RESPONSE_RESULT_INVALID_TOKEN);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, before.generation);
    check_payload(terminal_snapshot().payload, payload_b, 4U);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion), RESPONSE_RESULT_OK);
    after = terminal_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(after.generation, before.generation + 1U);
    TEST_ASSERT_EQ_INT(after.txn_id, 0U);
    TEST_ASSERT_EQ_INT(after.length, 0U);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&motion), 1);
    normal = normal_snapshot(motion.slot);
    TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal_snapshot().generation, after.generation);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion),
                       RESPONSE_RESULT_INVALID_TOKEN);

    /* BSP_OWNED（Ticket仍有效）绝不能借放弃接口或旧Token释放。 */
    motion = acquired_motion();
    TEST_ASSERT_EQ_INT(ResponseResources_PublishPending(&motion, payload_a, 6U), RESPONSE_RESULT_OK);
    stale = motion;
    TEST_ASSERT_EQ_INT(ResponseResources_OnNormalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_FillTerminal(&motion, payload_d, 5U), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_OnTerminalBspOutcome(&motion, RESPONSE_BSP_ACCEPTED),
                       RESPONSE_RESULT_OK);
    before = terminal_snapshot();
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_TERMINAL_BSP_OWNED);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion),
                       RESPONSE_RESULT_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&stale),
                       RESPONSE_RESULT_INVALID_TOKEN);
    stale.generation = motion.generation;
    stale.state = RESPONSE_MOTION_TERMINAL_FILLED;
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&stale),
                       RESPONSE_RESULT_INVALID_STATE);
    after = terminal_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_TERMINAL_BSP_OWNED);
    TEST_ASSERT_EQ_INT(after.generation, before.generation);
    TEST_ASSERT_EQ_INT(after.txn_id, before.txn_id);
    TEST_ASSERT_EQ_INT(after.length, before.length);
    check_payload(after.payload, payload_d, 5U);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&motion), 1);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseNormal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_ReleaseTerminal(&motion), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(motion.state, RESPONSE_MOTION_CLOSED);
    after = terminal_snapshot();
    TEST_ASSERT_EQ_INT(after.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_AbandonUnsentTerminal(&motion),
                       RESPONSE_RESULT_INVALID_TOKEN);
}

int main(void)
{
    test_init_and_all_ordinary_slots_lifecycle();
    test_payload_bounds_and_invalid_arguments();
    test_emergency_never_overwrites_and_counts_overflow();
    test_emergency_failed_publish_always_clears_reused_output_token();
    test_ordinary_cannot_occupy_e_or_t_or_forge_motion_owner();
    test_reserved_and_filled_terminal_block_second_motion();
    test_atomic_shortage_rollback_for_normal_slot_and_terminal();
    test_terminal_is_independent_when_ordinary_slots_are_full();
    test_immediate_terminal_releases_t_and_blocks_second_terminal();
    test_bsp_outcome_ownership_matrix_and_release_rules();
    test_terminal_token_stale_after_token_advance();
    test_transaction_id_wrap_never_returns_zero();
    test_transaction_id_skips_live_motion_and_does_not_hold_completed_tickets();
    test_init_invalidates_all_old_tokens_without_reusing_generation();
    test_abandon_unsent_terminal_only_and_reject_bsp_owned();
    TEST_SUMMARY();
}
