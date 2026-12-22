/** Fixed-capacity response resource ownership state; main-loop context only. */
#include "response_resources.h"
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    Response_SlotState_e state;
    uint32_t generation;
    uint16_t txn_id;
    bool owner_is_motion;
    uint16_t length;
    uint8_t payload[RESPONSE_RESOURCE_FRAME_CAPACITY];
} NormalSlot_t;

typedef struct {
    Response_TerminalState_e state;
    uint32_t generation;
    uint16_t txn_id;
    uint16_t length;
    uint8_t payload[RESPONSE_RESOURCE_FRAME_CAPACITY];
} TerminalSlot_t;

typedef struct {
    Response_EmergencyState_e state;
    uint32_t generation;
    uint16_t txn_id;
    uint16_t length;
    uint8_t payload[RESPONSE_RESOURCE_FRAME_CAPACITY];
} EmergencySlot_t;

typedef struct {
    bool active;
    uint32_t generation;
    uint16_t txn_id;
    uint8_t slot;
    Response_MotionState_e phase;
    bool normal_done;
    bool terminal_done;
} MotionContext_t;

static NormalSlot_t s_normal[RESPONSE_RESOURCE_NORMAL_SLOTS];
static EmergencySlot_t s_emergency;
static TerminalSlot_t s_terminal;
static MotionContext_t s_motion;
static uint16_t s_next_txn_id;
static uint32_t s_generation_counter;
static Response_ResourceStats_t s_stats;

static bool payload_valid(const uint8_t *payload, uint16_t length)
{
    return payload != NULL && length > 0U
           && length <= RESPONSE_RESOURCE_FRAME_CAPACITY;
}

static uint32_t next_generation(void)
{
    ++s_generation_counter;
    if (s_generation_counter == 0U) { ++s_generation_counter; }
    return s_generation_counter;
}

static uint16_t next_nonzero_id(uint16_t id)
{
    return (id == 0xFFFFU) ? 1U : (uint16_t)(id + 1U);
}

static bool txn_id_in_use(uint16_t id)
{
    if (s_motion.active && s_motion.txn_id == id) { return true; }
    return s_emergency.state != RESPONSE_EMERGENCY_FREE
           && s_emergency.txn_id == id;
}

static bool allocate_txn_id(uint16_t *id)
{
    uint16_t candidate = s_next_txn_id;
    uint32_t skips = 0U;

    if (candidate == 0U) {
        candidate = 1U;
        ++skips;
    }
    for (uint32_t i = 0U; i < 0xFFFFU; ++i) {
        if (!txn_id_in_use(candidate)) {
            *id = candidate;
            s_next_txn_id = next_nonzero_id(candidate);
            s_stats.txn_id_skips += skips;
            return true;
        }
        candidate = next_nonzero_id(candidate);
        ++skips;
    }
    return false;
}

static void clear_payload(uint8_t *payload, uint16_t *length)
{
    memset(payload, 0, RESPONSE_RESOURCE_FRAME_CAPACITY);
    *length = 0U;
}

static bool motion_identity_matches(const Response_MotionToken_t *token,
                                    bool require_state)
{
    if (token == NULL || !s_motion.active) { return false; }
    if (token->generation != s_motion.generation
        || token->txn_id != s_motion.txn_id
        || token->slot != s_motion.slot) {
        return false;
    }
    if (require_state && token->state != (uint8_t)s_motion.phase) { return false; }
    return true;
}

static bool ordinary_identity_matches(const Response_OrdinaryToken_t *token)
{
    NormalSlot_t *slot;

    if (token == NULL || token->slot >= RESPONSE_RESOURCE_NORMAL_SLOTS) {
        return false;
    }
    slot = &s_normal[token->slot];
    return slot->state != RESPONSE_SLOT_FREE
           && !slot->owner_is_motion
           && token->generation == slot->generation;
}

static bool emergency_identity_matches(const Response_EmergencyToken_t *token)
{
    return token != NULL && s_emergency.state != RESPONSE_EMERGENCY_FREE
           && token->generation == s_emergency.generation
           && token->txn_id == s_emergency.txn_id;
}

