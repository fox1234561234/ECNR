/**
 * @file ecnr_config.h
 * @brief ECNR配置参数定义
 * 
 * 车载回声消除与噪声抑制算法 - 配置结构定义
 */

#ifndef ECNR_CONFIG_H
#define ECNR_CONFIG_H

#include "ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * AEC配置结构
 *===========================================================================*/
typedef struct {
    uint16_t echo_tail_ms;          /* 回声尾长 (50-300ms), 默认150ms */
    ecnr_aec_mode_t mode;           /* AEC模式 */
    bool enable_nlp;                /* 是否启用非线性处理 */
    bool enable_delay_agnostic;     /* 是否启用自动延迟估计 */
    float initial_delay_ms;         /* 初始延迟估计值 (ms) */
} ecnr_aec_config_t;

/*============================================================================
 * NS配置结构
 *===========================================================================*/
typedef struct {
    ecnr_ns_level_t level;          /* 噪声抑制等级 */
    bool enable_highpass;           /* 是否启用高通滤波 */
    float highpass_cutoff_hz;       /* 高通截止频率 */
} ecnr_ns_config_t;

/*============================================================================
 * AGC配置结构
 *===========================================================================*/
typedef struct {
    bool enable;                    /* 是否启用AGC */
    float target_level_dbfs;        /* 目标电平 (dBFS), 默认-3dB */
    float compression_ratio;        /* 压缩比 */
    float attack_time_ms;           /* 启动时间 (ms) */
    float release_time_ms;          /* 释放时间 (ms) */
} ecnr_agc_config_t;

/*============================================================================
 * 波束成形配置结构 (双MIC模式)
 *===========================================================================*/
typedef struct {
    float mic_distance_mm;          /* MIC间距 (mm), 典型40-80mm */
    float target_angle_deg;         /* 目标方向角度 (度), 0为正前方 */
    bool enable_adaptive;           /* 是否启用自适应波束成形 */
} ecnr_bf_config_t;

/*============================================================================
 * ECNR主配置结构
 *===========================================================================*/
typedef struct {
    /* 基础参数 */
    uint32_t sample_rate;           /* 采样率: 8000/16000/32000/48000 */
    uint16_t frame_ms;              /* 帧长: 10或20ms */
    ecnr_mic_mode_t mic_mode;       /* MIC模式: 单MIC或双MIC */
    
    /* 模块配置 */
    ecnr_aec_config_t aec;          /* AEC配置 */
    ecnr_ns_config_t ns;            /* NS配置 */
    ecnr_agc_config_t agc;          /* AGC配置 */
    ecnr_bf_config_t bf;            /* 波束成形配置 (双MIC时有效) */
    
    /* 调试选项 */
    bool enable_debug_output;       /* 是否启用调试输出 */
} ecnr_config_t;

/*============================================================================
 * 默认配置宏
 *===========================================================================*/

/* AEC默认配置 */
#define ECNR_AEC_CONFIG_DEFAULT {           \
    .echo_tail_ms = 150,                    \
    .mode = ECNR_AEC_MODE_MODERATE,         \
    .enable_nlp = true,                     \
    .enable_delay_agnostic = true,          \
    .initial_delay_ms = 0.0f                \
}

/* NS默认配置 */
#define ECNR_NS_CONFIG_DEFAULT {            \
    .level = ECNR_NS_LEVEL_MODERATE,        \
    .enable_highpass = true,                \
    .highpass_cutoff_hz = 80.0f             \
}

/* AGC默认配置 */
#define ECNR_AGC_CONFIG_DEFAULT {           \
    .enable = false,                        \
    .target_level_dbfs = -3.0f,             \
    .compression_ratio = 2.0f,              \
    .attack_time_ms = 5.0f,                 \
    .release_time_ms = 50.0f                \
}

/* 波束成形默认配置 */
#define ECNR_BF_CONFIG_DEFAULT {            \
    .mic_distance_mm = 60.0f,               \
    .target_angle_deg = 0.0f,               \
    .enable_adaptive = false                \
}

/* ECNR完整默认配置 (单MIC, 16kHz) */
#define ECNR_CONFIG_DEFAULT {               \
    .sample_rate = 16000,                   \
    .frame_ms = 10,                         \
    .mic_mode = ECNR_MIC_SINGLE,            \
    .aec = ECNR_AEC_CONFIG_DEFAULT,         \
    .ns = ECNR_NS_CONFIG_DEFAULT,           \
    .agc = ECNR_AGC_CONFIG_DEFAULT,         \
    .bf = ECNR_BF_CONFIG_DEFAULT,           \
    .enable_debug_output = false            \
}

/*============================================================================
 * 配置辅助函数
 *===========================================================================*/

/**
 * @brief 初始化默认配置
 * @param config 配置结构指针
 */
static inline void ecnr_config_init_default(ecnr_config_t *config) {
    if (config == NULL) return;
    
    config->sample_rate = 16000;
    config->frame_ms = 10;
    config->mic_mode = ECNR_MIC_SINGLE;
    
    /* AEC配置 */
    config->aec.echo_tail_ms = 150;
    config->aec.mode = ECNR_AEC_MODE_MODERATE;
    config->aec.enable_nlp = true;
    config->aec.enable_delay_agnostic = true;
    config->aec.initial_delay_ms = 0.0f;
    
    /* NS配置 */
    config->ns.level = ECNR_NS_LEVEL_MODERATE;
    config->ns.enable_highpass = true;
    config->ns.highpass_cutoff_hz = 80.0f;
    
    /* AGC配置 */
    config->agc.enable = false;
    config->agc.target_level_dbfs = -3.0f;
    config->agc.compression_ratio = 2.0f;
    config->agc.attack_time_ms = 5.0f;
    config->agc.release_time_ms = 50.0f;
    
    /* 波束成形配置 */
    config->bf.mic_distance_mm = 60.0f;
    config->bf.target_angle_deg = 0.0f;
    config->bf.enable_adaptive = false;
    
    config->enable_debug_output = false;
}

/**
 * @brief 验证配置参数有效性
 * @param config 配置结构指针
 * @return ECNR_OK 表示有效, 其他为错误码
 */
static inline ecnr_error_t ecnr_config_validate(const ecnr_config_t *config) {
    if (config == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    /* 验证采样率 */
    if (config->sample_rate != 8000 && 
        config->sample_rate != 16000 &&
        config->sample_rate != 32000 && 
        config->sample_rate != 48000) {
        return ECNR_ERR_SAMPLE_RATE;
    }
    
    /* 验证帧长 */
    if (config->frame_ms != 10 && config->frame_ms != 20) {
        return ECNR_ERR_FRAME_SIZE;
    }
    
    /* 验证MIC模式 */
    if (config->mic_mode != ECNR_MIC_SINGLE && 
        config->mic_mode != ECNR_MIC_DUAL) {
        return ECNR_ERR_INVALID_PARAM;
    }
    
    /* 验证回声尾长 */
    if (config->aec.echo_tail_ms < ECNR_MIN_ECHO_TAIL_MS ||
        config->aec.echo_tail_ms > ECNR_MAX_ECHO_TAIL_MS) {
        return ECNR_ERR_INVALID_PARAM;
    }
    
    return ECNR_OK;
}

#ifdef __cplusplus
}
#endif

#endif /* ECNR_CONFIG_H */
