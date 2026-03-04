/**
 * @file ns_core.c
 * @brief NS核心模块实现
 * 
 * 支持传统NS、DNN NS和混合模式
 */

#include "ns_core.h"
#include "noise_estimator.h"
#include "mmse_gain.h"
#include "../common/fft_wrapper.h"
#include "../common/filter.h"
#include "../platform/platform.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * NS核心内部结构
 *===========================================================================*/
struct ns_core {
    int sample_rate;
    int frame_size;
    int fft_size;
    int num_bins;
    ecnr_ns_config_t config;
    
    /* 处理模式 */
    ns_mode_t mode;
    float dnn_weight;           /* 混合模式DNN权重 */
    
    /* FFT */
    ecnr_fft_state_t *fft;
    
    /* 传统NS子模块 */
    noise_estimator_t *noise_est;
    mmse_gain_t *mmse;
    
    /* DNN子模块 */
    ns_dnn_t *dnn;
    float *dnn_output;          /* DNN输出缓冲 */
    
    /* 高通滤波 */
    ecnr_biquad_t hp_filter;
    
    /* STFT缓冲区 */
    float *input_buffer;
    float *output_buffer;
    float *overlap_buffer;
    float *window;
    
    /* 频域缓冲区 */
    ecnr_complex_t *spectrum;
    float *signal_power;
    float *noise_power;
    float *gain;
    
    /* 状态 */
    ecnr_ns_level_t level;
    float suppression_db;
    float last_vad;
};

/*============================================================================
 * 内部函数前向声明
 *===========================================================================*/
static void ns_core_process_traditional(ns_core_t *ns, const float *input, float *output, int samples);

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

ns_core_t* ns_core_create(int sample_rate, int frame_size, const ecnr_ns_config_t *config) {
    ns_core_t *ns = (ns_core_t*)ecnr_calloc(1, sizeof(ns_core_t));
    if (ns == NULL) return NULL;
    
    ns->sample_rate = sample_rate;
    ns->frame_size = frame_size;
    ns->fft_size = frame_size * 2;
    ns->num_bins = ns->fft_size / 2 + 1;
    
    if (config) {
        ns->config = *config;
    } else {
        ns->config.level = ECNR_NS_LEVEL_MODERATE;
        ns->config.enable_highpass = true;
        ns->config.highpass_cutoff_hz = 80.0f;
    }
    ns->level = ns->config.level;
    
    /* 创建FFT */
    ns->fft = ecnr_fft_create(ns->fft_size);
    if (ns->fft == NULL) goto error;
    
    /* 创建噪声估计器 */
    ns->noise_est = noise_estimator_create(ns->num_bins, sample_rate);
    if (ns->noise_est == NULL) goto error;
    
    /* 创建MMSE增益计算器 */
    ns->mmse = mmse_gain_create(ns->num_bins);
    if (ns->mmse == NULL) goto error;
    mmse_gain_set_level(ns->mmse, (int)ns->level);
    
    /* 初始化高通滤波器 */
    if (ns->config.enable_highpass) {
        ecnr_biquad_highpass_init(&ns->hp_filter, ns->config.highpass_cutoff_hz, (float)sample_rate);
    }
    
    /* 分配缓冲区 */
    ns->input_buffer = (float*)ecnr_aligned_malloc(sizeof(float) * ns->fft_size, ECNR_ALIGN_SIZE);
    ns->output_buffer = (float*)ecnr_aligned_malloc(sizeof(float) * ns->fft_size, ECNR_ALIGN_SIZE);
    ns->overlap_buffer = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    ns->window = (float*)ecnr_aligned_malloc(sizeof(float) * ns->fft_size, ECNR_ALIGN_SIZE);
    ns->spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(sizeof(ecnr_complex_t) * ns->num_bins, ECNR_ALIGN_SIZE);
    ns->signal_power = (float*)ecnr_aligned_malloc(sizeof(float) * ns->num_bins, ECNR_ALIGN_SIZE);
    ns->noise_power = (float*)ecnr_aligned_malloc(sizeof(float) * ns->num_bins, ECNR_ALIGN_SIZE);
    ns->gain = (float*)ecnr_aligned_malloc(sizeof(float) * ns->num_bins, ECNR_ALIGN_SIZE);
    
    if (!ns->input_buffer || !ns->output_buffer || !ns->overlap_buffer || !ns->window ||
        !ns->spectrum || !ns->signal_power || !ns->noise_power || !ns->gain) {
        goto error;
    }
    
    /* 生成窗函数 */
    ecnr_window_generate(ns->window, ns->fft_size, ECNR_WINDOW_SQRT_HANN);
    
    ns_core_reset(ns);
    return ns;
    
error:
    ns_core_destroy(ns);
    return NULL;
}