static Response_ResourceResult_e check_outcome(Response_BspOutcome_e outcome)
{
    switch (outcome) {
    case RESPONSE_BSP_NO_SPACE:
    case RESPONSE_BSP_ACCEPTED:
    case RESPONSE_BSP_START_FAILED:
    case RESPONSE_BSP_CHANNEL_ERROR:
        return RESPONSE_RESULT_OK;
    default:
        return RESPONSE_RESULT_INVALID_PARAM;
    }
}

static bool outcome_commits(Response_BspOutcome_e outcome)
{
    return outcome == RESPONSE_BSP_ACCEPTED || outcome == RESPONSE_BSP_START_FAILED;
}

static void close_motion_if_done(Response_MotionToken_t *token)
{
    if (!s_motion.active || !s_motion.normal_done || !s_motion.terminal_done) {
        return;
    }
    s_motion.active = false;
    s_motion.phase = RESPONSE_MOTION_CLOSED;
    token->state = (uint8_t)RESPONSE_MOTION_CLOSED;
}

void ResponseResources_Init(void)
{
    (void)next_generation(); /* 新一代资源永不复用初始化前的Token。 */
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        memset(&s_normal[i], 0, sizeof(s_normal[i]));
    }
    memset(&s_emergency, 0, sizeof(s_emergency));
    memset(&s_terminal, 0, sizeof(s_terminal));
    memset(&s_motion, 0, sizeof(s_motion));
    memset(&s_stats, 0, sizeof(s_stats));
    s_next_txn_id = 1U;
}

Response_ResourceResult_e ResponseResources_AcquireMotion(Response_MotionToken_t *token)
{
    uint8_t slot_index = RESPONSE_RESOURCE_NORMAL_SLOTS;
    uint16_t id;
    uint32_t generation;

    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(token, 0, sizeof(*token));
    if (s_motion.active || s_terminal.state != RESPONSE_TERMINAL_FREE) {
        return RESPONSE_RESULT_NO_RESOURCE;
    }
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        if (s_normal[i].state == RESPONSE_SLOT_FREE) {
            slot_index = i;
            break;
        }
    }
    if (slot_index == RESPONSE_RESOURCE_NORMAL_SLOTS) {
        return RESPONSE_RESULT_NO_RESOURCE;
    }
    if (!allocate_txn_id(&id)) { return RESPONSE_RESULT_NO_RESOURCE; }

    generation = next_generation();
    memset(&s_normal[slot_index], 0, sizeof(s_normal[slot_index]));
    s_normal[slot_index].state = RESPONSE_SLOT_RESERVED;
    s_normal[slot_index].generation = generation;
    s_normal[slot_index].txn_id = id;
    s_normal[slot_index].owner_is_motion = true;

    memset(&s_terminal, 0, sizeof(s_terminal));
    s_terminal.state = RESPONSE_TERMINAL_RESERVED;
    s_terminal.generation = generation;
    s_terminal.txn_id = id;

    memset(&s_motion, 0, sizeof(s_motion));
    s_motion.active = true;
    s_motion.generation = generation;
    s_motion.txn_id = id;
    s_motion.slot = slot_index;
    s_motion.phase = RESPONSE_MOTION_RESERVED;

    token->generation = generation;
    token->txn_id = id;
    token->slot = slot_index;
    token->state = (uint8_t)RESPONSE_MOTION_RESERVED;
    ++s_stats.motion_reservations;
    return RESPONSE_RESULT_OK;
}

