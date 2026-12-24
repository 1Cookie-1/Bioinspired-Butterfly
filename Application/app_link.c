/** Main-loop command execution to typed response resource/Ticket adapter. */
#include "app_link.h"
#include "app_config.h"
#include "command_parser.h"
#include "bsp_uart.h"
#include "servo_control.h"
#include "wing_control.h"
#include "response_resources.h"
#include <stddef.h>
#include <string.h>

#ifndef APP_LINK_FAULT_DRAIN_BUDGET
#define APP_LINK_FAULT_DRAIN_BUDGET 2048U
#endif

typedef struct {
    uint8_t data[RESPONSE_RESOURCE_FRAME_CAPACITY];
    uint16_t length;
} WireFrame_t;

typedef enum {
    SUBMIT_NONE = 0,
    SUBMIT_SENT,
    SUBMIT_NO_SPACE,
    SUBMIT_ERROR
} SubmitResult_e;

static uint32_t s_rx_count;
static App_Link_Stats_t s_stats;
static Command_Parser_t s_parser;
static bool s_initialized;
static bool s_draining;
static bool s_transport_failed;
static uint32_t s_drain_calls;

static Response_MotionToken_t s_motion_token;
static bool s_motion_valid;
static bool s_motion_is_wing_start;
static Response_OrdinaryToken_t s_ordinary[RESPONSE_RESOURCE_NORMAL_SLOTS];
static bool s_ordinary_valid[RESPONSE_RESOURCE_NORMAL_SLOTS];
static Response_EmergencyToken_t s_emergency_token;
static bool s_emergency_valid;

static Bsp_Uart_TxTicket_t s_normal_ticket[RESPONSE_RESOURCE_NORMAL_SLOTS];
static bool s_normal_ticket_valid[RESPONSE_RESOURCE_NORMAL_SLOTS];
static bool s_normal_no_ticket[RESPONSE_RESOURCE_NORMAL_SLOTS];
static bool s_normal_pending_abort[RESPONSE_RESOURCE_NORMAL_SLOTS];
static Bsp_Uart_TxTicket_t s_terminal_ticket;
static bool s_terminal_ticket_valid;
static bool s_terminal_no_ticket;
static bool s_terminal_pending_abort;
static Bsp_Uart_TxTicket_t s_emergency_ticket;
static bool s_emergency_ticket_valid;
static bool s_emergency_no_ticket;
static bool s_emergency_pending_abort;
static uint32_t s_transport_failure_generation;

static void wire_char(WireFrame_t *frame, char ch)
{
    if (frame->length < RESPONSE_RESOURCE_FRAME_CAPACITY) {
        frame->data[frame->length++] = (uint8_t)ch;
    }
}

static void wire_text(WireFrame_t *frame, const char *text)
{
    while (*text != '\0') { wire_char(frame, *text++); }
}

static void wire_id(WireFrame_t *frame, uint16_t id)
{
    char digits[5];
    unsigned count = 0U;

    do {
        digits[count++] = (char)('0' + (id % 10U));
        id = (uint16_t)(id / 10U);
    } while (id != 0U);
    while (count > 0U) { wire_char(frame, digits[--count]); }
}

static bool wire_id_response(WireFrame_t *frame, const char *status, uint16_t id)
{
    frame->length = 0U;
    wire_text(frame, status);
    wire_char(frame, ',');
    wire_id(frame, id);
    wire_text(frame, "\r\n");
    return frame->length <= RESPONSE_RESOURCE_FRAME_CAPACITY;
}

static bool wire_reason_response(WireFrame_t *frame, const char *status, uint16_t id,
                                 const char *reason)
{
    frame->length = 0U;
    wire_text(frame, status);
    wire_char(frame, ',');
    wire_id(frame, id);
    wire_char(frame, ',');
    wire_text(frame, reason);
    wire_text(frame, "\r\n");
    return frame->length <= RESPONSE_RESOURCE_FRAME_CAPACITY;
}

static const char *failure_reason(ErrorCode_e code)
{
    switch (code) {
    case ERR_TIMEOUT: return "TIMEOUT";
    case ERR_HW_FAULT: return "HW_FAULT";
    case ERR_INVALID_STATE: return "STATE";
    default: return "UNKNOWN";
    }
}

static bool reject_slot(Response_MotionToken_t *motion, const char *reason)
{
    WireFrame_t frame;

    if (!wire_reason_response(&frame, "REJECTED", motion->txn_id, reason)) {
        return false;
    }
    return ResponseResources_PublishImmediate(motion, frame.data, frame.length)
           == RESPONSE_RESULT_OK;
}

