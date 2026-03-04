/**
 * @file rnnoise_adapter.h
 * @brief RNNoise后端适配器接口
 * 
 * 提供RNNoise (Mozilla)模型的适配层
 * 
 * RNNoise特点:
 * - 基于GRU的轻量级降噪模型
 * - 模型大小约90KB
 * - 支持48kHz采样率
 * - 10ms帧处理
 * - 提供VAD输出
 * 
 * 集成方式:
 * 1. 下载RNNoise源码: https://github.com/xiph/rnnoise
 * 2. 编译生成librnnoise.a
 * 3. 定义ECNR_ENABLE_RNNOISE编译选项
 * 4. 链接rnnoise库
 */

#ifndef ECNR_RNNOISE_ADAPTER_H
#define ECNR_RNNOISE_ADAPTER_H

#include "ns_dnn.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * RNNoise配置
 *===========================================================================*/

/* RNNoise固定参数 */
#define RNNOISE_SAMPLE_RATE     48000   /* RNNoise原生采样率 */
#define RNNOISE_FRAME_SIZE      480     /* 10ms @ 48kHz */
#define RNNOISE_BANDS           22      /* ERB频带数 */

/**
 * @brief RNNoise适配器配置
 */
typedef struct {
    int target_sample_rate;     /* 目标采样率 (8k/16k/48k) */
    bool enable_resample;       /* 启用重采样 (非48k时需要) */
    const char *model_path;     /* 自定义模型路径 (NULL=内置) */
} rnnoise_adapter_config_t;

/*============================================================================
 * RNNoise适配器API
 *===========================================================================*/

#ifdef ECNR_ENABLE_RNNOISE

/**
 * @brief 获取RNNoise后端操作函数集
 * @return 后端操作指针
 */
const ns_dnn_backend_ops_t* ns_dnn_get_rnnoise_ops(void);

/**
 * @brief 创建RNNoise适配器
 * @param config 配置参数
 * @return 适配器句柄
 */
void* rnnoise_adapter_create(const rnnoise_adapter_config_t *config);

/**
 * @brief 销毁RNNoise适配器
 */
void rnnoise_adapter_destroy(void *adapter);

/**
 * @brief 处理一帧音频
 * @param adapter 适配器句柄
 * @param input   输入帧 (浮点, 支持不同采样率)
 * @param output  输出帧
 * @param samples 采样点数
 * @return 0成功
 */
int rnnoise_adapter_process(void *adapter, const float *input, float *output, int samples);

/**
 * @brief 获取VAD概率
 */
float rnnoise_adapter_get_vad(void *adapter);

/**
 * @brief 获取频带增益
 * @param adapter   适配器句柄
 * @param gains     输出增益数组
 * @param num_bands 频带数 (最大22)
 * @return 实际频带数
 */
int rnnoise_adapter_get_gains(void *adapter, float *gains, int num_bands);

#else /* !ECNR_ENABLE_RNNOISE */

/* RNNoise未启用时的占位声明 */
static inline const ns_dnn_backend_ops_t* ns_dnn_get_rnnoise_ops(void) { return NULL; }

#endif /* ECNR_ENABLE_RNNOISE */

#ifdef __cplusplus
}
#endif

#endif /* ECNR_RNNOISE_ADAPTER_H */
