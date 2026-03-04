/**
 * @file platform.h
 * @brief 平台抽象层接口定义
 * 
 * 提供跨平台的内存分配、同步原语等基础功能
 */

#ifndef ECNR_PLATFORM_H
#define ECNR_PLATFORM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 平台检测宏
 *===========================================================================*/
#if defined(__linux__) || defined(__ANDROID__)
    #define ECNR_PLATFORM_LINUX     1
#elif defined(_WIN32) || defined(_WIN64)
    #define ECNR_PLATFORM_WINDOWS   1
#elif defined(__APPLE__)
    #define ECNR_PLATFORM_MACOS     1
#else
    #define ECNR_PLATFORM_GENERIC   1
#endif

/* SIMD支持检测 */
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
    #define ECNR_HAVE_NEON          1
#endif

#if defined(__SSE__) || defined(__SSE2__)
    #define ECNR_HAVE_SSE           1
#endif

/*============================================================================
 * 内存对齐宏
 *===========================================================================*/
#define ECNR_ALIGN_SIZE             16      /* 默认对齐字节数 */

#ifdef _MSC_VER
    #define ECNR_ALIGNED(x)         __declspec(align(x))
#else
    #define ECNR_ALIGNED(x)         __attribute__((aligned(x)))
#endif

/*============================================================================
 * 内存管理函数
 *===========================================================================*/

/**
 * @brief 分配内存
 * @param size 字节数
 * @return 内存指针, 失败返回NULL
 */
void* ecnr_malloc(size_t size);

/**
 * @brief 分配对齐内存
 * @param size      字节数
 * @param alignment 对齐字节数 (必须是2的幂)
 * @return 内存指针, 失败返回NULL
 */
void* ecnr_aligned_malloc(size_t size, size_t alignment);

/**
 * @brief 分配并清零内存
 * @param count 元素个数
 * @param size  每个元素的字节数
 * @return 内存指针, 失败返回NULL
 */
void* ecnr_calloc(size_t count, size_t size);

/**
 * @brief 重新分配内存
 * @param ptr  原内存指针
 * @param size 新的字节数
 * @return 内存指针, 失败返回NULL
 */
void* ecnr_realloc(void *ptr, size_t size);

/**
 * @brief 释放内存
 * @param ptr 内存指针
 */
void ecnr_free(void *ptr);

/**
 * @brief 释放对齐内存
 * @param ptr 内存指针
 */
void ecnr_aligned_free(void *ptr);

/*============================================================================
 * 内存操作函数
 *===========================================================================*/

/**
 * @brief 内存复制
 */
void* ecnr_memcpy(void *dst, const void *src, size_t size);

/**
 * @brief 内存移动 (支持重叠)
 */
void* ecnr_memmove(void *dst, const void *src, size_t size);

/**
 * @brief 内存设置
 */
void* ecnr_memset(void *ptr, int value, size_t size);

/**
 * @brief 内存清零
 */
void ecnr_memzero(void *ptr, size_t size);

/*============================================================================
 * 数学函数
 *===========================================================================*/

/**
 * @brief 快速平方根
 */
float ecnr_sqrtf(float x);

/**
 * @brief 快速对数
 */
float ecnr_logf(float x);

/**
 * @brief 快速指数
 */
float ecnr_expf(float x);

/**
 * @brief 快速正弦
 */
float ecnr_sinf(float x);

/**
 * @brief 快速余弦
 */
float ecnr_cosf(float x);

/**
 * @brief 快速反正切
 */
float ecnr_atan2f(float y, float x);

/**
 * @brief 快速取整
 */
int ecnr_roundf(float x);

/**
 * @brief 最小值
 */
static inline float ecnr_minf(float a, float b) {
    return (a < b) ? a : b;
}

/**
 * @brief 最大值
 */
static inline float ecnr_maxf(float a, float b) {
    return (a > b) ? a : b;
}

/**
 * @brief 限幅
 */
static inline float ecnr_clampf(float x, float min_val, float max_val) {
    return ecnr_minf(ecnr_maxf(x, min_val), max_val);
}

/**
 * @brief 绝对值
 */
static inline float ecnr_fabsf(float x) {
    return (x < 0.0f) ? -x : x;
}

/*============================================================================
 * 时间函数
 *===========================================================================*/

/**
 * @brief 获取当前时间戳 (毫秒)
 */
uint64_t ecnr_get_time_ms(void);

/**
 * @brief 获取高精度时间戳 (微秒)
 */
uint64_t ecnr_get_time_us(void);

/*============================================================================
 * 调试函数
 *===========================================================================*/

/**
 * @brief 日志输出级别
 */
typedef enum {
    ECNR_LOG_DEBUG = 0,
    ECNR_LOG_INFO  = 1,
    ECNR_LOG_WARN  = 2,
    ECNR_LOG_ERROR = 3
} ecnr_log_level_t;

/**
 * @brief 日志输出回调类型
 */
typedef void (*ecnr_log_callback_t)(ecnr_log_level_t level, const char *msg);

/**
 * @brief 设置日志回调
 */
void ecnr_set_log_callback(ecnr_log_callback_t callback);

/**
 * @brief 日志输出
 */
void ecnr_log(ecnr_log_level_t level, const char *fmt, ...);

/* 便捷日志宏 */
#define ECNR_LOG_D(fmt, ...) ecnr_log(ECNR_LOG_DEBUG, fmt, ##__VA_ARGS__)
#define ECNR_LOG_I(fmt, ...) ecnr_log(ECNR_LOG_INFO,  fmt, ##__VA_ARGS__)
#define ECNR_LOG_W(fmt, ...) ecnr_log(ECNR_LOG_WARN,  fmt, ##__VA_ARGS__)
#define ECNR_LOG_E(fmt, ...) ecnr_log(ECNR_LOG_ERROR, fmt, ##__VA_ARGS__)

/*============================================================================
 * 断言宏
 *===========================================================================*/
#ifdef ECNR_DEBUG
    #define ECNR_ASSERT(cond) \
        do { \
            if (!(cond)) { \
                ecnr_log(ECNR_LOG_ERROR, "Assertion failed: %s, file %s, line %d", \
                         #cond, __FILE__, __LINE__); \
            } \
        } while(0)
#else
    #define ECNR_ASSERT(cond) ((void)0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* ECNR_PLATFORM_H */