static bool immediate_slot(Response_MotionToken_t *motion, const char *status)
{
    WireFrame_t frame;

    if (!wire_id_response(&frame, status, motion->txn_id)) { return false; }
    return ResponseResources_PublishImmediate(motion, frame.data, frame.length)
           == RESPONSE_RESULT_OK;
}

static bool immediate_failure(Response_MotionToken_t *motion, ErrorCode_e code)
{
    WireFrame_t frame;

    if (!wire_reason_response(&frame, "FAILED", motion->txn_id, failure_reason(code))) {
        return false;
    }
    return ResponseResources_PublishImmediate(motion, frame.data, frame.length)
           == RESPONSE_RESULT_OK;
}

static void put_ordinary(WireFrame_t *frame)
{
    Response_OrdinaryToken_t token;
    Response_ResourceResult_e result;

    result = ResponseResources_AcquireOrdinary(&token);
    if (result != RESPONSE_RESULT_OK) {
        ++s_stats.ordinary_dropped_no_resource;
        return;
    }
    result = ResponseResources_PublishOrdinary(&token, frame->data, frame->length);
    if (result == RESPONSE_RESULT_OK) {
        s_ordinary[token.slot] = token;
        s_ordinary_valid[token.slot] = true;
    } else {
        (void)ResponseResources_ReleaseOrdinary(&token);
        ++s_stats.ordinary_dropped_no_resource;
    }
}

static void put_pong(void)
{
    WireFrame_t frame = {{'P', 'O', 'N', 'G', '\r', '\n'}, 6U};
    put_ordinary(&frame);
}

static void put_syntax_error(const char *text)
{
    WireFrame_t frame;
    frame.length = 0U;
    wire_text(&frame, text);
    wire_text(&frame, "\r\n");
    put_ordinary(&frame);
}

static void remember_normal_ticket(uint8_t slot, const Bsp_Uart_TxTicket_t *ticket)
{
    s_normal_ticket[slot] = *ticket;
    s_normal_ticket_valid[slot] = true;
    s_normal_no_ticket[slot] = false;
}

static void mark_transport_failure(uint32_t generation)
{
    s_transport_failed = true;
    s_transport_failure_generation = generation;
}

static void mark_all_unsent_pending_abort(void)
{
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        Response_NormalSnapshot_t snapshot;
        if (!s_ordinary_valid[i]
            && !(s_motion_valid && s_motion_token.slot == i)) {
            continue;
        }
        if (ResponseResources_GetNormalSnapshot(i, &snapshot) == RESPONSE_RESULT_OK
            && snapshot.state == RESPONSE_SLOT_READY) {
            s_normal_pending_abort[i] = true;
        }
    }
    if (s_motion_valid) {
        Response_TerminalSnapshot_t terminal;
        if (ResponseResources_GetTerminalSnapshot(&terminal) == RESPONSE_RESULT_OK
            && terminal.state == RESPONSE_TERMINAL_FILLED) {
            s_terminal_pending_abort = true;
        }
    }
    if (s_emergency_valid) {
        Response_EmergencySnapshot_t emergency;
        if (ResponseResources_GetEmergencySnapshot(&emergency) == RESPONSE_RESULT_OK
            && (emergency.state == RESPONSE_EMERGENCY_READY
                || emergency.state == RESPONSE_EMERGENCY_RESERVED)) {
            s_emergency_pending_abort = true;
        }
    }
}

static SubmitResult_e submit_motion_normal(const Response_NormalSnapshot_t *snapshot)
{
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxResult_e result;
    Response_ResourceResult_e recorded;
    uint32_t generation = BSP_Uart_GetTxGeneration(BSP_UART_INSTANCE_USART2);

    result = BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART2, snapshot->payload,
                                    snapshot->length, &ticket);
    if (result == BSP_UART_TX_NO_SPACE) { return SUBMIT_NO_SPACE; }
    if (result == BSP_UART_TX_ACCEPTED) {
        recorded = ResponseResources_OnNormalBspOutcome(&s_motion_token,
                                                        RESPONSE_BSP_ACCEPTED);
        if (recorded != RESPONSE_RESULT_OK) { return SUBMIT_ERROR; }
        remember_normal_ticket(s_motion_token.slot, &ticket);
        return SUBMIT_SENT;
    }
    if (result == BSP_UART_TX_START_FAILED) {
        recorded = ResponseResources_OnNormalBspOutcome(&s_motion_token,
                                                        RESPONSE_BSP_START_FAILED);
        if (recorded == RESPONSE_RESULT_OK) {
            s_normal_no_ticket[s_motion_token.slot] = true;
        }
        mark_transport_failure(generation);
        return SUBMIT_ERROR;
    }
    s_normal_pending_abort[s_motion_token.slot] = true;
    mark_transport_failure(generation);
    return SUBMIT_ERROR;
}

