#include "test_framework.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

static void reset_usart2(void)
{
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    fake_uart2_reset_capture();
}

static Bsp_Uart_TxResult_e try_usart2(const uint8_t *data, uint16_t length,
                                      Bsp_Uart_TxTicket_t *ticket)
{
    return BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART2, data, length, ticket);
}

static void complete_usart2_bytes(unsigned count)
{
    for (unsigned i = 0U; i < count; ++i) {
        TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_BUSY_TX);
        BSP_Uart_IrqHandler();
        if (i + 1U < count) { BSP_Uart_TxPoll(); }
    }
}

static void check_usart2_capture(const uint8_t *expected, unsigned count)
{
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, count);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, expected, count) == 0);
}

static void test_invalid_parameters_leave_queue_untouched(void)
{
    static const uint8_t byte = 0x5AU;
    Bsp_Uart_TxTicket_t ticket;
    uint32_t completed;

    reset_usart2();
    completed = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 128U);

    TEST_ASSERT_EQ_INT(try_usart2(NULL, 1U, &ticket), BSP_UART_TX_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ticket.valid, 0);
    TEST_ASSERT_EQ_INT(try_usart2(&byte, 0U, &ticket), BSP_UART_TX_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ticket.valid, 0);
    TEST_ASSERT_EQ_INT(try_usart2(&byte, 129U, &ticket), BSP_UART_TX_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ticket.valid, 0);
    TEST_ASSERT_EQ_INT(try_usart2(&byte, 1U, NULL), BSP_UART_TX_INVALID_PARAM);
    ticket.valid = true;
    TEST_ASSERT_EQ_INT(BSP_Uart_TryWriteFrame((Bsp_Uart_Instance_e)99, &byte, 1U, &ticket),
                       BSP_UART_TX_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ticket.valid, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(NULL), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree((Bsp_Uart_Instance_e)99), 0U);

    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 128U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(try_usart2(&byte, 1U, &ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(ticket.valid, 1);
}

static void test_empty_queue_accept_then_complete_only_at_last_byte(void)
{
    static const uint8_t frame[] = {'h', 'e', 'l', 'l', 'o'};
    Bsp_Uart_TxTicket_t ticket;
    uint32_t initial;
    uint32_t generation = 0U;

    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(try_usart2(frame, (uint16_t)sizeof(frame), &ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(ticket.valid, 1);
    TEST_ASSERT_EQ_INT(ticket.instance, BSP_UART_INSTANCE_USART2);
    TEST_ASSERT(ticket.generation != generation);
    TEST_ASSERT_EQ_INT(ticket.completed_target, (uint32_t)(initial + sizeof(frame)));
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 124U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, frame[0]);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);

    for (unsigned i = 0U; i < sizeof(frame); ++i) {
        BSP_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_usart2_tx_complete_calls, i + 1);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial + i + 1U);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket),
                           (i + 1U == sizeof(frame)) ? BSP_UART_TX_TICKET_COMPLETE
                                                    : BSP_UART_TX_TICKET_PENDING);
        if (i + 1U < sizeof(frame)) {
            BSP_Uart_TxPoll();
            TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, frame[i + 1U]);
        }
    }
    check_usart2_capture(frame, (unsigned)sizeof(frame));
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 128U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
}

static void test_active_byte_plus_exact_128_queue_and_no_space_unchanged(void)
{
    uint8_t frame[128];
    uint8_t expected[129];
    static const uint8_t extra[] = {0xEEU};
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxTicket_t rejected;
    uint32_t initial;

    for (unsigned i = 0U; i < sizeof(frame); ++i) { frame[i] = (uint8_t)(i ^ 0xA5U); }
    expected[0] = (uint8_t)'A';
    memcpy(&expected[1], frame, sizeof(frame));
    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)'A'), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 128U);
    TEST_ASSERT_EQ_INT(try_usart2(frame, (uint16_t)sizeof(frame), &ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 0U);
    TEST_ASSERT_EQ_INT(ticket.completed_target, (uint32_t)(initial + 1U + sizeof(frame)));
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'A');
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial);

    rejected.valid = true;
    rejected.completed_target = 0x12345678U;
    TEST_ASSERT_EQ_INT(try_usart2(extra, 1U, &rejected), BSP_UART_TX_NO_SPACE);
    TEST_ASSERT_EQ_INT(rejected.valid, 0);
    TEST_ASSERT_EQ_INT(rejected.completed_target, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 0U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);

    complete_usart2_bytes(1U); /* 'A' completes; the whole accepted frame remains untouched. */
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&rejected), BSP_UART_TX_TICKET_INVALID);
    BSP_Uart_TxPoll();
    for (unsigned i = 0U; i < sizeof(frame); ++i) {
        BSP_Uart_IrqHandler();
        if (i + 1U < sizeof(frame)) { BSP_Uart_TxPoll(); }
    }
    check_usart2_capture(expected, (unsigned)sizeof(expected));
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(),
                       (uint32_t)(initial + sizeof(expected)));

    /* After draining, retrying a previously rejected frame must work exactly once. */
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(try_usart2(extra, 1U, &rejected), BSP_UART_TX_ACCEPTED);
    complete_usart2_bytes(1U);
    check_usart2_capture(extra, 1U);
}

