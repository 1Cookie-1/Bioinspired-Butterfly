/**
 * @file    jy61_diag.h
 * @brief   Independent, temporary USART1 diagnostics for the JY61P attitude
 *          service. Disabled unless JY61_DIAG_ENABLE is explicitly set to 1.
 */
#ifndef JY61_DIAG_H
#define JY61_DIAG_H

#include "common_types.h"
#include "jy61_diag_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Clear diagnostic scheduling/pending state. Safe and inert when disabled. */
void Jy61Diag_Init(void);

/**
 * Main-loop only. When enabled, captures at most one AttitudeService snapshot
 * and its statistics per JY61_DIAG_PERIOD_MS, plus BSP runtime register
 * diagnostics. It formats at most eight bounded ASCII frames per capture:
 * four periodic base lines, one-shot config/first-raw lines when available,
 * and raw counters at most once per 1000 ms after the first raw error. Each
 * call submits at most one whole frame to USART1 debug TX. NO_SPACE retains
 * the complete pending set for later calls. Never waits for TXE/TC and never
 * touches USART2, USART3 registers, or servo state.
 */
void Jy61Diag_Poll(TimeMs_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* JY61_DIAG_H */
