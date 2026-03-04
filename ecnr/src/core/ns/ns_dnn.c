/**
 * @file ns_dnn.c
 * @brief DNN降噪模块框架实现
 * 
 * 提供DNN降噪的抽象层实现，支持多种后端
 */

#include "ns_dnn.h"
#include "../platform/platform.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * 内部结构定义
 *===========================================================================*/

struct ns_dnn {
    ns_dnn_config_t config;
    
    /* 后端句柄和操作 */
    void *backend_handle;
    const ns_dnn_backend_ops_t *ops;
    
    /* 模型信息 */
    ns_dnn_model_info_t model_info;
    
    /* 内部缓冲区 */
    float *input_buffer;
    float *output_buffer;
    int buffer_size;
    
    /* 状态 */
    float last_vad;
    bool initialized;
};

/*============================================================================
 * 全局后端注册表
 *===========================================================================*/

static const ns_dnn_backend_ops_t *g_backend_registry[NS_DNN_BACKEND_COUNT] = {NULL};

/*============================================================================
 * 后端名称
 *===========================================================================*/

static const char* g_backend_names[] = {
    "none",
    "rnnoise",
    "nsnet2",
    "custom"
};

/*============================================================================
 * 空后端 (占位实现)
 *===========================================================================*/

static void* stub_init(const char *model_path, int sample_rate, void *user_data) {
    (void)model_path;
    (void)sample_rate;
    (void)user_data;
    /* 返回非NULL以表示"成功"，实际不做任何处理 */
    return (void*)1;
}

static void stub_destroy(void *handle) {
    (void)handle;
}

static void stub_reset(void *handle) {
    (void)handle;
}

static int stub_process(void *handle, const float *input, float *output, int samples) {
    (void)handle;
    /* 直接复制输入到输出 (bypass) */
    if (input != output) {
        memcpy(output, input, sizeof(float) * samples);
    }
    return 0;
}

static void stub_get_info(ns_dnn_model_info_t *info) {
    if (info) {
        info->name = "stub";
        info->version = "0.0.0";
        info->sample_rate = 16000;
        info->frame_size = 160;
        info->lookahead = 0;
        info->model_size_bytes = 0;
        info->state_size_bytes = 0;
        info->supports_vad = false;
    }
}

static const ns_dnn_backend_ops_t g_stub_ops = {
    .init = stub_init,
    .destroy = stub_destroy,
    .reset = stub_reset,
    .process = stub_process,
    .get_gains = NULL,
    .get_vad = NULL,
    .get_info = stub_get_info
};

/*============================================================================
 * 公共API实现
 *===========================================================================*/