static void test_idle_128_frame_then_one_more_uses_ring_slot_freed_by_active(void)
{
    uint8_t frame[128];
    uint8_t expected[129];
    Bsp_Uart_TxTicket_t first;
    Bsp_Uart_TxTicket_t second;
    uint32_t initial;

    for (unsigned i = 0U; i < sizeof(frame); ++i) { frame[i] = (uint8_t)(i + 7U); }
    memcpy(expected, frame, sizeof(frame));
    expected[128] = 0xEEU;
    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(try_usart2(frame, 128U, &first), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 1U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(first.completed_target, (uint32_t)(initial + 128U));
    TEST_ASSERT_EQ_INT(try_usart2(&expected[128], 1U, &second), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 0U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(second.completed_target, (uint32_t)(initial + 129U));

    for (unsigned i = 0U; i < 128U; ++i) {
        BSP_Uart_IrqHandler();
        if (i + 1U < 128U) {
            BSP_Uart_TxPoll();
            TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first), BSP_UART_TX_TICKET_PENDING);
        }
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_TxPoll();
    complete_usart2_bytes(1U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second), BSP_UART_TX_TICKET_COMPLETE);
    check_usart2_capture(expected, 129U);
}

static void test_short_by_one_returns_no_space_and_retry_later_is_exactly_once(void)
{
    uint8_t first[127];
    static const uint8_t retry[] = {'x', 'y', 'z'};
    static const uint8_t rejected_data[] = {'n', 'o', 'p'};
    Bsp_Uart_TxTicket_t first_ticket;
    Bsp_Uart_TxTicket_t rejected;
    uint32_t initial;

    for (unsigned i = 0U; i < sizeof(first); ++i) { first[i] = (uint8_t)(0xC0U + i); }
    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(try_usart2(first, 127U, &first_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 2U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(try_usart2(rejected_data, 3U, &rejected), BSP_UART_TX_NO_SPACE);
    TEST_ASSERT_EQ_INT(rejected.valid, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 2U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    complete_usart2_bytes(1U);
    BSP_Uart_TxPoll();
    for (unsigned i = 1U; i < 127U; ++i) {
        BSP_Uart_IrqHandler();
        if (i + 1U < 127U) { BSP_Uart_TxPoll(); }
    }
    check_usart2_capture(first, 127U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_COMPLETE);

    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(try_usart2(retry, (uint16_t)sizeof(retry), &rejected), BSP_UART_TX_ACCEPTED);
    complete_usart2_bytes((unsigned)sizeof(retry));
    check_usart2_capture(retry, (unsigned)sizeof(retry));
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&rejected), BSP_UART_TX_TICKET_COMPLETE);
}

static void test_multiple_frames_fifo_and_per_frame_completion_targets(void)
{
    static const uint8_t first[] = {'o', 'n', 'e'};
    static const uint8_t second[] = {'f', 'o', 'u', 'r'};
    static const uint8_t expected[] = {'o', 'n', 'e', 'f', 'o', 'u', 'r'};
    Bsp_Uart_TxTicket_t first_ticket;
    Bsp_Uart_TxTicket_t second_ticket;
    uint32_t initial;

    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(try_usart2(first, 3U, &first_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(try_usart2(second, 4U, &second_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(first_ticket.completed_target, initial + 3U);
    TEST_ASSERT_EQ_INT(second_ticket.completed_target, initial + 7U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_IrqHandler();
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_IrqHandler();
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_TxPoll();
    for (unsigned i = 0U; i < 4U; ++i) {
        BSP_Uart_IrqHandler();
        if (i + 1U < 4U) {
            BSP_Uart_TxPoll();
            TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_PENDING);
        }
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_COMPLETE);
    check_usart2_capture(expected, (unsigned)sizeof(expected));
}

static void test_instances_are_isolated_and_tickets_carry_instance(void)
{
    static const uint8_t bluetooth[] = {'B', 'T'};
    static const uint8_t debug[] = {'D', 'B', 'G'};
    Bsp_Uart_TxTicket_t bluetooth_ticket;
    Bsp_Uart_TxTicket_t debug_ticket;
    uint32_t bt_initial;
    uint32_t debug_initial;

    reset_usart2();
    fake_uart1_reset_capture();
    bt_initial = BSP_Uart_GetTxCompletedCount();
    debug_initial = BSP_DebugUart_GetCompletedCount();
    TEST_ASSERT_EQ_INT(BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART1, debug, 3U,
                                              &debug_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(try_usart2(bluetooth, 2U, &bluetooth_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(debug_ticket.instance, BSP_UART_INSTANCE_USART1);
    TEST_ASSERT_EQ_INT(bluetooth_ticket.instance, BSP_UART_INSTANCE_USART2);
    TEST_ASSERT_EQ_INT(debug_ticket.completed_target, debug_initial + 3U);
    TEST_ASSERT_EQ_INT(bluetooth_ticket.completed_target, bt_initial + 2U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);

    BSP_DebugUart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 1U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&debug_ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&bluetooth_ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), bt_initial);
    BSP_DebugUart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 1U);
    BSP_DebugUart_Poll();
    BSP_DebugUart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 2U);
    BSP_DebugUart_Poll();
    BSP_DebugUart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&debug_ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&bluetooth_ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), debug_initial + 3U);

    BSP_Uart_IrqHandler();
    BSP_Uart_TxPoll();
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&bluetooth_ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&debug_ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT(memcmp(fake_usart1_tx_captured, debug, sizeof(debug)) == 0);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, bluetooth, sizeof(bluetooth)) == 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
}

static void test_abort_and_reinitialization_invalidate_old_tickets(void)
{
    static const uint8_t pending_frame[] = {'p', 'e', 'n', 'd'};
    static const uint8_t old_complete_frame[] = {'o', 'l', 'd'};
    static const uint8_t fresh_frame[] = {'n', 'e', 'w'};
    Bsp_Uart_TxTicket_t old_pending;
    Bsp_Uart_TxTicket_t old_complete;
    Bsp_Uart_TxTicket_t fresh;
    uint32_t first_generation;

    reset_usart2();
    TEST_ASSERT_EQ_INT(try_usart2(pending_frame, 4U, &old_pending), BSP_UART_TX_ACCEPTED);
    first_generation = old_pending.generation;
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_pending), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_pending), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_pending), BSP_UART_TX_TICKET_INVALID);
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(try_usart2(old_complete_frame, 3U, &old_complete), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT(old_complete.generation != first_generation);
    complete_usart2_bytes(3U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_complete), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_complete), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_pending), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(try_usart2(fresh_frame, 3U, &fresh), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT(fresh.generation != old_complete.generation);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_pending), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_complete), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&fresh), BSP_UART_TX_TICKET_PENDING);
    complete_usart2_bytes(3U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&fresh), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&old_complete), BSP_UART_TX_TICKET_INVALID);
    check_usart2_capture(fresh_frame, 3U);
}

