/**
 * @file rnnoise_adapter.c
 * @brief RNNoise后端适配器实现
 * 
 * 条件编译：需要定义ECNR_ENABLE_RNNOISE并链接librnnoise
 */

#include "rnnoise_adapter.h"
#include "../platform/platform.h"
#include <string.h>

#ifdef ECNR_ENABLE_RNNOISE

/* 
 * RNNoise头文件
 * 需要将rnnoise源码中的rnnoise.h复制到third_party/rnnoise/
 */
#include <rnnoise.h>

/*============================================================================
 * RNNoise适配器内部结构
 *===========================================================================*/

typedef struct {
    DenoiseState *rnn_state;    /* RNNoise状态 */
    int target_sample_rate;     /* 目标采样率 */
    
    /* 重采样相关 (当目标采样率非48kHz时) */
    bool need_resample;
    float *resample_in;         /* 上采样缓冲 */
    float *resample_out;        /* 下采样缓冲 */
    int resample_in_size;
    int resample_out_size;
    
    /* 状态 */
    float last_vad;
    float gains[RNNOISE_BANDS];
} rnnoise_adapter_t;

/*============================================================================
 * 简单线性重采样
 * 
 * 注意: 这是简化实现，生产环境建议使用更高质量的重采样器
 *===========================================================================*/

static void resample_linear(const float *input, int in_samples, 
                            float *output, int out_samples) {
    if (in_samples == out_samples) {
        memcpy(output, input, sizeof(float) * out_samples);
        return;
    }
    
    float ratio = (float)(in_samples - 1) / (out_samples - 1);
    
    for (int i = 0; i < out_samples; i++) {
        float pos = i * ratio;
        int idx = (int)pos;
        float frac = pos - idx;
        
        if (idx >= in_samples - 1) {
            output[i] = input[in_samples - 1];
        } else {
            output[i] = input[idx] * (1.0f - frac) + input[idx + 1] * frac;
        }
    }
}

/*============================================================================
 * ns_dnn_backend_ops_t 回调实现
 *===========================================================================*/

static void* rnnoise_backend_init(const char *model_path, int sample_rate, void *user_data) {
    (void)model_path;  /* RNNoise使用内置模型 */
    (void)user_data;
    
    rnnoise_adapter_t *adapter = (rnnoise_adapter_t*)ecnr_calloc(1, sizeof(rnnoise_adapter_t));
    if (adapter == NULL) {
        return NULL;
    }
    
    /* 创建RNNoise状态 */
    adapter->rnn_state = rnnoise_create(NULL);
    if (adapter->rnn_state == NULL) {
        ecnr_free(adapter);
        return NULL;
    }
    
    adapter->target_sample_rate = sample_rate;
    adapter->last_vad = 0.0f;
    
    /* 判断是否需要重采样 */
    if (sample_rate != RNNOISE_SAMPLE_RATE) {
        adapter->need_resample = true;
        
        /* 计算缓冲区大小 */
        /* 假设目标帧大小为10ms */
        int target_frame_size = sample_rate / 100;  /* 10ms */
        
        adapter->resample_in_size = RNNOISE_FRAME_SIZE;
        adapter->resample_out_size = target_frame_size;
        
        adapter->resample_in = (float*)ecnr_aligned_malloc(
            sizeof(float) * RNNOISE_FRAME_SIZE, ECNR_ALIGN_SIZE);
        adapter->resample_out = (float*)ecnr_aligned_malloc(
            sizeof(float) * RNNOISE_FRAME_SIZE, ECNR_ALIGN_SIZE);
        
        if (adapter->resample_in == NULL || adapter->resample_out == NULL) {
            rnnoise_destroy(adapter->rnn_state);
            if (adapter->resample_in) ecnr_aligned_free(adapter->resample_in);
            if (adapter->resample_out) ecnr_aligned_free(adapter->resample_out);
            ecnr_free(adapter);
            return NULL;
        }
    } else {
        adapter->need_resample = false;
    }
    
    /* 初始化增益数组 */
    for (int i = 0; i < RNNOISE_BANDS; i++) {
        adapter->gains[i] = 1.0f;
    }
    
    return adapter;
}

static void rnnoise_backend_destroy(void *handle) {
    rnnoise_adapter_t *adapter = (rnnoise_adapter_t*)handle;
    if (adapter == NULL) return;
    
    if (adapter->rnn_state) {
        rnnoise_destroy(adapter->rnn_state);
    }
    
    if (adapter->resample_in) ecnr_aligned_free(adapter->resample_in);
    if (adapter->resample_out) ecnr_aligned_free(adapter->resample_out);
    
    ecnr_free(adapter);
}

static void rnnoise_backend_reset(void *handle) {
    rnnoise_adapter_t *adapter = (rnnoise_adapter_t*)handle;
    if (adapter == NULL) return;
    
    /* RNNoise没有显式reset，重新创建状态 */
    if (adapter->rnn_state) {
        rnnoise_destroy(adapter->rnn_state);
        adapter->rnn_state = rnnoise_create(NULL);
    }
    
    adapter->last_vad = 0.0f;
}