static SubmitResult_e submit_ordinary(uint8_t slot, const Response_NormalSnapshot_t *snapshot)
{
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxResult_e result;
    Response_ResourceResult_e recorded;
    uint32_t generation = BSP_Uart_GetTxGeneration(BSP_UART_INSTANCE_USART2);

    result = BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART2, snapshot->payload,
                                    snapshot->length, &ticket);
    if (result == BSP_UART_TX_NO_SPACE) { return SUBMIT_NO_SPACE; }
    if (result == BSP_UART_TX_ACCEPTED) {
        recorded = ResponseResources_OnOrdinaryBspOutcome(&s_ordinary[slot],
                                                          RESPONSE_BSP_ACCEPTED);
        if (recorded != RESPONSE_RESULT_OK) { return SUBMIT_ERROR; }
        remember_normal_ticket(slot, &ticket);
        return SUBMIT_SENT;
    }
    if (result == BSP_UART_TX_START_FAILED) {
        recorded = ResponseResources_OnOrdinaryBspOutcome(&s_ordinary[slot],
                                                          RESPONSE_BSP_START_FAILED);
        if (recorded == RESPONSE_RESULT_OK) { s_normal_no_ticket[slot] = true; }
        mark_transport_failure(generation);
        return SUBMIT_ERROR;
    }
    s_normal_pending_abort[slot] = true;
    mark_transport_failure(generation);
    return SUBMIT_ERROR;
}

static SubmitResult_e submit_terminal(void)
{
    Response_TerminalSnapshot_t snapshot;
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxResult_e result;
    Response_ResourceResult_e recorded;
    uint32_t generation = BSP_Uart_GetTxGeneration(BSP_UART_INSTANCE_USART2);

    if (!s_motion_valid
        || s_motion_token.state != RESPONSE_MOTION_TERMINAL_FILLED
        || ResponseResources_GetTerminalSnapshot(&snapshot) != RESPONSE_RESULT_OK
        || snapshot.state != RESPONSE_TERMINAL_FILLED) {
        return SUBMIT_NONE;
    }
    result = BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART2, snapshot.payload,
                                    snapshot.length, &ticket);
    if (result == BSP_UART_TX_NO_SPACE) { return SUBMIT_NO_SPACE; }
    if (result == BSP_UART_TX_ACCEPTED) {
        recorded = ResponseResources_OnTerminalBspOutcome(&s_motion_token,
                                                          RESPONSE_BSP_ACCEPTED);
        if (recorded != RESPONSE_RESULT_OK) { return SUBMIT_ERROR; }
        s_terminal_ticket = ticket;
        s_terminal_ticket_valid = true;
        s_terminal_no_ticket = false;
        return SUBMIT_SENT;
    }
    if (result == BSP_UART_TX_START_FAILED) {
        recorded = ResponseResources_OnTerminalBspOutcome(&s_motion_token,
                                                          RESPONSE_BSP_START_FAILED);
        if (recorded == RESPONSE_RESULT_OK) { s_terminal_no_ticket = true; }
        mark_transport_failure(generation);
        return SUBMIT_ERROR;
    }
    s_terminal_pending_abort = true;
    mark_transport_failure(generation);
    return SUBMIT_ERROR;
}

static SubmitResult_e submit_emergency(void)
{
    Response_EmergencySnapshot_t snapshot;
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxResult_e result;
    Response_ResourceResult_e recorded;
    uint32_t generation = BSP_Uart_GetTxGeneration(BSP_UART_INSTANCE_USART2);

    if (!s_emergency_valid
        || ResponseResources_GetEmergencySnapshot(&snapshot) != RESPONSE_RESULT_OK
        || snapshot.state != RESPONSE_EMERGENCY_READY) {
        return SUBMIT_NONE;
    }
    result = BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART2, snapshot.payload,
                                    snapshot.length, &ticket);
    if (result == BSP_UART_TX_NO_SPACE) { return SUBMIT_NO_SPACE; }
    if (result == BSP_UART_TX_ACCEPTED) {
        recorded = ResponseResources_OnEmergencyBspOutcome(&s_emergency_token,
                                                           RESPONSE_BSP_ACCEPTED);
        if (recorded != RESPONSE_RESULT_OK) { return SUBMIT_ERROR; }
        s_emergency_ticket = ticket;
        s_emergency_ticket_valid = true;
        s_emergency_no_ticket = false;
        return SUBMIT_SENT;
    }
    if (result == BSP_UART_TX_START_FAILED) {
        recorded = ResponseResources_OnEmergencyBspOutcome(&s_emergency_token,
                                                           RESPONSE_BSP_START_FAILED);
        if (recorded == RESPONSE_RESULT_OK) { s_emergency_no_ticket = true; }
        mark_transport_failure(generation);
        return SUBMIT_ERROR;
    }
    s_emergency_pending_abort = true;
    mark_transport_failure(generation);
    return SUBMIT_ERROR;
}