static void test_hal_busy_accepts_once_then_internal_poll_starts_without_duplicate(void)
{
    static const uint8_t frame[] = {'a', 'b', 'c'};
    Bsp_Uart_TxTicket_t ticket;
    uint32_t initial;

    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    fake_usart2_force_busy_remaining = 1;
    TEST_ASSERT_EQ_INT(try_usart2(frame, 3U, &ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(ticket.valid, 1);
    TEST_ASSERT_EQ_INT(ticket.completed_target, initial + 3U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_busy_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 125U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 2);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, frame[0]);
    complete_usart2_bytes(3U);
    check_usart2_capture(frame, 3U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 128U);
}

static void test_hal_start_failure_commits_once_but_ticket_is_invalid(void)
{
    static const uint8_t frame[] = {'X', 'Y', 'Z'};
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxTicket_t retry_ticket;
    uint32_t initial;

    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    fake_usart2_force_error_remaining = 1;
    TEST_ASSERT_EQ_INT(try_usart2(frame, 3U, &ticket), BSP_UART_TX_START_FAILED);
    TEST_ASSERT_EQ_INT(ticket.valid, 0);
    TEST_ASSERT_EQ_INT(ticket.completed_target, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_INVALID);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 125U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_complete_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    /* START_FAILED is committed: another call must not enqueue the same bytes again. */
    TEST_ASSERT_EQ_INT(try_usart2(frame, 3U, &retry_ticket), BSP_UART_TX_CHANNEL_ERROR);
    TEST_ASSERT_EQ_INT(retry_ticket.valid, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 125U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 128U);
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(try_usart2(frame, 3U, &ticket), BSP_UART_TX_ACCEPTED);
    complete_usart2_bytes(3U);
    check_usart2_capture(frame, 3U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_COMPLETE);
}

static void test_error_during_later_poll_marks_accepted_ticket_failed(void)
{
    static const uint8_t frame[] = {'D', 'E'};
    Bsp_Uart_TxTicket_t ticket;
    uint32_t initial;

    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)'Q'), ERR_OK);
    TEST_ASSERT_EQ_INT(try_usart2(frame, 2U, &ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(ticket.completed_target, initial + 3U);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial + 1U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    fake_usart2_force_error_remaining = 1;
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 2);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_FAILED);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial + 1U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 126U);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_INVALID);
}