static Response_ResourceResult_e publish_motion(uint8_t *slot, uint16_t *slot_len,
                                               const uint8_t *payload, uint16_t length)
{
    memset(slot, 0, RESPONSE_RESOURCE_FRAME_CAPACITY);
    memcpy(slot, payload, length);
    *slot_len = length;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_PublishPending(
    Response_MotionToken_t *token, const uint8_t *payload, uint16_t length)
{
    NormalSlot_t *slot;

    if (token == NULL || !payload_valid(payload, length)) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_motion.phase != RESPONSE_MOTION_RESERVED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    slot = &s_normal[s_motion.slot];
    if (slot->state != RESPONSE_SLOT_RESERVED) { return RESPONSE_RESULT_INVALID_STATE; }

    (void)publish_motion(slot->payload, &slot->length, payload, length);
    slot->state = RESPONSE_SLOT_READY;
    s_motion.phase = RESPONSE_MOTION_PENDING_REPLY;
    token->state = (uint8_t)s_motion.phase;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_PublishImmediate(
    Response_MotionToken_t *token, const uint8_t *payload, uint16_t length)
{
    NormalSlot_t *slot;

    if (token == NULL || !payload_valid(payload, length)) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_motion.phase != RESPONSE_MOTION_RESERVED
        || s_terminal.state != RESPONSE_TERMINAL_RESERVED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    slot = &s_normal[s_motion.slot];
    if (slot->state != RESPONSE_SLOT_RESERVED) { return RESPONSE_RESULT_INVALID_STATE; }

    (void)publish_motion(slot->payload, &slot->length, payload, length);
    slot->state = RESPONSE_SLOT_READY;

    /* 立即终态已写普通槽；本事务不再需要T，先失效清内容再增generation。 */
    s_terminal.state = RESPONSE_TERMINAL_FREE;
    s_terminal.txn_id = 0U;
    clear_payload(s_terminal.payload, &s_terminal.length);
    ++s_terminal.generation;
    s_motion.phase = RESPONSE_MOTION_IMMEDIATE_TERMINAL;
    s_motion.terminal_done = true;
    token->state = (uint8_t)s_motion.phase;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_FillTerminal(
    Response_MotionToken_t *token, const uint8_t *payload, uint16_t length)
{
    NormalSlot_t *slot;

    if (token == NULL || !payload_valid(payload, length)) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_motion.phase != RESPONSE_MOTION_PENDING_REPLY
        || s_terminal.state != RESPONSE_TERMINAL_RESERVED
        || s_terminal.generation != s_motion.generation
        || s_terminal.txn_id != s_motion.txn_id) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    slot = &s_normal[s_motion.slot];
    if (slot->state != RESPONSE_SLOT_BSP_OWNED && slot->state != RESPONSE_SLOT_FREE) {
        return RESPONSE_RESULT_INVALID_STATE;
    }

    memset(s_terminal.payload, 0, sizeof(s_terminal.payload));
    memcpy(s_terminal.payload, payload, length);
    s_terminal.length = length;
    s_terminal.state = RESPONSE_TERMINAL_FILLED;
    s_motion.phase = RESPONSE_MOTION_TERMINAL_FILLED;
    token->state = (uint8_t)s_motion.phase;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_OnNormalBspOutcome(
    const Response_MotionToken_t *token, Response_BspOutcome_e outcome)
{
    NormalSlot_t *slot;

    if (check_outcome(outcome) != RESPONSE_RESULT_OK) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_motion.phase != RESPONSE_MOTION_PENDING_REPLY
        && s_motion.phase != RESPONSE_MOTION_IMMEDIATE_TERMINAL) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    slot = &s_normal[s_motion.slot];
    if (slot->state != RESPONSE_SLOT_READY) { return RESPONSE_RESULT_INVALID_STATE; }
    if (outcome_commits(outcome)) { slot->state = RESPONSE_SLOT_BSP_OWNED; }
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_OnTerminalBspOutcome(
    const Response_MotionToken_t *token, Response_BspOutcome_e outcome)
{
    if (check_outcome(outcome) != RESPONSE_RESULT_OK) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_motion.phase != RESPONSE_MOTION_TERMINAL_FILLED
        || s_terminal.state != RESPONSE_TERMINAL_FILLED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    if (outcome_commits(outcome)) { s_terminal.state = RESPONSE_TERMINAL_BSP_OWNED; }
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_ReleaseNormal(Response_MotionToken_t *token)
{
    NormalSlot_t *slot;

    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    slot = &s_normal[s_motion.slot];
    if (slot->state != RESPONSE_SLOT_READY && slot->state != RESPONSE_SLOT_BSP_OWNED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }

    /* 先使旧代失效并清内容，再递增generation。 */
    slot->state = RESPONSE_SLOT_FREE;
    slot->txn_id = 0U;
    slot->owner_is_motion = false;
    clear_payload(slot->payload, &slot->length);
    ++slot->generation;
    s_motion.normal_done = true;
    close_motion_if_done(token);
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_ReleaseTerminal(Response_MotionToken_t *token)
{
    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_motion.phase != RESPONSE_MOTION_TERMINAL_FILLED
        || s_terminal.state != RESPONSE_TERMINAL_BSP_OWNED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }

    s_terminal.state = RESPONSE_TERMINAL_FREE;
    s_terminal.txn_id = 0U;
    clear_payload(s_terminal.payload, &s_terminal.length);
    ++s_terminal.generation;
    s_motion.terminal_done = true;
    close_motion_if_done(token);
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_AbandonUnsentTerminal(
    Response_MotionToken_t *token)
{
    bool filled;

    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    if (!motion_identity_matches(token, true)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    filled = s_motion.phase == RESPONSE_MOTION_TERMINAL_FILLED
             && s_terminal.state == RESPONSE_TERMINAL_FILLED;
    if (!filled
        && !(s_motion.phase == RESPONSE_MOTION_PENDING_REPLY
             && s_terminal.state == RESPONSE_TERMINAL_RESERVED)) {
        return RESPONSE_RESULT_INVALID_STATE;
    }

    /* 未交BSP的预约/终态才可放弃；先失效清内容，再递增generation。 */
    s_terminal.state = RESPONSE_TERMINAL_FREE;
    s_terminal.txn_id = 0U;
    clear_payload(s_terminal.payload, &s_terminal.length);
    ++s_terminal.generation;
    s_motion.terminal_done = true;
    close_motion_if_done(token);
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_AcquireOrdinary(Response_OrdinaryToken_t *token)
{
    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(token, 0, sizeof(*token));
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        if (s_normal[i].state == RESPONSE_SLOT_FREE) {
            memset(&s_normal[i], 0, sizeof(s_normal[i]));
            s_normal[i].state = RESPONSE_SLOT_RESERVED;
            s_normal[i].generation = next_generation();
            token->slot = i;
            token->generation = s_normal[i].generation;
            ++s_stats.ordinary_acquisitions;
            return RESPONSE_RESULT_OK;
        }
    }
    return RESPONSE_RESULT_NO_RESOURCE;
}

Response_ResourceResult_e ResponseResources_PublishOrdinary(
    const Response_OrdinaryToken_t *token, const uint8_t *payload, uint16_t length)
{
    NormalSlot_t *slot;

    if (token == NULL || !payload_valid(payload, length)) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!ordinary_identity_matches(token)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    slot = &s_normal[token->slot];
    if (slot->state != RESPONSE_SLOT_RESERVED) { return RESPONSE_RESULT_INVALID_STATE; }
    memset(slot->payload, 0, sizeof(slot->payload));
    memcpy(slot->payload, payload, length);
    slot->length = length;
    slot->state = RESPONSE_SLOT_READY;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_OnOrdinaryBspOutcome(
    const Response_OrdinaryToken_t *token, Response_BspOutcome_e outcome)
{
    NormalSlot_t *slot;

    if (check_outcome(outcome) != RESPONSE_RESULT_OK) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!ordinary_identity_matches(token)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    slot = &s_normal[token->slot];
    if (slot->state != RESPONSE_SLOT_READY) { return RESPONSE_RESULT_INVALID_STATE; }
    if (outcome_commits(outcome)) { slot->state = RESPONSE_SLOT_BSP_OWNED; }
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_ReleaseOrdinary(
    const Response_OrdinaryToken_t *token)
{
    NormalSlot_t *slot;

    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    if (!ordinary_identity_matches(token)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    slot = &s_normal[token->slot];
    if (slot->state != RESPONSE_SLOT_READY && slot->state != RESPONSE_SLOT_BSP_OWNED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    slot->state = RESPONSE_SLOT_FREE;
    slot->txn_id = 0U;
    slot->owner_is_motion = false;
    clear_payload(slot->payload, &slot->length);
    ++slot->generation;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_PublishEmergency(
    const uint8_t *payload, uint16_t length, Response_EmergencyToken_t *token)
{
    Response_ResourceResult_e result;

    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(token, 0, sizeof(*token));
    if (!payload_valid(payload, length)) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    result = ResponseResources_ReserveEmergency(token);
    if (result != RESPONSE_RESULT_OK) { return result; }
    result = ResponseResources_PublishEmergencyPayload(token, payload, length);
    if (result != RESPONSE_RESULT_OK) {
        (void)ResponseResources_ReleaseEmergency(token);
        memset(token, 0, sizeof(*token));
    }
    return result;
}

Response_ResourceResult_e ResponseResources_ReserveEmergency(
    Response_EmergencyToken_t *token)
{
    uint16_t id;
    uint32_t generation;

    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(token, 0, sizeof(*token));
    if (s_emergency.state != RESPONSE_EMERGENCY_FREE) {
        ++s_stats.emergency_overflows;
        return RESPONSE_RESULT_OVERFLOW;
    }
    if (!allocate_txn_id(&id)) { return RESPONSE_RESULT_NO_RESOURCE; }

    generation = next_generation();
    memset(&s_emergency, 0, sizeof(s_emergency));
    s_emergency.generation = generation;
    s_emergency.txn_id = id;
    s_emergency.state = RESPONSE_EMERGENCY_RESERVED;
    token->generation = generation;
    token->txn_id = id;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_PublishEmergencyPayload(
    const Response_EmergencyToken_t *token, const uint8_t *payload, uint16_t length)
{
    if (token == NULL || !payload_valid(payload, length)) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!emergency_identity_matches(token)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_emergency.state != RESPONSE_EMERGENCY_RESERVED) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    memcpy(s_emergency.payload, payload, length);
    s_emergency.length = length;
    s_emergency.state = RESPONSE_EMERGENCY_READY;
    ++s_stats.emergency_results_stored;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_OnEmergencyBspOutcome(
    const Response_EmergencyToken_t *token, Response_BspOutcome_e outcome)
{
    if (check_outcome(outcome) != RESPONSE_RESULT_OK) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    if (!emergency_identity_matches(token)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_emergency.state != RESPONSE_EMERGENCY_READY) {
        return RESPONSE_RESULT_INVALID_STATE;
    }
    if (outcome_commits(outcome)) {
        s_emergency.state = RESPONSE_EMERGENCY_BSP_OWNED;
    }
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_ReleaseEmergency(
    const Response_EmergencyToken_t *token)
{
    if (token == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    if (!emergency_identity_matches(token)) { return RESPONSE_RESULT_INVALID_TOKEN; }
    if (s_emergency.state == RESPONSE_EMERGENCY_FREE) {
        return RESPONSE_RESULT_INVALID_TOKEN;
    }
    s_emergency.state = RESPONSE_EMERGENCY_FREE;
    s_emergency.txn_id = 0U;
    clear_payload(s_emergency.payload, &s_emergency.length);
    ++s_emergency.generation;
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_GetNormalSnapshot(
    uint8_t slot, Response_NormalSnapshot_t *snapshot)
{
    if (snapshot == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(snapshot, 0, sizeof(*snapshot));
    if (slot >= RESPONSE_RESOURCE_NORMAL_SLOTS) {
        return RESPONSE_RESULT_INVALID_PARAM;
    }
    snapshot->state = s_normal[slot].state;
    snapshot->generation = s_normal[slot].generation;
    snapshot->txn_id = s_normal[slot].txn_id;
    snapshot->length = s_normal[slot].length;
    memcpy(snapshot->payload, s_normal[slot].payload, sizeof(snapshot->payload));
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_GetEmergencySnapshot(
    Response_EmergencySnapshot_t *snapshot)
{
    if (snapshot == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->state = s_emergency.state;
    snapshot->generation = s_emergency.generation;
    snapshot->txn_id = s_emergency.txn_id;
    snapshot->length = s_emergency.length;
    memcpy(snapshot->payload, s_emergency.payload, sizeof(snapshot->payload));
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_GetTerminalSnapshot(
    Response_TerminalSnapshot_t *snapshot)
{
    if (snapshot == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->state = s_terminal.state;
    snapshot->generation = s_terminal.generation;
    snapshot->txn_id = s_terminal.txn_id;
    snapshot->length = s_terminal.length;
    memcpy(snapshot->payload, s_terminal.payload, sizeof(snapshot->payload));
    return RESPONSE_RESULT_OK;
}

Response_ResourceResult_e ResponseResources_GetStats(Response_ResourceStats_t *stats)
{
    if (stats == NULL) { return RESPONSE_RESULT_INVALID_PARAM; }
    *stats = s_stats;
    return RESPONSE_RESULT_OK;
}

bool ResponseResources_IsMotionTokenValid(const Response_MotionToken_t *token)
{
    return motion_identity_matches(token, true);
}
