/**
 * @file cng.c
 * @brief CNG舒适噪声生成模块实现
 * 
 * 实现基于噪声特征学习的舒适噪声生成
 */

#include "cng.h"
#include "../platform/platform.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* 随机数种子 */
#define CNG_RAND_SEED       12345

/* LPC阶数 */
#define CNG_LPC_ORDER       10

/*============================================================================
 * 内部结构
 *===========================================================================*/

struct cng_core {
    int sample_rate;
    int frame_size;
    cng_config_t config;
    
    /* 噪声特征 */
    float noise_level_db;           /* 估计的噪声电平 */
    float target_level_db;          /* 目标电平 */
    float current_level_lin;        /* 当前线性电平 */
    
    /* 频谱特征 (简化的LPC参数) */
    float lpc_coeffs[CNG_LPC_ORDER];
    float lpc_state[CNG_LPC_ORDER];
    
    /* 随机数生成器状态 */
    uint32_t rand_state;
    
    /* 平滑系数 */
    float smooth_coeff;
    
    /* 状态 */
    bool is_generating;
    int frame_count;
    
    /* 上一帧能量 (用于平滑过渡) */
    float prev_energy;
};

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief dB转线性
 */
static float db_to_linear(float db) {
    return powf(10.0f, db / 20.0f);
}

/**
 * @brief 线性转dB
 */
static float linear_to_db(float linear) {
    if (linear < 1e-10f) return -100.0f;
    return 20.0f * log10f(linear);
}

/**
 * @brief 简单的线性同余随机数生成器
 */
static float cng_random(cng_core_t *cng) {
    cng->rand_state = cng->rand_state * 1103515245 + 12345;
    uint32_t r = (cng->rand_state >> 16) & 0x7FFF;
    
    /* 转换为 [-1, 1] 范围的浮点数 */
    return (float)r / 16384.0f - 1.0f;
}

/**
 * @brief 计算帧能量
 */
static float calc_frame_energy(const float *frame, int length) {
    float sum = 0.0f;
    for (int i = 0; i < length; i++) {
        sum += frame[i] * frame[i];
    }
    return sqrtf(sum / length);
}

/**
 * @brief 简化的LPC分析
 */
static void analyze_lpc(const float *input, int samples, float *coeffs, int order) {
    /* 简化实现: 使用简单的自相关方法 */
    float autocorr[CNG_LPC_ORDER + 1];
    
    /* 计算自相关 */
    for (int k = 0; k <= order; k++) {
        autocorr[k] = 0.0f;
        for (int i = 0; i < samples - k; i++) {
            autocorr[k] += input[i] * input[i + k];
        }
        autocorr[k] /= samples;
    }
    
    /* Levinson-Durbin递推 (简化版) */
    float E = autocorr[0];
    if (E < 1e-10f) E = 1e-10f;
    
    for (int i = 0; i < order; i++) {
        coeffs[i] = 0.0f;
    }
    
    for (int i = 0; i < order; i++) {
        float lambda = 0.0f;
        for (int j = 0; j < i; j++) {
            lambda -= coeffs[j] * autocorr[i - j];
        }
        lambda -= autocorr[i + 1];
        lambda /= E;
        
        /* 更新系数 */
        coeffs[i] = -lambda;
        for (int j = 0; j < i / 2; j++) {
            float tmp = coeffs[j];
            coeffs[j] += lambda * coeffs[i - 1 - j];
            coeffs[i - 1 - j] += lambda * tmp;
        }
        if (i % 2 == 0 && i > 0) {
            coeffs[i / 2 - 1] *= (1.0f + lambda);
        }
        
        E *= (1.0f - lambda * lambda);
        if (E < 1e-10f) break;
    }
}

/**
 * @brief LPC合成滤波器
 */