static void test_tx_isr_completes_active_byte_before_hal_start_returns(void)
{
    static const uint8_t frame[] = {'A', 'B', 'C'};
    static const uint8_t prefixed[] = {'Q', 'A', 'B', 'C'};
    Bsp_Uart_TxTicket_t ticket;
    uint32_t initial;

    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    fake_usart2_complete_during_start_remaining = 1;
    TEST_ASSERT_EQ_INT(try_usart2(frame, 3U, &ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT(ticket.valid);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 1U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[0], (uint8_t)'A');
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial + 1U);
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 126U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'B');
    BSP_Uart_IrqHandler();
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'C');
    BSP_Uart_IrqHandler();
    check_usart2_capture(frame, 3U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_COMPLETE);

    /* Also complete the queued frame's first byte inside the HAL start triggered by Poll. */
    fake_uart2_reset_capture();
    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)'Q'), ERR_OK);
    TEST_ASSERT_EQ_INT(try_usart2(frame, 3U, &ticket), BSP_UART_TX_ACCEPTED);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial + 1U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    fake_usart2_complete_during_start_remaining = 1;
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), initial + 2U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 2U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[1], (uint8_t)'A');
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'B');
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'C');
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&ticket), BSP_UART_TX_TICKET_COMPLETE);
    check_usart2_capture(prefixed, (unsigned)sizeof(prefixed));
}

static void run_wrap_test(void)
{
    uint8_t first[8];
    uint8_t second[8];
    uint8_t expected[16];
    Bsp_Uart_TxTicket_t first_ticket;
    Bsp_Uart_TxTicket_t second_ticket;
    uint32_t initial;

    for (unsigned i = 0U; i < 8U; ++i) {
        first[i] = (uint8_t)('a' + i);
        second[i] = (uint8_t)('A' + i);
    }
    memcpy(expected, first, 8U);
    memcpy(&expected[8], second, 8U);
    reset_usart2();
    initial = BSP_Uart_GetTxCompletedCount();
    TEST_ASSERT_EQ_INT(initial, 0xFFFFFFF0U);
    TEST_ASSERT_EQ_INT(try_usart2(first, 8U, &first_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(try_usart2(second, 8U, &second_ticket), BSP_UART_TX_ACCEPTED);
    TEST_ASSERT_EQ_INT(first_ticket.completed_target, 0xFFFFFFF8U);
    TEST_ASSERT_EQ_INT(second_ticket.completed_target, 0x00000000U);

    for (unsigned i = 0U; i < 7U; ++i) {
        BSP_Uart_IrqHandler();
        if (i + 1U < 8U) { BSP_Uart_TxPoll(); }
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_PENDING);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_PENDING);
    }
    /* completed is now target-1, so an unsigned subtraction looks like 0xFFFFFFFF. */
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0xFFFFFFF7U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_IrqHandler(); /* first frame completes at 0xFFFFFFF8 */
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_PENDING);
    BSP_Uart_TxPoll();
    for (unsigned i = 0U; i < 8U; ++i) {
        BSP_Uart_IrqHandler();
        if (i + 1U < 8U) { BSP_Uart_TxPoll(); }
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_COMPLETE);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket),
                           (i + 1U == 8U) ? BSP_UART_TX_TICKET_COMPLETE
                                           : BSP_UART_TX_TICKET_PENDING);
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);
    /* A plain completed>=target test would wrongly report this high-target ticket pending. */
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&first_ticket), BSP_UART_TX_TICKET_COMPLETE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxTicketState(&second_ticket), BSP_UART_TX_TICKET_COMPLETE);
    check_usart2_capture(expected, 16U);
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "wrap") == 0) {
        run_wrap_test();
        TEST_SUMMARY();
    }

    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    test_invalid_parameters_leave_queue_untouched();
    reset_usart2();
    test_empty_queue_accept_then_complete_only_at_last_byte();
    test_active_byte_plus_exact_128_queue_and_no_space_unchanged();
    test_idle_128_frame_then_one_more_uses_ring_slot_freed_by_active();
    test_short_by_one_returns_no_space_and_retry_later_is_exactly_once();
    test_multiple_frames_fifo_and_per_frame_completion_targets();
    reset_usart2();
    test_instances_are_isolated_and_tickets_carry_instance();
    test_abort_and_reinitialization_invalidate_old_tickets();
    test_hal_busy_accepts_once_then_internal_poll_starts_without_duplicate();
    test_hal_start_failure_commits_once_but_ticket_is_invalid();
    test_error_during_later_poll_marks_accepted_ticket_failed();
    test_tx_isr_completes_active_byte_before_hal_start_returns();
    TEST_SUMMARY();
}
