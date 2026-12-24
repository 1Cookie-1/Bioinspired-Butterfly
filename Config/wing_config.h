/**
 * @file    wing_config.h
 * @brief   First-version fixed flapping preset configuration.
 *
 * The default production values are deliberately UNSET sentinels.
 * They are NOT servo specifications or mechanically validated wing limits.
 * Real frequency, phase and pulse endpoints must be confirmed before a
 * production build enables this preset. Host tests may override all values
 * with clearly synthetic compile definitions; those values never belong here.
 */
#ifndef WING_CONFIG_H
#define WING_CONFIG_H

#ifndef WING_PRESET_CONFIGURED
#define WING_PRESET_CONFIGURED 0U
#endif

/* Zero means "not configured", not a pulse or timing parameter. */
#ifndef WING_PRESET_PERIOD_MS
#define WING_PRESET_PERIOD_MS 0U
#endif
#ifndef WING_PRESET_UPDATE_MS
#define WING_PRESET_UPDATE_MS 0U
#endif
#ifndef WING_PRESET_RIGHT_PHASE_MS
#define WING_PRESET_RIGHT_PHASE_MS 0U
#endif
#ifndef WING_PRESET_LEFT_MIN_US
#define WING_PRESET_LEFT_MIN_US 0U
#endif
#ifndef WING_PRESET_LEFT_MAX_US
#define WING_PRESET_LEFT_MAX_US 0U
#endif
#ifndef WING_PRESET_RIGHT_MIN_US
#define WING_PRESET_RIGHT_MIN_US 0U
#endif
#ifndef WING_PRESET_RIGHT_MAX_US
#define WING_PRESET_RIGHT_MAX_US 0U
#endif

#if (WING_PRESET_CONFIGURED != 0U) && (WING_PRESET_CONFIGURED != 1U)
#error "WING_PRESET_CONFIGURED must be 0 or 1."
#endif

#endif /* WING_CONFIG_H */