static float lpc_synthesize(cng_core_t *cng, float excitation) {
    float output = excitation;
    
    for (int i = 0; i < CNG_LPC_ORDER; i++) {
        output -= cng->lpc_coeffs[i] * cng->lpc_state[i];
    }
    
    /* 更新状态 */
    for (int i = CNG_LPC_ORDER - 1; i > 0; i--) {
        cng->lpc_state[i] = cng->lpc_state[i - 1];
    }
    cng->lpc_state[0] = output;
    
    return output;
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

void cng_config_init_default(cng_config_t *config) {
    if (config == NULL) return;
    
    config->min_noise_level_db = CNG_DEFAULT_MIN_LEVEL;
    config->max_noise_level_db = CNG_DEFAULT_MAX_LEVEL;
    config->smoothing_time_ms = 50.0f;
    config->enable_spectral_shaping = true;
}

cng_core_t* cng_create(int sample_rate, int frame_size) {
    return cng_create_ex(sample_rate, frame_size, NULL);
}

cng_core_t* cng_create_ex(int sample_rate, int frame_size, const cng_config_t *config) {
    cng_core_t *cng = (cng_core_t*)ecnr_calloc(1, sizeof(cng_core_t));
    if (cng == NULL) return NULL;
    
    cng->sample_rate = sample_rate;
    cng->frame_size = frame_size;
    
    /* 配置 */
    if (config != NULL) {
        memcpy(&cng->config, config, sizeof(cng_config_t));
    } else {
        cng_config_init_default(&cng->config);
    }
    
    /* 计算平滑系数 */
    float frame_time_ms = (float)frame_size / sample_rate * 1000.0f;
    cng->smooth_coeff = 1.0f - expf(-frame_time_ms / cng->config.smoothing_time_ms);
    
    /* 初始化随机数 */
    cng->rand_state = CNG_RAND_SEED;
    
    cng_reset(cng);
    
    return cng;
}

void cng_destroy(cng_core_t *cng) {
    if (cng != NULL) {
        ecnr_free(cng);
    }
}

void cng_reset(cng_core_t *cng) {
    if (cng == NULL) return;
    
    cng->noise_level_db = -40.0f;
    cng->target_level_db = -40.0f;
    cng->current_level_lin = db_to_linear(-40.0f);
    cng->is_generating = false;
    cng->frame_count = 0;
    cng->prev_energy = 0.0f;
    
    /* 重置LPC */
    for (int i = 0; i < CNG_LPC_ORDER; i++) {
        cng->lpc_coeffs[i] = 0.0f;
        cng->lpc_state[i] = 0.0f;
    }
    
    /* 重置随机数 */
    cng->rand_state = CNG_RAND_SEED;
}

void cng_update_noise(cng_core_t *cng, const float *input, int samples) {
    if (cng == NULL || input == NULL || samples <= 0) return;
    
    /* 计算能量 */
    float energy = calc_frame_energy(input, samples);
    float energy_db = linear_to_db(energy);
    
    /* 限制范围 */
    if (energy_db < cng->config.min_noise_level_db) {
        energy_db = cng->config.min_noise_level_db;
    }
    if (energy_db > cng->config.max_noise_level_db) {
        energy_db = cng->config.max_noise_level_db;
    }
    
    /* 平滑更新 */
    cng->noise_level_db = cng->noise_level_db * (1.0f - cng->smooth_coeff) + 
                          energy_db * cng->smooth_coeff;
    cng->target_level_db = cng->noise_level_db;
    
    /* 更新频谱特征 (LPC) */
    if (cng->config.enable_spectral_shaping && samples >= CNG_LPC_ORDER * 2) {
        analyze_lpc(input, samples, cng->lpc_coeffs, CNG_LPC_ORDER);
    }
    
    cng->frame_count++;
}

void cng_generate(cng_core_t *cng, float *output, int samples) {
    if (cng == NULL || output == NULL || samples <= 0) return;
    
    /* 平滑电平过渡 */
    float target_lin = db_to_linear(cng->target_level_db);
    
    for (int i = 0; i < samples; i++) {
        /* 生成白噪声激励 */
        float excitation = cng_random(cng);
        
        /* 应用频谱塑形 (LPC合成) */
        float shaped;
        if (cng->config.enable_spectral_shaping) {
            shaped = lpc_synthesize(cng, excitation);
        } else {
            shaped = excitation;
        }
        
        /* 平滑电平调整 */
        cng->current_level_lin += (target_lin - cng->current_level_lin) * 0.01f;
        
        /* 输出 */
        output[i] = shaped * cng->current_level_lin;
    }
    
    cng->is_generating = true;
}

void cng_process(cng_core_t *cng, const float *input, float *output, int samples, bool is_speech) {
    if (cng == NULL || input == NULL || output == NULL || samples <= 0) return;
    
    if (is_speech) {
        /* 语音段: 直接通过，同时学习背景噪声 */
        memcpy(output, input, sizeof(float) * samples);
        cng->is_generating = false;
        
        /* 如果是静音开始前的帧，保存能量用于过渡 */
        cng->prev_energy = calc_frame_energy(input, samples);
    } else {
        /* 静音段: 检查是否需要学习或生成 */
        float energy = calc_frame_energy(input, samples);
        
        if (energy > db_to_linear(cng->config.max_noise_level_db)) {
            /* 能量太高，可能不是纯噪声，直接通过 */
            memcpy(output, input, sizeof(float) * samples);
        } else {
            /* 学习噪声特征 */
            cng_update_noise(cng, input, samples);
            
            /* 生成舒适噪声替换 */
            cng_generate(cng, output, samples);
        }
    }
}

void cng_set_level(cng_core_t *cng, float level_db) {
    if (cng == NULL) return;
    
    if (level_db < cng->config.min_noise_level_db) {
        level_db = cng->config.min_noise_level_db;
    }
    if (level_db > cng->config.max_noise_level_db) {
        level_db = cng->config.max_noise_level_db;
    }
    
    cng->target_level_db = level_db;
}

float cng_get_level(const cng_core_t *cng) {
    return cng ? cng->noise_level_db : -100.0f;
}

void cng_get_state(const cng_core_t *cng, cng_state_info_t *state) {
    if (cng == NULL || state == NULL) return;
    
    state->current_level_db = cng->noise_level_db;
    state->is_generating = cng->is_generating;
}
