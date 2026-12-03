/**
 * @file    common_types.h
 * @brief   公共数据类型定义。
 *          提供全工程通用的基础类型，避免各模块重复定义。
 * @note    本文件不依赖任何 HAL 头，可用于 PC 端单元测试。
 */
#ifndef COMMON_TYPES_H
#define COMMON_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 毫秒时间戳类型，用于全工程统一的时间表示 */
typedef uint32_t TimeMs_t;

/** 通用长度/计数类型 */
typedef uint32_t Count_t;

#ifdef __cplusplus
}
#endif

#endif /* COMMON_TYPES_H */
