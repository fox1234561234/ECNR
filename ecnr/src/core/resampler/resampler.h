/**
 * @file resampler.h
 * @brief 采样率转换模块
 * 
 * 支持车载场景常用采样率转换:
 * - 8kHz  (蓝牙HFP)
 * - 16kHz (蓝牙mSBC, 语音识别)
 * - 44.1kHz/48kHz (系统音频)
 * 
 * 采用多相滤波器实现，支持任意整数比率转换
 */

#ifndef ECNR_RESAMPLER_H
#define ECNR_RESAMPLER_H

#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 常量定义
 *===========================================================================*/

/* 最大滤波器阶数 */
#define RESAMPLER_MAX_FILTER_LEN    48

/* 支持的采样率 */
#define RESAMPLER_RATE_8K           8000
#define RESAMPLER_RATE_16K          16000
#define RESAMPLER_RATE_32K          32000
#define RESAMPLER_RATE_44K          44100
#define RESAMPLER_RATE_48K          48000

/*============================================================================
 * 数据结构
 *===========================================================================*/

/**
 * @brief Resampler质量等级
 */
typedef enum {
    RESAMPLER_QUALITY_LOW = 0,      /* 低质量，低延迟 */
    RESAMPLER_QUALITY_MEDIUM,       /* 中等质量 */
    RESAMPLER_QUALITY_HIGH,         /* 高质量 */
    RESAMPLER_QUALITY_VERY_HIGH     /* 最高质量 */
} resampler_quality_t;

/**
 * @brief Resampler配置
 */
typedef struct {
    int input_rate;                 /* 输入采样率 */
    int output_rate;                /* 输出采样率 */
    resampler_quality_t quality;    /* 质量等级 */
    int num_channels;               /* 通道数 (1 或 2) */
} resampler_config_t;

/* Resampler句柄 */
typedef struct resampler resampler_t;

/*============================================================================
 * 生命周期管理
 *===========================================================================*/

/**
 * @brief 创建Resampler实例
 * 
 * @param input_rate  输入采样率
 * @param output_rate 输出采样率
 * @param quality     质量等级
 * @return Resampler句柄，失败返回NULL
 */
resampler_t* resampler_create(int input_rate, int output_rate, resampler_quality_t quality);

/**
 * @brief 创建Resampler实例 (完整配置)
 */
resampler_t* resampler_create_ex(const resampler_config_t *config);

/**
 * @brief 销毁Resampler实例
 */
void resampler_destroy(resampler_t *rs);

/**
 * @brief 重置Resampler状态
 */
void resampler_reset(resampler_t *rs);

/*============================================================================
 * 处理接口
 *===========================================================================*/

/**
 * @brief 处理音频数据 (int16格式)
 * 
 * @param rs           Resampler句柄
 * @param input        输入数据
 * @param input_frames 输入帧数
 * @param output       输出数据
 * @param output_frames 输出帧数 (输入时为缓冲区大小，输出时为实际输出帧数)
 * @return 0成功, -1失败
 */
int resampler_process(resampler_t *rs, 
                      const int16_t *input, int input_frames,
                      int16_t *output, int *output_frames);

/**
 * @brief 处理音频数据 (浮点格式)
 */
int resampler_process_float(resampler_t *rs,
                            const float *input, int input_frames,
                            float *output, int *output_frames);

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief 计算输出帧数
 * 
 * @param rs           Resampler句柄
 * @param input_frames 输入帧数
 * @return 输出帧数
 */
int resampler_get_output_frames(const resampler_t *rs, int input_frames);

/**
 * @brief 获取处理延迟 (采样点数)
 */
int resampler_get_delay(const resampler_t *rs);

/**
 * @brief 检查采样率是否支持
 */
int resampler_is_rate_supported(int sample_rate);

/**
 * @brief 初始化默认配置
 */
void resampler_config_init_default(resampler_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_RESAMPLER_H */