void ns_core_destroy(ns_core_t *ns) {
    if (ns == NULL) return;
    
    if (ns->fft) ecnr_fft_destroy(ns->fft);
    if (ns->noise_est) noise_estimator_destroy(ns->noise_est);
    if (ns->mmse) mmse_gain_destroy(ns->mmse);
    if (ns->dnn) ns_dnn_destroy(ns->dnn);
    
    if (ns->input_buffer) ecnr_aligned_free(ns->input_buffer);
    if (ns->output_buffer) ecnr_aligned_free(ns->output_buffer);
    if (ns->overlap_buffer) ecnr_aligned_free(ns->overlap_buffer);
    if (ns->window) ecnr_aligned_free(ns->window);
    if (ns->spectrum) ecnr_aligned_free(ns->spectrum);
    if (ns->signal_power) ecnr_aligned_free(ns->signal_power);
    if (ns->noise_power) ecnr_aligned_free(ns->noise_power);
    if (ns->gain) ecnr_aligned_free(ns->gain);
    if (ns->dnn_output) ecnr_aligned_free(ns->dnn_output);
    
    ecnr_free(ns);
}

void ns_core_reset(ns_core_t *ns) {
    if (ns == NULL) return;
    
    noise_estimator_reset(ns->noise_est);
    mmse_gain_reset(ns->mmse);
    ecnr_biquad_reset(&ns->hp_filter);
    
    if (ns->dnn) {
        ns_dnn_reset(ns->dnn);
    }
    
    ecnr_memzero(ns->input_buffer, sizeof(float) * ns->fft_size);
    ecnr_memzero(ns->overlap_buffer, sizeof(float) * ns->frame_size);
    ns->suppression_db = 0.0f;
    ns->last_vad = 0.0f;
}

void ns_core_process(ns_core_t *ns, const float *input, float *output, int samples) {
    if (ns == NULL || input == NULL || output == NULL) return;
    
    /* 如果关闭，直接复制 */
    if (ns->level == ECNR_NS_LEVEL_OFF) {
        memcpy(output, input, sizeof(float) * samples);
        return;
    }
    
    /* DNN模式: 直接使用DNN处理 */
    if (ns->mode == NS_MODE_DNN && ns->dnn != NULL) {
        /* 1. 高通滤波 */
        float *filtered = ns->output_buffer;
        if (ns->config.enable_highpass) {
            ecnr_biquad_process(&ns->hp_filter, input, filtered, samples);
        } else {
            memcpy(filtered, input, sizeof(float) * samples);
        }
        
        /* 2. DNN处理 */
        ns_dnn_process(ns->dnn, filtered, output, samples);
        ns->last_vad = ns_dnn_get_vad(ns->dnn);
        return;
    }
    
    /* 混合模式: 传统NS + DNN加权 */
    if (ns->mode == NS_MODE_HYBRID && ns->dnn != NULL) {
        /* 先执行传统NS处理 */
        ns_core_process_traditional(ns, input, output, samples);
        
        /* 执行DNN处理 */
        ns_dnn_process(ns->dnn, input, ns->dnn_output, samples);
        ns->last_vad = ns_dnn_get_vad(ns->dnn);
        
        /* 加权混合 */
        float w_dnn = ns->dnn_weight;
        float w_trad = 1.0f - w_dnn;
        for (int i = 0; i < samples; i++) {
            output[i] = w_trad * output[i] + w_dnn * ns->dnn_output[i];
        }
        return;
    }
    
    /* 传统模式 */
    ns_core_process_traditional(ns, input, output, samples);
}

/* 传统NS处理 (MCRA + MMSE) */
static void ns_core_process_traditional(ns_core_t *ns, const float *input, float *output, int samples) {
    int N = ns->frame_size;
    
    /* 1. 高通滤波 */
    float *filtered = ns->output_buffer;  /* 临时使用 */
    if (ns->config.enable_highpass) {
        ecnr_biquad_process(&ns->hp_filter, input, filtered, samples);
    } else {
        memcpy(filtered, input, sizeof(float) * samples);
    }
    
    /* 2. 准备FFT输入 (overlap-save) */
    memmove(ns->input_buffer, ns->input_buffer + N, sizeof(float) * N);
    memcpy(ns->input_buffer + N, filtered, sizeof(float) * N);
    
    /* 3. 加窗 */
    for (int i = 0; i < ns->fft_size; i++) {
        ns->output_buffer[i] = ns->input_buffer[i] * ns->window[i];
    }
    
    /* 4. FFT */
    ecnr_fft_forward(ns->fft, ns->output_buffer, ns->spectrum);
    
    /* 5. 计算功率谱 */
    for (int k = 0; k < ns->num_bins; k++) {
        ns->signal_power[k] = ecnr_complex_mag_sq(ns->spectrum[k]);
    }
    
    /* 6. 噪声估计 */
    noise_estimator_update(ns->noise_est, ns->signal_power, ns->num_bins);
    noise_estimator_get_noise(ns->noise_est, ns->noise_power, ns->num_bins);
    
    /* 7. 计算增益 */
    mmse_gain_compute(ns->mmse, ns->signal_power, ns->noise_power, ns->gain, ns->num_bins);
    
    /* 8. 应用增益 */
    for (int k = 0; k < ns->num_bins; k++) {
        ns->spectrum[k].re *= ns->gain[k];
        ns->spectrum[k].im *= ns->gain[k];
    }
    
    /* 9. IFFT */
    ecnr_fft_inverse(ns->fft, ns->spectrum, ns->output_buffer);
    
    /* 10. 加窗 + overlap-add */
    for (int i = 0; i < ns->fft_size; i++) {
        ns->output_buffer[i] *= ns->window[i];
    }
    
    for (int i = 0; i < N; i++) {
        output[i] = ns->output_buffer[N + i] + ns->overlap_buffer[i];
        ns->overlap_buffer[i] = ns->output_buffer[i];
    }
    
    /* 计算抑制量 */
    float gain_sum = 0.0f;
    for (int k = 0; k < ns->num_bins; k++) {
        gain_sum += ns->gain[k];
    }
    float avg_gain = gain_sum / ns->num_bins;
    ns->suppression_db = -20.0f * log10f(avg_gain + 1e-10f);
}

