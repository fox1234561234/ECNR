/**
 * @file platform_windows.c
 * @brief 平台抽象层 - Windows实现
 */

#include "platform.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>

#ifdef ECNR_PLATFORM_WINDOWS
#include <windows.h>

/*============================================================================
 * 全局变量
 *===========================================================================*/
static ecnr_log_callback_t g_log_callback = NULL;

/*============================================================================
 * 内存管理函数实现
 *===========================================================================*/

void* ecnr_malloc(size_t size) {
    if (size == 0) {
        return NULL;
    }
    return malloc(size);
}

void* ecnr_aligned_malloc(size_t size, size_t alignment) {
    if (size == 0 || alignment == 0) {
        return NULL;
    }
    
    /* 确保alignment是2的幂 */
    if ((alignment & (alignment - 1)) != 0) {
        return NULL;
    }
    
    return _aligned_malloc(size, alignment);
}

void* ecnr_calloc(size_t count, size_t size) {
    if (count == 0 || size == 0) {
        return NULL;
    }
    return calloc(count, size);
}

void* ecnr_realloc(void *ptr, size_t size) {
    return realloc(ptr, size);
}

void ecnr_free(void *ptr) {
    if (ptr != NULL) {
        free(ptr);
    }
}

void ecnr_aligned_free(void *ptr) {
    if (ptr != NULL) {
        _aligned_free(ptr);
    }
}

/*============================================================================
 * 内存操作函数实现
 *===========================================================================*/

void* ecnr_memcpy(void *dst, const void *src, size_t size) {
    return memcpy(dst, src, size);
}

void* ecnr_memmove(void *dst, const void *src, size_t size) {
    return memmove(dst, src, size);
}

void* ecnr_memset(void *ptr, int value, size_t size) {
    return memset(ptr, value, size);
}

void ecnr_memzero(void *ptr, size_t size) {
    memset(ptr, 0, size);
}

/*============================================================================
 * 数学函数实现
 *===========================================================================*/

float ecnr_sqrtf(float x) {
    return sqrtf(x);
}

float ecnr_logf(float x) {
    return logf(x);
}

float ecnr_expf(float x) {
    return expf(x);
}

float ecnr_sinf(float x) {
    return sinf(x);
}

float ecnr_cosf(float x) {
    return cosf(x);
}

float ecnr_atan2f(float y, float x) {
    return atan2f(y, x);
}

int ecnr_roundf(float x) {
    return (int)roundf(x);
}

/*============================================================================
 * 时间函数实现
 *===========================================================================*/

uint64_t ecnr_get_time_ms(void) {
    return (uint64_t)GetTickCount64();
}

uint64_t ecnr_get_time_us(void) {
    LARGE_INTEGER freq, count;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&count);
    return (uint64_t)(count.QuadPart * 1000000 / freq.QuadPart);
}

/*============================================================================
 * 调试函数实现
 *===========================================================================*/

void ecnr_set_log_callback(ecnr_log_callback_t callback) {
    g_log_callback = callback;
}

void ecnr_log(ecnr_log_level_t level, const char *fmt, ...) {
    char buffer[512];
    va_list args;
    
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    
    if (g_log_callback != NULL) {
        g_log_callback(level, buffer);
    } else {
        /* 默认输出到调试窗口和stderr */
        const char *level_str = "UNKNOWN";
        switch (level) {
            case ECNR_LOG_DEBUG: level_str = "DEBUG"; break;
            case ECNR_LOG_INFO:  level_str = "INFO";  break;
            case ECNR_LOG_WARN:  level_str = "WARN";  break;
            case ECNR_LOG_ERROR: level_str = "ERROR"; break;
        }
        
        char output[600];
        snprintf(output, sizeof(output), "[ECNR][%s] %s\n", level_str, buffer);
        
        /* 输出到调试器 */
        OutputDebugStringA(output);
        
        /* 输出到stderr */
        fprintf(stderr, "%s", output);
    }
}

#endif /* ECNR_PLATFORM_WINDOWS */