ns_dnn_t* ns_dnn_create(const ns_dnn_config_t *config) {
    if (config == NULL) {
        return NULL;
    }
    
    ns_dnn_t *dnn = (ns_dnn_t*)ecnr_calloc(1, sizeof(ns_dnn_t));
    if (dnn == NULL) {
        return NULL;
    }
    
    /* 复制配置 */
    memcpy(&dnn->config, config, sizeof(ns_dnn_config_t));
    
    /* 选择后端 */
    const ns_dnn_backend_ops_t *ops = NULL;
    
    switch (config->backend) {
        case NS_DNN_BACKEND_NONE:
            /* 使用空后端 */
            ops = &g_stub_ops;
            break;
            
        case NS_DNN_BACKEND_RNNOISE:
#ifdef ECNR_ENABLE_RNNOISE
            ops = ns_dnn_get_rnnoise_ops();
#else
            ECNR_LOG_WARN("RNNoise backend not compiled, using stub");
            ops = &g_stub_ops;
#endif
            break;
            
        case NS_DNN_BACKEND_NSNET2:
#ifdef ECNR_ENABLE_NSNET2
            ops = ns_dnn_get_nsnet2_ops();
#else
            ECNR_LOG_WARN("NSNet2 backend not compiled, using stub");
            ops = &g_stub_ops;
#endif
            break;
            
        case NS_DNN_BACKEND_CUSTOM:
            if (config->custom_ops != NULL) {
                ops = config->custom_ops;
            } else {
                ECNR_LOG_ERROR("Custom backend specified but no ops provided");
                ecnr_free(dnn);
                return NULL;
            }
            break;
            
        default:
            /* 查找注册的后端 */
            if (config->backend < NS_DNN_BACKEND_COUNT && 
                g_backend_registry[config->backend] != NULL) {
                ops = g_backend_registry[config->backend];
            } else {
                ECNR_LOG_ERROR("Unknown backend type: %d", config->backend);
                ecnr_free(dnn);
                return NULL;
            }
            break;
    }
    
    dnn->ops = ops;
    
    /* 初始化后端 */
    if (ops->init != NULL) {
        dnn->backend_handle = ops->init(
            config->model_path,
            config->sample_rate,
            config->custom_user_data
        );
        
        if (dnn->backend_handle == NULL && config->backend != NS_DNN_BACKEND_NONE) {
            ECNR_LOG_ERROR("Failed to initialize DNN backend");
            ecnr_free(dnn);
            return NULL;
        }
    }
    
    /* 获取模型信息 */
    if (ops->get_info != NULL) {
        ops->get_info(&dnn->model_info);
    }
    
    /* 分配内部缓冲区 */
    dnn->buffer_size = config->frame_size;
    dnn->input_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * dnn->buffer_size, ECNR_ALIGN_SIZE);
    dnn->output_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * dnn->buffer_size, ECNR_ALIGN_SIZE);
    
    if (dnn->input_buffer == NULL || dnn->output_buffer == NULL) {
        ns_dnn_destroy(dnn);
        return NULL;
    }
    
    dnn->last_vad = 0.0f;
    dnn->initialized = true;
    
    ECNR_LOG_INFO("DNN NS created: backend=%s, sample_rate=%d, frame_size=%d",
                  ns_dnn_backend_name(config->backend),
                  config->sample_rate,
                  config->frame_size);
    
    return dnn;
}

void ns_dnn_destroy(ns_dnn_t *dnn) {
    if (dnn == NULL) return;
    
    /* 销毁后端 */
    if (dnn->ops != NULL && dnn->ops->destroy != NULL && dnn->backend_handle != NULL) {
        dnn->ops->destroy(dnn->backend_handle);
    }
    
    /* 释放缓冲区 */
    if (dnn->input_buffer) ecnr_aligned_free(dnn->input_buffer);
    if (dnn->output_buffer) ecnr_aligned_free(dnn->output_buffer);
    
    ecnr_free(dnn);
}

void ns_dnn_reset(ns_dnn_t *dnn) {
    if (dnn == NULL) return;
    
    if (dnn->ops != NULL && dnn->ops->reset != NULL && dnn->backend_handle != NULL) {
        dnn->ops->reset(dnn->backend_handle);
    }
    
    dnn->last_vad = 0.0f;
}

int ns_dnn_process(ns_dnn_t *dnn, const float *input, float *output, int samples) {
    if (dnn == NULL || input == NULL || output == NULL) {
        return -1;
    }
    
    if (dnn->ops == NULL || dnn->ops->process == NULL) {
        /* 无后端，直接复制 */
        if (input != output) {
            memcpy(output, input, sizeof(float) * samples);
        }
        return 0;
    }
    
    /* 调用后端处理 */
    int ret = dnn->ops->process(dnn->backend_handle, input, output, samples);
    
    /* 更新VAD */
    if (dnn->config.use_dnn_vad && dnn->ops->get_vad != NULL) {
        dnn->last_vad = dnn->ops->get_vad(dnn->backend_handle);
    }
    
    return ret;
}