static SubmitResult_e submit_next(void)
{
    SubmitResult_e result;

    /* 终态优先于E，再优先动作普通槽，最后才是其他普通响应。 */
    result = submit_terminal();
    if (result != SUBMIT_NONE) { return result; }
    result = submit_emergency();
    if (result != SUBMIT_NONE) { return result; }
    if (s_motion_valid && s_motion_token.state != RESPONSE_MOTION_CLOSED) {
        Response_NormalSnapshot_t snapshot;
        if (ResponseResources_GetNormalSnapshot(s_motion_token.slot, &snapshot)
            == RESPONSE_RESULT_OK && snapshot.state == RESPONSE_SLOT_READY) {
            return submit_motion_normal(&snapshot);
        }
    }
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        Response_NormalSnapshot_t snapshot;
        if (!s_ordinary_valid[i]) { continue; }
        if (ResponseResources_GetNormalSnapshot(i, &snapshot) != RESPONSE_RESULT_OK) {
            continue;
        }
        if (snapshot.state == RESPONSE_SLOT_READY) {
            return submit_ordinary(i, &snapshot);
        }
    }
    return SUBMIT_NONE;
}

static void release_closed_motion(void)
{
    if (s_motion_valid && s_motion_token.state == RESPONSE_MOTION_CLOSED) {
        s_motion_valid = false;
    }
}

static void reap_tickets(void)
{
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        Bsp_Uart_TxTicketState_e state;
        if (!s_normal_ticket_valid[i]) { continue; }
        state = BSP_Uart_GetTxTicketState(&s_normal_ticket[i]);
        if (state == BSP_UART_TX_TICKET_FAILED) {
            mark_transport_failure(s_normal_ticket[i].generation);
        }
        if (state != BSP_UART_TX_TICKET_COMPLETE
            && state != BSP_UART_TX_TICKET_INVALID) {
            continue;
        }
        if (s_motion_valid && s_motion_token.slot == i) {
            (void)ResponseResources_ReleaseNormal(&s_motion_token);
            release_closed_motion();
        } else if (s_ordinary_valid[i]) {
            (void)ResponseResources_ReleaseOrdinary(&s_ordinary[i]);
            s_ordinary_valid[i] = false;
        }
        s_normal_ticket_valid[i] = false;
    }
    if (s_terminal_ticket_valid) {
        Bsp_Uart_TxTicketState_e state = BSP_Uart_GetTxTicketState(&s_terminal_ticket);
        if (state == BSP_UART_TX_TICKET_FAILED) {
            mark_transport_failure(s_terminal_ticket.generation);
        }
        if (state == BSP_UART_TX_TICKET_COMPLETE
            || state == BSP_UART_TX_TICKET_INVALID) {
            if (s_motion_valid) {
                (void)ResponseResources_ReleaseTerminal(&s_motion_token);
                release_closed_motion();
            }
            s_terminal_ticket_valid = false;
        }
    }
    if (s_emergency_ticket_valid) {
        Bsp_Uart_TxTicketState_e state = BSP_Uart_GetTxTicketState(&s_emergency_ticket);
        if (state == BSP_UART_TX_TICKET_FAILED) {
            mark_transport_failure(s_emergency_ticket.generation);
        }
        if (state == BSP_UART_TX_TICKET_COMPLETE
            || state == BSP_UART_TX_TICKET_INVALID) {
            (void)ResponseResources_ReleaseEmergency(&s_emergency_token);
            s_emergency_valid = false;
            s_emergency_ticket_valid = false;
        }
    }
}

static void finish_pending_if_resolved(void)
{
    WireFrame_t frame;
    ErrorCode_e fault;

    if (!s_motion_valid
        || s_motion_token.state != RESPONSE_MOTION_PENDING_REPLY
        || ServoControl_GetPendingMask() != 0U) {
        return;
    }
    fault = ServoControl_GetFault();
    if (fault == ERR_OK && s_motion_is_wing_start) {
        fault = WingControl_GetFault();
        if (fault == ERR_OK
            && WingControl_GetState() != WING_CONTROL_RUNNING) {
            return;
        }
    }
    if (fault != ERR_OK) {
        if (!wire_reason_response(&frame, "FAILED", s_motion_token.txn_id,
                                  failure_reason(fault))) {
            return;
        }
    } else {
        if (!wire_id_response(&frame, "STARTED", s_motion_token.txn_id)) { return; }
    }
    (void)ResponseResources_FillTerminal(&s_motion_token, frame.data, frame.length);
}

