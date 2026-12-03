/**
 * @file    error_code.h
 * @brief   统一错误码定义。
 *          全工程所有模块接口统一返回 ErrorCode_e，
 *          便于上层统一处理与日志输出。
 * @note    本文件不依赖任何 HAL 头，可用于 PC 端单元测试。
 */
#ifndef ERROR_CODE_H
#define ERROR_CODE_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 统一错误码枚举。
 *        0 恒表示成功；其余为错误/异常状态。
 */
typedef enum {
    ERR_OK              = 0,    /**< 成功 */
    ERR_NULL_PTR        = 1,    /**< 空指针 */
    ERR_INVALID_PARAM   = 2,    /**< 非法参数 */
    ERR_INVALID_STATE   = 3,    /**< 非法状态 */
    ERR_NOT_FOUND       = 4,    /**< 未找到目标 */
    ERR_NOT_SUPPORTED   = 5,    /**< 未支持/未实现 */
    ERR_TIMEOUT         = 6,    /**< 超时 */
    ERR_BUSY            = 7,    /**< 忙 */
    ERR_HW_FAULT        = 8,    /**< 硬件故障 */
    ERR_UNKNOWN         = 9     /**< 未知错误 */
} ErrorCode_e;

/**
 * @brief  获取错误码对应的简短名称字符串。
 * @param  code 错误码。
 * @return 指向静态字符串的指针（不可修改，恒非空）。
 */
const char *ErrorCode_Name(ErrorCode_e code);

#ifdef __cplusplus
}
#endif

#endif /* ERROR_CODE_H */