static int rnnoise_backend_process(void *handle, const float *input, float *output, int samples) {
    rnnoise_adapter_t *adapter = (rnnoise_adapter_t*)handle;
    if (adapter == NULL || adapter->rnn_state == NULL) {
        return -1;
    }
    
    float vad_prob;
    
    if (adapter->need_resample) {
        /* 上采样到48kHz */
        resample_linear(input, samples, adapter->resample_in, RNNOISE_FRAME_SIZE);
        
        /* RNNoise需要缩放到[-32768, 32767]范围 */
        for (int i = 0; i < RNNOISE_FRAME_SIZE; i++) {
            adapter->resample_in[i] *= 32767.0f;
        }
        
        /* 处理 */
        vad_prob = rnnoise_process_frame(adapter->rnn_state, 
                                          adapter->resample_out, 
                                          adapter->resample_in);
        
        /* 缩放回[-1, 1] */
        for (int i = 0; i < RNNOISE_FRAME_SIZE; i++) {
            adapter->resample_out[i] /= 32767.0f;
        }
        
        /* 下采样回目标采样率 */
        resample_linear(adapter->resample_out, RNNOISE_FRAME_SIZE, output, samples);
    } else {
        /* 直接处理48kHz数据 */
        /* 复制到临时缓冲区并缩放 */
        float temp_in[RNNOISE_FRAME_SIZE];
        float temp_out[RNNOISE_FRAME_SIZE];
        
        int process_samples = (samples < RNNOISE_FRAME_SIZE) ? samples : RNNOISE_FRAME_SIZE;
        
        for (int i = 0; i < process_samples; i++) {
            temp_in[i] = input[i] * 32767.0f;
        }
        
        vad_prob = rnnoise_process_frame(adapter->rnn_state, temp_out, temp_in);
        
        for (int i = 0; i < process_samples; i++) {
            output[i] = temp_out[i] / 32767.0f;
        }
    }
    
    adapter->last_vad = vad_prob;
    
    return 0;
}

static float rnnoise_backend_get_vad(void *handle) {
    rnnoise_adapter_t *adapter = (rnnoise_adapter_t*)handle;
    if (adapter == NULL) return 0.0f;
    return adapter->last_vad;
}

static int rnnoise_backend_get_gains(void *handle, float *gains, int num_bands) {
    rnnoise_adapter_t *adapter = (rnnoise_adapter_t*)handle;
    if (adapter == NULL || gains == NULL) return -1;
    
    /* RNNoise内部增益无法直接获取，返回上次计算的估计值 */
    int copy_bands = (num_bands < RNNOISE_BANDS) ? num_bands : RNNOISE_BANDS;
    memcpy(gains, adapter->gains, sizeof(float) * copy_bands);
    
    return copy_bands;
}

static void rnnoise_backend_get_info(ns_dnn_model_info_t *info) {
    if (info == NULL) return;
    
    info->name = "RNNoise";
    info->version = "0.4.1";
    info->sample_rate = RNNOISE_SAMPLE_RATE;
    info->frame_size = RNNOISE_FRAME_SIZE;
    info->lookahead = 0;
    info->model_size_bytes = 90 * 1024;  /* 约90KB */
    info->state_size_bytes = 32 * 1024;  /* 约32KB状态 */
    info->supports_vad = true;
}

/*============================================================================
 * 后端操作函数集
 *===========================================================================*/

static const ns_dnn_backend_ops_t g_rnnoise_ops = {
    .init = rnnoise_backend_init,
    .destroy = rnnoise_backend_destroy,
    .reset = rnnoise_backend_reset,
    .process = rnnoise_backend_process,
    .get_gains = rnnoise_backend_get_gains,
    .get_vad = rnnoise_backend_get_vad,
    .get_info = rnnoise_backend_get_info
};

/*============================================================================
 * 公共API
 *===========================================================================*/

const ns_dnn_backend_ops_t* ns_dnn_get_rnnoise_ops(void) {
    return &g_rnnoise_ops;
}

void* rnnoise_adapter_create(const rnnoise_adapter_config_t *config) {
    if (config == NULL) {
        return rnnoise_backend_init(NULL, 16000, NULL);
    }
    return rnnoise_backend_init(config->model_path, config->target_sample_rate, NULL);
}

void rnnoise_adapter_destroy(void *adapter) {
    rnnoise_backend_destroy(adapter);
}

int rnnoise_adapter_process(void *adapter, const float *input, float *output, int samples) {
    return rnnoise_backend_process(adapter, input, output, samples);
}

float rnnoise_adapter_get_vad(void *adapter) {
    return rnnoise_backend_get_vad(adapter);
}

int rnnoise_adapter_get_gains(void *adapter, float *gains, int num_bands) {
    return rnnoise_backend_get_gains(adapter, gains, num_bands);
}

#endif /* ECNR_ENABLE_RNNOISE */
