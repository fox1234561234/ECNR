/**
 * @file cng.h
 * @brief CNG (Comfort Noise Generation) 舒适噪声生成模块
 * 
 * 参考WebRTC CNG实现，生成舒适噪声填充静音段
 * 
 * 功能:
 * - 噪声特征估计和跟踪
 * - 舒适噪声合成
 * - 噪声电平平滑过渡
 */

#ifndef ECNR_CNG_H
#define ECNR_CNG_H

#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 常量定义
 *===========================================================================*/

/* 最大频带数 */
#define CNG_MAX_BANDS           16

/* 默认参数 */
#define CNG_DEFAULT_MIN_LEVEL   (-50.0f)    /* 最小噪声电平 (dBFS) */
#define CNG_DEFAULT_MAX_LEVEL   (-20.0f)    /* 最大噪声电平 (dBFS) */

/*============================================================================
 * 数据结构
 *===========================================================================*/

/**
 * @brief CNG配置
 */
typedef struct {
    float min_noise_level_db;       /* 最小噪声电平 (dBFS) */
    float max_noise_level_db;       /* 最大噪声电平 (dBFS) */
    float smoothing_time_ms;        /* 平滑时间常数 */
    bool enable_spectral_shaping;   /* 启用频谱塑形 */
} cng_config_t;

/**
 * @brief CNG状态信息
 */
typedef struct {
    float current_level_db;         /* 当前噪声电平 */
    bool is_generating;             /* 是否正在生成 */
} cng_state_info_t;

/* CNG句柄 */
typedef struct cng_core cng_core_t;

/*============================================================================
 * 生命周期管理
 *===========================================================================*/

/**
 * @brief 创建CNG实例
 * 
 * @param sample_rate 采样率
 * @param frame_size  帧大小
 * @return CNG句柄
 */
cng_core_t* cng_create(int sample_rate, int frame_size);

/**
 * @brief 创建CNG实例 (带配置)
 */
cng_core_t* cng_create_ex(int sample_rate, int frame_size, const cng_config_t *config);

/**
 * @brief 销毁CNG实例
 */
void cng_destroy(cng_core_t *cng);

/**
 * @brief 重置CNG状态
 */
void cng_reset(cng_core_t *cng);

/*============================================================================
 * 处理接口
 *===========================================================================*/

/**
 * @brief 更新噪声特征 (从输入信号学习)
 * 
 * @param cng     CNG句柄
 * @param input   输入信号 (应为噪声或静音段)
 * @param samples 采样点数
 */
void cng_update_noise(cng_core_t *cng, const float *input, int samples);

/**
 * @brief 生成舒适噪声
 * 
 * @param cng     CNG句柄
 * @param output  输出缓冲区
 * @param samples 采样点数
 */
void cng_generate(cng_core_t *cng, float *output, int samples);

/**
 * @brief 处理一帧 (根据VAD自动切换)
 * 
 * @param cng       CNG句柄
 * @param input     输入信号
 * @param output    输出信号
 * @param samples   采样点数
 * @param is_speech VAD结果 (true=语音, false=静音)
 */
void cng_process(cng_core_t *cng, const float *input, float *output, int samples, bool is_speech);

/*============================================================================
 * 参数设置
 *===========================================================================*/

/**
 * @brief 设置目标噪声电平
 */
void cng_set_level(cng_core_t *cng, float level_db);

/**
 * @brief 获取当前噪声电平
 */
float cng_get_level(const cng_core_t *cng);

/**
 * @brief 获取状态信息
 */
void cng_get_state(const cng_core_t *cng, cng_state_info_t *state);

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief 初始化默认配置
 */
void cng_config_init_default(cng_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_CNG_H */