void ns_core_set_level(ns_core_t *ns, ecnr_ns_level_t level) {
    if (ns == NULL) return;
    ns->level = level;
    mmse_gain_set_level(ns->mmse, (int)level);
}

float ns_core_get_suppression(const ns_core_t *ns) {
    return ns ? ns->suppression_db : 0.0f;
}

/*============================================================================
 * 扩展API实现
 *===========================================================================*/

ns_core_t* ns_core_create_ex(int sample_rate, int frame_size, const ns_extended_config_t *config) {
    if (config == NULL) {
        return ns_core_create(sample_rate, frame_size, NULL);
    }
    
    /* 先创建基础NS */
    ns_core_t *ns = ns_core_create(sample_rate, frame_size, &config->basic);
    if (ns == NULL) {
        return NULL;
    }
    
    /* 设置模式 */
    ns->mode = config->mode;
    ns->dnn_weight = config->dnn_weight;
    
    /* 如果需要DNN，创建DNN模块 */
    if (config->mode == NS_MODE_DNN || config->mode == NS_MODE_HYBRID) {
        ns_dnn_config_t dnn_config = NS_DNN_CONFIG_DEFAULT;
        dnn_config.backend = config->dnn_backend;
        dnn_config.model_path = config->dnn_model_path;
        dnn_config.sample_rate = sample_rate;
        dnn_config.frame_size = frame_size;
        dnn_config.enable_hybrid = (config->mode == NS_MODE_HYBRID);
        dnn_config.dnn_weight = config->dnn_weight;
        
        ns->dnn = ns_dnn_create(&dnn_config);
        if (ns->dnn == NULL && config->mode == NS_MODE_DNN) {
            ECNR_LOG_WARN("Failed to create DNN NS, falling back to traditional");
            ns->mode = NS_MODE_TRADITIONAL;
        }
        
        /* 分配DNN输出缓冲区 */
        if (ns->dnn != NULL) {
            ns->dnn_output = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
            if (ns->dnn_output == NULL) {
                ns_dnn_destroy(ns->dnn);
                ns->dnn = NULL;
                ns->mode = NS_MODE_TRADITIONAL;
            }
        }
    }
    
    return ns;
}

int ns_core_set_mode(ns_core_t *ns, ns_mode_t mode) {
    if (ns == NULL) return -1;
    
    /* 如果切换到DNN模式但DNN未初始化，尝试创建 */
    if ((mode == NS_MODE_DNN || mode == NS_MODE_HYBRID) && ns->dnn == NULL) {
        ns_dnn_config_t dnn_config = NS_DNN_CONFIG_DEFAULT;
        dnn_config.sample_rate = ns->sample_rate;
        dnn_config.frame_size = ns->frame_size;
        dnn_config.backend = NS_DNN_BACKEND_RNNOISE;  /* 默认使用RNNoise */
        
        ns->dnn = ns_dnn_create(&dnn_config);
        if (ns->dnn == NULL) {
            ECNR_LOG_ERROR("Failed to create DNN for mode switch");
            return -1;
        }
        
        ns->dnn_output = (float*)ecnr_aligned_malloc(sizeof(float) * ns->frame_size, ECNR_ALIGN_SIZE);
        if (ns->dnn_output == NULL) {
            ns_dnn_destroy(ns->dnn);
            ns->dnn = NULL;
            return -1;
        }
    }
    
    ns->mode = mode;
    return 0;
}

ns_mode_t ns_core_get_mode(const ns_core_t *ns) {
    return ns ? ns->mode : NS_MODE_TRADITIONAL;
}

void ns_core_set_dnn_weight(ns_core_t *ns, float weight) {
    if (ns == NULL) return;
    
    if (weight < 0.0f) weight = 0.0f;
    if (weight > 1.0f) weight = 1.0f;
    
    ns->dnn_weight = weight;
    
    if (ns->dnn != NULL) {
        ns_dnn_set_weight(ns->dnn, weight);
    }
}

float ns_core_get_vad(const ns_core_t *ns) {
    if (ns == NULL) return 0.0f;
    
    /* 优先返回DNN的VAD */
    if (ns->dnn != NULL) {
        return ns_dnn_get_vad(ns->dnn);
    }
    
    return ns->last_vad;
}

bool ns_core_dnn_available(ns_dnn_backend_t backend) {
    return ns_dnn_backend_available(backend);
}
