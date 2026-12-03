#ifndef BUTTERFLY_COMMON_TYPES_H
#define BUTTERFLY_COMMON_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* 各层统一使用 C11 标准定宽整数、bool 和 size_t，不暴露 HAL 类型。 */
typedef uint32_t TimeMs_t;

#endif
