/**
 * @file    jy61_diag_config.h
 * @brief   Temporary JY61P diagnostic output configuration. Disabled by default.
 */
#ifndef JY61_DIAG_CONFIG_H
#define JY61_DIAG_CONFIG_H

#ifndef JY61_DIAG_ENABLE
#define JY61_DIAG_ENABLE 0
#endif

#ifndef JY61_DIAG_PERIOD_MS
#define JY61_DIAG_PERIOD_MS 200U
#endif

#if (JY61_DIAG_ENABLE != 0) && (JY61_DIAG_ENABLE != 1)
#error "JY61_DIAG_ENABLE must be 0 or 1."
#endif

#if JY61_DIAG_ENABLE && ((JY61_DIAG_PERIOD_MS < 100U) || (JY61_DIAG_PERIOD_MS > 200U))
#error "Enabled diagnostic period must stay within 100..200 ms."
#endif

#endif /* JY61_DIAG_CONFIG_H */
