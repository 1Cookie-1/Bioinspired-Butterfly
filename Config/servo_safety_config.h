/**
 * @file    servo_safety_config.h
 * @brief   舵机动作安全窗口配置；默认未确认、禁止任何 L/R/B 动作。
 *
 * 只有取得 PTK 7465 MG 正式数据并完成限流实物验证后，人工才能将
 * SERVO_SAFETY_RANGE_ENABLED 改为 1，并填写同一对已验证的上下限。
 * 商品资料的 500–2500 us 不是已验证安全范围，本文件不填这些默认值。
 * 自动化测试可使用编译定义覆盖，测试夹具数值不代表实物安全结论。
 */
#ifndef SERVO_SAFETY_CONFIG_H
#define SERVO_SAFETY_CONFIG_H

/** 1 才允许执行层写目标/启动；生产固件默认 0，未确认安全参数时禁止动作。 */
#ifndef SERVO_SAFETY_RANGE_ENABLED
#define SERVO_SAFETY_RANGE_ENABLED 0U
#endif

/** 已验证安全闭区间下限（微秒）；默认 0 仅表示未配置。 */
#ifndef SERVO_SAFETY_MIN_PULSE_US
#define SERVO_SAFETY_MIN_PULSE_US 0U
#endif

/** 已验证安全闭区间上限（微秒）；默认 0 仅表示未配置。 */
#ifndef SERVO_SAFETY_MAX_PULSE_US
#define SERVO_SAFETY_MAX_PULSE_US 0U
#endif

#endif /* SERVO_SAFETY_CONFIG_H */