int ns_dnn_process_i16(ns_dnn_t *dnn, const int16_t *input, int16_t *output, int samples) {
    if (dnn == NULL || input == NULL || output == NULL) {
        return -1;
    }
    
    if (samples > dnn->buffer_size) {
        ECNR_LOG_ERROR("Frame size %d exceeds buffer size %d", samples, dnn->buffer_size);
        return -1;
    }
    
    /* 转换为浮点 */
    const float scale_in = 1.0f / 32768.0f;
    for (int i = 0; i < samples; i++) {
        dnn->input_buffer[i] = input[i] * scale_in;
    }
    
    /* 处理 */
    int ret = ns_dnn_process(dnn, dnn->input_buffer, dnn->output_buffer, samples);
    if (ret != 0) {
        return ret;
    }
    
    /* 转换回int16 */
    const float scale_out = 32767.0f;
    for (int i = 0; i < samples; i++) {
        float sample = dnn->output_buffer[i] * scale_out;
        /* 限幅 */
        if (sample > 32767.0f) sample = 32767.0f;
        if (sample < -32768.0f) sample = -32768.0f;
        output[i] = (int16_t)sample;
    }
    
    return 0;
}

float ns_dnn_get_vad(const ns_dnn_t *dnn) {
    if (dnn == NULL) return 0.0f;
    return dnn->last_vad;
}

int ns_dnn_get_gains(const ns_dnn_t *dnn, float *gains, int num_bands) {
    if (dnn == NULL || gains == NULL) return -1;
    
    if (dnn->ops != NULL && dnn->ops->get_gains != NULL && dnn->backend_handle != NULL) {
        return dnn->ops->get_gains(dnn->backend_handle, gains, num_bands);
    }
    
    /* 不支持，返回全1 */
    for (int i = 0; i < num_bands; i++) {
        gains[i] = 1.0f;
    }
    return num_bands;
}

void ns_dnn_set_weight(ns_dnn_t *dnn, float weight) {
    if (dnn == NULL) return;
    
    if (weight < 0.0f) weight = 0.0f;
    if (weight > 1.0f) weight = 1.0f;
    
    dnn->config.dnn_weight = weight;
}

int ns_dnn_get_model_info(const ns_dnn_t *dnn, ns_dnn_model_info_t *info) {
    if (dnn == NULL || info == NULL) return -1;
    
    memcpy(info, &dnn->model_info, sizeof(ns_dnn_model_info_t));
    return 0;
}

/*============================================================================
 * 后端注册API
 *===========================================================================*/

int ns_dnn_register_backend(ns_dnn_backend_t backend_id, const ns_dnn_backend_ops_t *ops) {
    if (backend_id >= NS_DNN_BACKEND_COUNT || ops == NULL) {
        return -1;
    }
    
    /* 检查必要的回调 */
    if (ops->init == NULL || ops->destroy == NULL || ops->process == NULL) {
        ECNR_LOG_ERROR("Backend must implement init, destroy, and process");
        return -1;
    }
    
    g_backend_registry[backend_id] = ops;
    ECNR_LOG_INFO("Registered DNN backend: %s", ns_dnn_backend_name(backend_id));
    
    return 0;
}

bool ns_dnn_backend_available(ns_dnn_backend_t backend_id) {
    switch (backend_id) {
        case NS_DNN_BACKEND_NONE:
            return true;
            
        case NS_DNN_BACKEND_RNNOISE:
#ifdef ECNR_ENABLE_RNNOISE
            return true;
#else
            return false;
#endif
            
        case NS_DNN_BACKEND_NSNET2:
#ifdef ECNR_ENABLE_NSNET2
            return true;
#else
            return false;
#endif
            
        case NS_DNN_BACKEND_CUSTOM:
            return true;  /* 总是可用，需要提供ops */
            
        default:
            if (backend_id < NS_DNN_BACKEND_COUNT) {
                return g_backend_registry[backend_id] != NULL;
            }
            return false;
    }
}

const char* ns_dnn_backend_name(ns_dnn_backend_t backend_id) {
    if (backend_id < NS_DNN_BACKEND_COUNT) {
        return g_backend_names[backend_id];
    }
    return "unknown";
}