ErrorCode_e App_Link_Service(void)
{
    SubmitResult_e submitted;
    ErrorCode_e error;

    if (!s_initialized) { App_Link_Init(); }
    BSP_Uart_TxPoll();
    if (s_transport_failed) { return ERR_HW_FAULT; }
    reap_tickets();
    if (s_transport_failed) { return ERR_HW_FAULT; }
    error = BSP_Uart_GetError();
    if (error != ERR_OK) {
        /* BSP已有错误导致Try不会发生：所有未交接的READY/FILLED也需Abort后清理。 */
        mark_all_unsent_pending_abort();
        mark_transport_failure(BSP_Uart_GetTxGeneration(BSP_UART_INSTANCE_USART2));
        return error;
    }

    if (s_draining) {
        uint8_t ignored;
        for (uint32_t i = 0U; i < APP_LINK_RX_BUDGET; ++i) {
            error = BSP_Uart_ReadByte(&ignored);
            if (error == ERR_NOT_FOUND) { break; }
            if (error != ERR_OK) { return error; }
            ++s_rx_count;
            ++s_stats.rx_discarded_while_draining;
        }
        if (s_drain_calls < APP_LINK_FAULT_DRAIN_BUDGET) { ++s_drain_calls; }
    }

    /* 先把已就绪PENDING交BSP，随后才允许FillTerminal排入唯一终态。 */
    finish_pending_if_resolved();
    for (uint8_t i = 0U; i < 6U; ++i) {
        submitted = submit_next();
        if (submitted == SUBMIT_NONE) { break; }
        if (submitted == SUBMIT_NO_SPACE) { break; }
        if (submitted == SUBMIT_ERROR) { return ERR_HW_FAULT; }
        finish_pending_if_resolved();
    }
    if (s_transport_failed) { return ERR_HW_FAULT; }
    return ERR_OK;
}

static bool all_requested_running(Command_Id_e id)
{
    Servo_Control_Status_t status;

    if (id == COMMAND_ID_LEFT_PULSE || id == COMMAND_ID_BOTH_PULSE) {
        if (ServoControl_GetChannelStatus(SERVO_ID_LEFT, &status) != ERR_OK
            || status.state != SERVO_CONTROL_RUNNING) {
            return false;
        }
    }
    if (id == COMMAND_ID_RIGHT_PULSE || id == COMMAND_ID_BOTH_PULSE) {
        if (ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &status) != ERR_OK
            || status.state != SERVO_CONTROL_RUNNING) {
            return false;
        }
    }
    return true;
}

static ErrorCode_e handle_motion(Command_ParseResult_t parsed)
{
    Response_ResourceResult_e result;
    ErrorCode_e execution;
    ErrorCode_e fault;
    bool was_running;
    bool okay;

    result = ResponseResources_AcquireMotion(&s_motion_token);
    if (result != RESPONSE_RESULT_OK) {
        ++s_stats.motion_dropped_no_resource;
        return ERR_OK;
    }
    s_motion_valid = true;
    s_motion_is_wing_start = false;
    was_running = all_requested_running(parsed.id);

    fault = ServoControl_GetFault();
    if (fault != ERR_OK) {
        (void)reject_slot(&s_motion_token, "FAULTED");
        return App_Link_Service();
    }
    if (ServoControl_GetPendingMask() != 0U) {
        (void)reject_slot(&s_motion_token, "BUSY");
        return App_Link_Service();
    }

    ++s_stats.servo_execute_calls;
    execution = ServoControl_Execute(&parsed);
    switch (execution) {
    case ERR_OK:
        okay = immediate_slot(&s_motion_token, was_running ? "ACCEPTED" : "STARTED");
        break;
    case ERR_NOT_SUPPORTED:
        okay = reject_slot(&s_motion_token, "UNCONFIGURED");
        break;
    case ERR_INVALID_PARAM:
        okay = reject_slot(&s_motion_token, "OUT_OF_RANGE");
        break;
    case ERR_BUSY:
        if (ServoControl_GetPendingMask() != 0U) {
            WireFrame_t frame;
            okay = wire_id_response(&frame, "PENDING", s_motion_token.txn_id);
            if (okay) {
                okay = ResponseResources_PublishPending(&s_motion_token, frame.data,
                                                        frame.length) == RESPONSE_RESULT_OK;
            }
        } else {
            okay = reject_slot(&s_motion_token, "BUSY");
        }
        break;
    case ERR_INVALID_STATE:
        okay = reject_slot(&s_motion_token,
                           ServoControl_GetFault() != ERR_OK ? "FAULTED" : "NOT_READY");
        break;
    default:
        okay = immediate_failure(&s_motion_token, execution);
        break;
    }
    if (!okay) { return ERR_INVALID_STATE; }
    return App_Link_Service();
}

