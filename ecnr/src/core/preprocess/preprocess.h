/**
 * @file preprocess.h
 * @brief 音频预处理模块
 * 
 * 功能:
 * - 高通滤波 (去除低频噪声)
 * - DC去除 (去除直流偏置)
 * - 预加重 (增强高频)
 * - 去预加重 (后处理还原)
 */

#ifndef ECNR_PREPROCESS_H
#define ECNR_PREPROCESS_H

#include "../../include/ecnr_types.h"
#include "../../include/ecnr_tuning.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 常量定义
 *===========================================================================*/

/* 默认参数 */
#define PREPROCESS_DEFAULT_HPF_FREQ     80.0f   /* 高通截止频率 */
#define PREPROCESS_DEFAULT_DC_ALPHA     0.995f  /* DC去除系数 */
#define PREPROCESS_DEFAULT_PREEMP_COEFF 0.97f   /* 预加重系数 */

/*============================================================================
 * 数据结构
 *===========================================================================*/

/**
 * @brief 预处理配置
 */
typedef struct {
    /* 高通滤波 */
    bool enable_highpass;           /* 启用高通滤波 */
    float highpass_freq_hz;         /* 截止频率 (Hz) */
    int highpass_order;             /* 滤波器阶数 (1-4) */
    
    /* DC去除 */
    bool enable_dc_removal;         /* 启用DC去除 */
    float dc_removal_alpha;         /* DC去除系数 */
    
    /* 预加重 */
    bool enable_preemphasis;        /* 启用预加重 */
    float preemphasis_coeff;        /* 预加重系数 */
} preprocess_config_t;

/* 预处理句柄 */
typedef struct preprocess preprocess_t;

/*============================================================================
 * 生命周期管理
 *===========================================================================*/

/**
 * @brief 创建预处理实例
 * 
 * @param sample_rate 采样率
 * @param config      配置，NULL使用默认
 * @return 预处理句柄
 */
preprocess_t* preprocess_create(int sample_rate, const preprocess_config_t *config);

/**
 * @brief 从调音参数创建
 */
preprocess_t* preprocess_create_from_tuning(int sample_rate, const ecnr_preprocess_tuning_t *tuning);

/**
 * @brief 销毁预处理实例
 */
void preprocess_destroy(preprocess_t *pp);

/**
 * @brief 重置预处理状态
 */
void preprocess_reset(preprocess_t *pp);

/*============================================================================
 * 处理接口
 *===========================================================================*/

/**
 * @brief 处理一帧数据 (浮点)
 * 
 * @param pp      预处理句柄
 * @param input   输入数据
 * @param output  输出数据
 * @param samples 采样点数
 */
void preprocess_process(preprocess_t *pp, const float *input, float *output, int samples);

/**
 * @brief 仅高通滤波
 */
void preprocess_highpass(preprocess_t *pp, const float *input, float *output, int samples);

/**
 * @brief 仅DC去除
 */
void preprocess_dc_remove(preprocess_t *pp, const float *input, float *output, int samples);

/**
 * @brief 仅预加重
 */
void preprocess_preemphasis(preprocess_t *pp, const float *input, float *output, int samples);

/**
 * @brief 去预加重 (后处理)
 */
void preprocess_deemphasis(preprocess_t *pp, const float *input, float *output, int samples);

/*============================================================================
 * 参数设置
 *===========================================================================*/

/**
 * @brief 设置高通截止频率
 */
void preprocess_set_highpass_freq(preprocess_t *pp, float freq_hz);

/**
 * @brief 启用/禁用各功能
 */
void preprocess_enable_highpass(preprocess_t *pp, bool enable);
void preprocess_enable_dc_removal(preprocess_t *pp, bool enable);
void preprocess_enable_preemphasis(preprocess_t *pp, bool enable);

/**
 * @brief 更新完整配置
 */
void preprocess_update_config(preprocess_t *pp, const preprocess_config_t *config);

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief 初始化默认配置
 */
void preprocess_config_init_default(preprocess_config_t *config);

/**
 * @brief 从调音参数转换配置
 */
void preprocess_config_from_tuning(preprocess_config_t *config, const ecnr_preprocess_tuning_t *tuning);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_PREPROCESS_H */
