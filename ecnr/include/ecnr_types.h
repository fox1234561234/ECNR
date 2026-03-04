/**
 * @file ecnr_types.h
 * @brief ECNR公共类型定义
 * 
 * 车载回声消除与噪声抑制算法 - 公共数据类型
 */

#ifndef ECNR_TYPES_H
#define ECNR_TYPES_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 版本信息
 *===========================================================================*/
#define ECNR_VERSION_MAJOR      1
#define ECNR_VERSION_MINOR      0
#define ECNR_VERSION_PATCH      0

/*============================================================================
 * 基础常量定义
 *===========================================================================*/
#define ECNR_MAX_SAMPLE_RATE    48000   /* 最大采样率 */
#define ECNR_MIN_SAMPLE_RATE    8000    /* 最小采样率 */
#define ECNR_MAX_FRAME_MS       20      /* 最大帧长(ms) */
#define ECNR_MIN_FRAME_MS       10      /* 最小帧长(ms) */
#define ECNR_MAX_CHANNELS       2       /* 最大通道数 */
#define ECNR_MAX_ECHO_TAIL_MS   300     /* 最大回声尾长(ms) */
#define ECNR_MIN_ECHO_TAIL_MS   50      /* 最小回声尾长(ms) */

/*============================================================================
 * 错误码定义
 *===========================================================================*/
typedef enum {
    ECNR_OK                     = 0,    /* 成功 */
    ECNR_ERR_NULL_POINTER       = -1,   /* 空指针错误 */
    ECNR_ERR_INVALID_PARAM      = -2,   /* 无效参数 */
    ECNR_ERR_OUT_OF_MEMORY      = -3,   /* 内存不足 */
    ECNR_ERR_NOT_INITIALIZED    = -4,   /* 未初始化 */
    ECNR_ERR_INVALID_STATE      = -5,   /* 无效状态 */
    ECNR_ERR_SAMPLE_RATE        = -6,   /* 不支持的采样率 */
    ECNR_ERR_FRAME_SIZE         = -7,   /* 无效帧大小 */
    ECNR_ERR_INTERNAL           = -99   /* 内部错误 */
} ecnr_error_t;

/*============================================================================
 * 采样率枚举
 *===========================================================================*/
typedef enum {
    ECNR_SAMPLE_RATE_8K  = 8000,
    ECNR_SAMPLE_RATE_16K = 16000,
    ECNR_SAMPLE_RATE_32K = 32000,
    ECNR_SAMPLE_RATE_48K = 48000
} ecnr_sample_rate_t;

/*============================================================================
 * MIC配置枚举
 *===========================================================================*/
typedef enum {
    ECNR_MIC_SINGLE = 1,    /* 单MIC模式 */
    ECNR_MIC_DUAL   = 2     /* 双MIC模式 */
} ecnr_mic_mode_t;

/*============================================================================
 * 噪声抑制等级
 *===========================================================================*/
typedef enum {
    ECNR_NS_LEVEL_OFF       = 0,    /* 关闭 */
    ECNR_NS_LEVEL_LOW       = 1,    /* 轻度 */
    ECNR_NS_LEVEL_MODERATE  = 2,    /* 中度 */
    ECNR_NS_LEVEL_HIGH      = 3,    /* 重度 */
    ECNR_NS_LEVEL_VERY_HIGH = 4     /* 激进 */
} ecnr_ns_level_t;

/*============================================================================
 * AEC模式
 *===========================================================================*/
typedef enum {
    ECNR_AEC_MODE_OFF       = 0,    /* 关闭 */
    ECNR_AEC_MODE_LOW       = 1,    /* 轻度抑制 */
    ECNR_AEC_MODE_MODERATE  = 2,    /* 中度抑制 */
    ECNR_AEC_MODE_HIGH      = 3     /* 高度抑制 */
} ecnr_aec_mode_t;

/*============================================================================
 * 处理状态
 *===========================================================================*/
typedef enum {
    ECNR_STATE_IDLE         = 0,    /* 空闲 */
    ECNR_STATE_PROCESSING   = 1,    /* 处理中 */
    ECNR_STATE_CONVERGED    = 2     /* 已收敛 */
} ecnr_state_t;

/*============================================================================
 * 复数类型定义 (用于频域处理)
 *===========================================================================*/
typedef struct {
    float re;   /* 实部 */
    float im;   /* 虚部 */
} ecnr_complex_t;

/*============================================================================
 * 句柄类型定义
 *===========================================================================*/
typedef void* ecnr_handle_t;

/*============================================================================
 * 音频帧结构
 *===========================================================================*/
typedef struct {
    int16_t *data;          /* 音频数据指针 */
    size_t   samples;       /* 采样点数 */
    uint8_t  channels;      /* 通道数 */
} ecnr_audio_frame_t;

/*============================================================================
 * 统计信息结构
 *===========================================================================*/
typedef struct {
    float echo_return_loss;         /* 回声回损 (dB) */
    float echo_return_loss_enh;     /* 回声回损增强 (dB) */
    float noise_suppression;        /* 噪声抑制量 (dB) */
    float signal_level;             /* 信号电平 (dBFS) */
    float noise_level;              /* 噪声电平 (dBFS) */
    bool  double_talk_detected;     /* 是否检测到双讲 */
    bool  near_end_active;          /* 近端是否激活 */
    bool  far_end_active;           /* 远端是否激活 */
    uint32_t frame_count;           /* 已处理帧数 */
    uint32_t delay_samples;         /* 估计的延迟采样数 */
} ecnr_stats_t;

/*============================================================================
 * 内联工具函数
 *===========================================================================*/

/**
 * @brief 计算给定采样率和帧长的采样点数
 */
static inline size_t ecnr_calc_frame_samples(uint32_t sample_rate, uint16_t frame_ms) {
    return (size_t)(sample_rate * frame_ms / 1000);
}

/**
 * @brief 复数乘法
 */
static inline ecnr_complex_t ecnr_complex_mul(ecnr_complex_t a, ecnr_complex_t b) {
    ecnr_complex_t result;
    result.re = a.re * b.re - a.im * b.im;
    result.im = a.re * b.im + a.im * b.re;
    return result;
}

/**
 * @brief 复数共轭
 */
static inline ecnr_complex_t ecnr_complex_conj(ecnr_complex_t a) {
    ecnr_complex_t result;
    result.re = a.re;
    result.im = -a.im;
    return result;
}

/**
 * @brief 复数模的平方
 */
static inline float ecnr_complex_mag_sq(ecnr_complex_t a) {
    return a.re * a.re + a.im * a.im;
}

#ifdef __cplusplus
}
#endif

#endif /* ECNR_TYPES_H */