static ErrorCode_e handle_wing_start(void)
{
    Response_ResourceResult_e result;
    ErrorCode_e execution;
    ErrorCode_e fault;
    bool was_running;
    bool okay;

    /* A command during pending must not overwrite the one pending transaction. */
    if (WingControl_GetState() == WING_CONTROL_START_PENDING) {
        WireFrame_t frame;
        if (s_motion_valid && s_motion_is_wing_start
            && wire_id_response(&frame, "PENDING", s_motion_token.txn_id)) {
            put_ordinary(&frame);
        }
        return App_Link_Service();
    }
    result = ResponseResources_AcquireMotion(&s_motion_token);
    if (result != RESPONSE_RESULT_OK) {
        ++s_stats.motion_dropped_no_resource;
        return ERR_OK;
    }
    s_motion_valid = true;
    s_motion_is_wing_start = true;
    was_running = WingControl_GetState() == WING_CONTROL_RUNNING;

    fault = ServoControl_GetFault();
    if (fault == ERR_OK) { fault = WingControl_GetFault(); }
    if (fault != ERR_OK) {
        (void)reject_slot(&s_motion_token, "FAULTED");
        return App_Link_Service();
    }
    if (!was_running && ServoControl_GetPendingMask() != 0U) {
        (void)reject_slot(&s_motion_token, "BUSY");
        return App_Link_Service();
    }

    ++s_stats.servo_execute_calls;
    execution = WingControl_Start();
    switch (execution) {
    case ERR_OK:
        okay = immediate_slot(&s_motion_token, was_running ? "ACCEPTED" : "STARTED");
        break;
    case ERR_NOT_SUPPORTED:
        okay = reject_slot(&s_motion_token, "UNCONFIGURED");
        break;
    case ERR_INVALID_PARAM:
        okay = reject_slot(&s_motion_token, "OUT_OF_RANGE");
        break;
    case ERR_BUSY:
        if (WingControl_GetState() == WING_CONTROL_START_PENDING) {
            WireFrame_t frame;
            okay = wire_id_response(&frame, "PENDING", s_motion_token.txn_id);
            if (okay) {
                okay = ResponseResources_PublishPending(&s_motion_token, frame.data,
                                                        frame.length) == RESPONSE_RESULT_OK;
            }
        } else {
            okay = reject_slot(&s_motion_token, "BUSY");
        }
        break;
    case ERR_INVALID_STATE:
        fault = ServoControl_GetFault();
        if (fault == ERR_OK) { fault = WingControl_GetFault(); }
        okay = reject_slot(&s_motion_token,
                           fault != ERR_OK ? "FAULTED" : "NOT_READY");
        break;
    default:
        okay = immediate_failure(&s_motion_token, execution);
        break;
    }
    if (!okay) { return ERR_INVALID_STATE; }
    return App_Link_Service();
}

static void cancel_pending_for_stop(void)
{
    Response_NormalSnapshot_t snapshot;

    if (!s_motion_valid || s_motion_token.state != RESPONSE_MOTION_PENDING_REPLY) {
        return;
    }
    if (ResponseResources_GetNormalSnapshot(s_motion_token.slot, &snapshot)
        != RESPONSE_RESULT_OK) {
        return;
    }
    if (snapshot.state == RESPONSE_SLOT_READY) {
        /* 放弃尚未入UART的PENDING，保留事务以生成其唯一CANCELED终态。 */
        (void)ResponseResources_ReleaseNormal(&s_motion_token);
    }
    {
        WireFrame_t frame;
        if (wire_id_response(&frame, "CANCELED", s_motion_token.txn_id)) {
            (void)ResponseResources_FillTerminal(&s_motion_token, frame.data, frame.length);
        }
    }
}

