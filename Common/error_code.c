/**
 * @file    error_code.c
 * @brief   统一错误码实现：错误码 -> 名称字符串。
 * @note    本文件不依赖任何 HAL 头，可用于 PC 端单元测试。
 */
#include "error_code.h"

/**
 * @brief  获取错误码对应的简短名称字符串。
 * @param  code 错误码。
 * @return 指向静态字符串的指针（不可修改，恒非空）。
 */
const char *ErrorCode_Name(ErrorCode_e code)
{
    switch (code) {
    case ERR_OK:             return "OK";
    case ERR_NULL_PTR:       return "NULL_PTR";
    case ERR_INVALID_PARAM:  return "INVALID_PARAM";
    case ERR_INVALID_STATE:  return "INVALID_STATE";
    case ERR_NOT_FOUND:      return "NOT_FOUND";
    case ERR_NOT_SUPPORTED:  return "NOT_SUPPORTED";
    case ERR_TIMEOUT:        return "TIMEOUT";
    case ERR_BUSY:           return "BUSY";
    case ERR_HW_FAULT:       return "HW_FAULT";
    case ERR_UNKNOWN:        return "UNKNOWN";
    default:                 return "UNKNOWN";
    }
}