static ErrorCode_e handle_stop(void)
{
    ErrorCode_e stop_result;
    Response_EmergencyToken_t reserved;
    bool have_emergency;
    bool published = false;
    WireFrame_t frame;

    /* Cancel the periodic task before changing any servo output. */
    WingControl_Stop();
    cancel_pending_for_stop();
    have_emergency = ResponseResources_ReserveEmergency(&reserved) == RESPONSE_RESULT_OK;
    if (have_emergency) {
        s_emergency_token = reserved;
        s_emergency_valid = true;
    }

    ++s_stats.stop_all_calls;
    stop_result = ServoControl_StopAll();
    finish_pending_if_resolved();
    if (have_emergency) {
        if (stop_result == ERR_OK) {
            published = wire_id_response(&frame, "STOPPED", reserved.txn_id);
        } else {
            published = wire_reason_response(&frame, "FAILED", reserved.txn_id,
                                             failure_reason(stop_result));
        }
        if (published) {
            published = ResponseResources_PublishEmergencyPayload(&reserved, frame.data,
                                                                  frame.length)
                        == RESPONSE_RESULT_OK;
        }
        if (!published) {
            (void)ResponseResources_ReleaseEmergency(&reserved);
            s_emergency_valid = false;
        }
    }
    return App_Link_Service();
}

static ErrorCode_e handle_parsed_command(Command_ParseResult_t parsed)
{
    if (parsed.status != COMMAND_PARSE_NONE) {
        ErrorCode_e service = App_Link_Service();
        if (service != ERR_OK) { return service; }
    }
    switch (parsed.status) {
    case COMMAND_PARSE_NONE:
        return ERR_OK;
    case COMMAND_PARSE_OK:
        if (parsed.id == COMMAND_ID_PING) {
            put_pong();
            return App_Link_Service();
        }
        if (parsed.id == COMMAND_ID_STOP) {
            return handle_stop();
        }
        if (parsed.id == COMMAND_ID_WING_START) {
            return handle_wing_start();
        }
        if (parsed.id == COMMAND_ID_LEFT_PULSE
            || parsed.id == COMMAND_ID_RIGHT_PULSE
            || parsed.id == COMMAND_ID_BOTH_PULSE) {
            return handle_motion(parsed);
        }
        return ERR_INVALID_STATE;
    case COMMAND_PARSE_ERR_COMMAND:
        put_syntax_error("ERR,COMMAND");
        return App_Link_Service();
    case COMMAND_PARSE_ERR_PARAM:
        put_syntax_error("ERR,PARAM");
        return App_Link_Service();
    default:
        return ERR_INVALID_STATE;
    }
}

void App_Link_Init(void)
{
    ResponseResources_Init();
    Command_Parser_Init(&s_parser);
    memset(&s_stats, 0, sizeof(s_stats));
    memset(&s_motion_token, 0, sizeof(s_motion_token));
    memset(s_ordinary, 0, sizeof(s_ordinary));
    memset(&s_emergency_token, 0, sizeof(s_emergency_token));
    memset(s_normal_ticket, 0, sizeof(s_normal_ticket));
    memset(&s_terminal_ticket, 0, sizeof(s_terminal_ticket));
    memset(&s_emergency_ticket, 0, sizeof(s_emergency_ticket));
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        s_ordinary_valid[i] = false;
        s_normal_ticket_valid[i] = false;
        s_normal_no_ticket[i] = false;
        s_normal_pending_abort[i] = false;
    }
    s_motion_valid = false;
    s_motion_is_wing_start = false;
    s_emergency_valid = false;
    s_terminal_ticket_valid = false;
    s_terminal_no_ticket = false;
    s_terminal_pending_abort = false;
    s_emergency_ticket_valid = false;
    s_emergency_no_ticket = false;
    s_emergency_pending_abort = false;
    s_draining = false;
    s_transport_failed = false;
    s_transport_failure_generation = 0U;
    s_drain_calls = 0U;
    s_initialized = true;
}

ErrorCode_e App_Link_Poll(void)
{
    uint8_t byte;
    ErrorCode_e result;

    if (!s_initialized) { App_Link_Init(); }
    BSP_DebugUart_Poll();
    result = App_Link_Service();
    if (result != ERR_OK) { return result; }
    if (s_draining) { return ERR_OK; }

    for (uint32_t i = 0U; i < APP_LINK_RX_BUDGET; ++i) {
        result = BSP_Uart_ReadByte(&byte);
        if (result == ERR_NOT_FOUND) { return ERR_OK; }
        if (result != ERR_OK) { return result; }
        ++s_rx_count;
        BSP_DebugUart_WriteByte(byte);
        result = handle_parsed_command(Command_Parser_FeedByte(&s_parser, byte));
        if (result != ERR_OK) { return result; }
    }
    return ERR_OK;
}

void App_Link_NotifyServoFault(ErrorCode_e reason)
{
    (void)reason;
    if (!s_initialized) { App_Link_Init(); }
    if (!s_draining) {
        s_draining = true;
        s_drain_calls = 0U;
    }
}

bool App_Link_HasCriticalWork(void)
{
    if (!s_initialized || s_drain_calls >= APP_LINK_FAULT_DRAIN_BUDGET) {
        return false;
    }
    return s_motion_valid || s_emergency_valid;
}

void App_Link_OnTransportAbort(void)
{
    uint32_t current_generation;
    bool abort_confirmed;

    if (!s_initialized) { return; }
    current_generation = BSP_Uart_GetTxGeneration(BSP_UART_INSTANCE_USART2);
    abort_confirmed = current_generation != s_transport_failure_generation;
    if (abort_confirmed) {
        /*
         * BSP接管的START_FAILED/ACCEPTED资源必须等真实Abort递增generation：
         * START_FAILED没有Ticket用保存的代次确认；ACCEPTED由reap逐Ticket验证INVALID。
         */
        for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
            if (s_normal_no_ticket[i]) {
                if (s_motion_valid && s_motion_token.slot == i) {
                    (void)ResponseResources_ReleaseNormal(&s_motion_token);
                    release_closed_motion();
                } else if (s_ordinary_valid[i]) {
                    (void)ResponseResources_ReleaseOrdinary(&s_ordinary[i]);
                    s_ordinary_valid[i] = false;
                }
                s_normal_no_ticket[i] = false;
            }
        }
        if (s_terminal_no_ticket && s_motion_valid) {
            (void)ResponseResources_ReleaseTerminal(&s_motion_token);
            release_closed_motion();
            s_terminal_no_ticket = false;
        }
        if (s_emergency_no_ticket && s_emergency_valid) {
            (void)ResponseResources_ReleaseEmergency(&s_emergency_token);
            s_emergency_valid = false;
            s_emergency_no_ticket = false;
        }
        s_transport_failed = false;
        reap_tickets();
    }

    /* BSP从未接管的READY/RESERVED/FILLED无Ticket，可安全放弃；不触碰BSP_OWNED。 */
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        Response_NormalSnapshot_t snapshot;
        if (!s_normal_pending_abort[i]) { continue; }
        if (ResponseResources_GetNormalSnapshot(i, &snapshot) == RESPONSE_RESULT_OK
            && snapshot.state == RESPONSE_SLOT_READY) {
            if (s_motion_valid && s_motion_token.slot == i) {
                (void)ResponseResources_ReleaseNormal(&s_motion_token);
                release_closed_motion();
            } else if (s_ordinary_valid[i]) {
                (void)ResponseResources_ReleaseOrdinary(&s_ordinary[i]);
                s_ordinary_valid[i] = false;
            }
        }
        s_normal_pending_abort[i] = false;
    }
    if (s_terminal_pending_abort && s_motion_valid) {
        Response_TerminalSnapshot_t snapshot;
        if (ResponseResources_GetTerminalSnapshot(&snapshot) == RESPONSE_RESULT_OK
            && (snapshot.state == RESPONSE_TERMINAL_RESERVED
                || snapshot.state == RESPONSE_TERMINAL_FILLED)) {
            (void)ResponseResources_AbandonUnsentTerminal(&s_motion_token);
            release_closed_motion();
        }
        s_terminal_pending_abort = false;
    }
    if (s_emergency_pending_abort && s_emergency_valid) {
        Response_EmergencySnapshot_t snapshot;
        if (ResponseResources_GetEmergencySnapshot(&snapshot) == RESPONSE_RESULT_OK
            && (snapshot.state == RESPONSE_EMERGENCY_READY
                || snapshot.state == RESPONSE_EMERGENCY_RESERVED)) {
            (void)ResponseResources_ReleaseEmergency(&s_emergency_token);
            s_emergency_valid = false;
        }
        s_emergency_pending_abort = false;
    }
    /*
     * PENDING响应虽已交BSP（START_FAILED或Abort后Ticket失效），其终态从未
     * 生成、T仍RESERVED；传输已终止，一并在确认Abort后撤销该未用预约。
     */
    if (abort_confirmed && s_motion_valid
        && s_motion_token.state == RESPONSE_MOTION_PENDING_REPLY) {
        Response_TerminalSnapshot_t snapshot;
        if (ResponseResources_GetTerminalSnapshot(&snapshot) == RESPONSE_RESULT_OK
            && snapshot.state == RESPONSE_TERMINAL_RESERVED) {
            (void)ResponseResources_AbandonUnsentTerminal(&s_motion_token);
            release_closed_motion();
        }
    }
}

uint32_t App_Link_GetRxCount(void)
{
    return s_rx_count;
}

ErrorCode_e App_Link_GetStats(App_Link_Stats_t *stats)
{
    if (stats == NULL) { return ERR_INVALID_PARAM; }
    *stats = s_stats;
    return ERR_OK;
}
