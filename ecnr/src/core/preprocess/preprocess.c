/**
 * @file preprocess.c
 * @brief 音频预处理模块实现
 * 
 * 实现高通滤波、DC去除、预加重等预处理功能
 */

#include "preprocess.h"
#include "../platform/platform.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* 最大滤波器阶数 */
#define MAX_BIQUAD_STAGES   4

/*============================================================================
 * 内部结构
 *===========================================================================*/

/**
 * @brief Biquad滤波器状态
 */
typedef struct {
    float b0, b1, b2;       /* 前馈系数 */
    float a1, a2;           /* 反馈系数 */
    float z1, z2;           /* 延迟状态 */
} biquad_t;

struct preprocess {
    int sample_rate;
    preprocess_config_t config;
    
    /* 高通滤波器 (级联biquad) */
    biquad_t highpass[MAX_BIQUAD_STAGES];
    int highpass_stages;
    
    /* DC去除状态 */
    float dc_state;         /* DC估计值 */
    float dc_prev_in;       /* 前一输入 */
    float dc_prev_out;      /* 前一输出 */
    
    /* 预加重/去预加重状态 */
    float preemp_state;     /* 预加重状态 */
    float deemp_state;      /* 去预加重状态 */
};

/*============================================================================
 * 滤波器设计
 *===========================================================================*/

/**
 * @brief 设计二阶Butterworth高通滤波器
 */
static void design_highpass_biquad(biquad_t *bq, float freq_hz, float sample_rate) {
    float w0 = 2.0f * (float)M_PI * freq_hz / sample_rate;
    float cos_w0 = cosf(w0);
    float sin_w0 = sinf(w0);
    float alpha = sin_w0 / 1.4142f;  /* Q = 0.707 for Butterworth */
    
    float a0 = 1.0f + alpha;
    
    bq->b0 = (1.0f + cos_w0) / 2.0f / a0;
    bq->b1 = -(1.0f + cos_w0) / a0;
    bq->b2 = (1.0f + cos_w0) / 2.0f / a0;
    bq->a1 = -2.0f * cos_w0 / a0;
    bq->a2 = (1.0f - alpha) / a0;
    
    bq->z1 = 0.0f;
    bq->z2 = 0.0f;
}

/**
 * @brief 设计一阶高通滤波器
 */
static void design_highpass_first_order(biquad_t *bq, float freq_hz, float sample_rate) {
    float rc = 1.0f / (2.0f * (float)M_PI * freq_hz);
    float dt = 1.0f / sample_rate;
    float alpha = rc / (rc + dt);
    
    bq->b0 = alpha;
    bq->b1 = -alpha;
    bq->b2 = 0.0f;
    bq->a1 = -alpha;
    bq->a2 = 0.0f;
    
    bq->z1 = 0.0f;
    bq->z2 = 0.0f;
}

/**
 * @brief Biquad滤波器处理
 */
static float biquad_process(biquad_t *bq, float input) {
    float output = bq->b0 * input + bq->z1;
    bq->z1 = bq->b1 * input - bq->a1 * output + bq->z2;
    bq->z2 = bq->b2 * input - bq->a2 * output;
    return output;
}

/*============================================================================
 * 配置函数
 *===========================================================================*/

void preprocess_config_init_default(preprocess_config_t *config) {
    if (config == NULL) return;
    
    config->enable_highpass = true;
    config->highpass_freq_hz = PREPROCESS_DEFAULT_HPF_FREQ;
    config->highpass_order = 2;
    
    config->enable_dc_removal = true;
    config->dc_removal_alpha = PREPROCESS_DEFAULT_DC_ALPHA;
    
    config->enable_preemphasis = true;
    config->preemphasis_coeff = PREPROCESS_DEFAULT_PREEMP_COEFF;
}

void preprocess_config_from_tuning(preprocess_config_t *config, const ecnr_preprocess_tuning_t *tuning) {
    if (config == NULL || tuning == NULL) return;
    
    config->enable_highpass = tuning->enable_highpass;
    config->highpass_freq_hz = tuning->highpass_cutoff_hz;
    config->highpass_order = 2;
    
    config->enable_dc_removal = tuning->enable_dc_removal;
    config->dc_removal_alpha = 0.995f;  /* 固定值 */
    
    config->enable_preemphasis = tuning->enable_preemphasis;
    config->preemphasis_coeff = tuning->preemphasis_coeff;
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

preprocess_t* preprocess_create(int sample_rate, const preprocess_config_t *config) {
    preprocess_t *pp = (preprocess_t*)ecnr_calloc(1, sizeof(preprocess_t));
    if (pp == NULL) return NULL;
    
    pp->sample_rate = sample_rate;
    
    /* 使用配置或默认值 */
    if (config != NULL) {
        memcpy(&pp->config, config, sizeof(preprocess_config_t));
    } else {
        preprocess_config_init_default(&pp->config);
    }
    
    /* 设计高通滤波器 */
    pp->highpass_stages = (pp->config.highpass_order + 1) / 2;
    if (pp->highpass_stages > MAX_BIQUAD_STAGES) {
        pp->highpass_stages = MAX_BIQUAD_STAGES;
    }
    
    for (int i = 0; i < pp->highpass_stages; i++) {
        if (pp->config.highpass_order == 1) {
            design_highpass_first_order(&pp->highpass[i], pp->config.highpass_freq_hz, (float)sample_rate);
        } else {
            design_highpass_biquad(&pp->highpass[i], pp->config.highpass_freq_hz, (float)sample_rate);
        }
    }
    
    preprocess_reset(pp);
    
    return pp;
}

preprocess_t* preprocess_create_from_tuning(int sample_rate, const ecnr_preprocess_tuning_t *tuning) {
    preprocess_config_t config;
    
    if (tuning != NULL) {
        preprocess_config_from_tuning(&config, tuning);
    } else {
        preprocess_config_init_default(&config);
    }
    
    return preprocess_create(sample_rate, &config);
}

void preprocess_destroy(preprocess_t *pp) {
    if (pp != NULL) {
        ecnr_free(pp);
    }
}

void preprocess_reset(preprocess_t *pp) {
    if (pp == NULL) return;
    
    /* 重置高通滤波器 */
    for (int i = 0; i < pp->highpass_stages; i++) {
        pp->highpass[i].z1 = 0.0f;
        pp->highpass[i].z2 = 0.0f;
    }
    
    /* 重置DC去除 */
    pp->dc_state = 0.0f;
    pp->dc_prev_in = 0.0f;
    pp->dc_prev_out = 0.0f;
    
    /* 重置预加重状态 */
    pp->preemp_state = 0.0f;
    pp->deemp_state = 0.0f;
}

void preprocess_highpass(preprocess_t *pp, const float *input, float *output, int samples) {
    if (pp == NULL || input == NULL || output == NULL) return;
    
    for (int i = 0; i < samples; i++) {
        float sample = input[i];
        
        /* 级联biquad滤波 */
        for (int s = 0; s < pp->highpass_stages; s++) {
            sample = biquad_process(&pp->highpass[s], sample);
        }
        
        output[i] = sample;
    }
}

void preprocess_dc_remove(preprocess_t *pp, const float *input, float *output, int samples) {
    if (pp == NULL || input == NULL || output == NULL) return;
    
    float alpha = pp->config.dc_removal_alpha;
    
    for (int i = 0; i < samples; i++) {
        /* 一阶IIR DC去除 */
        /* y[n] = x[n] - x[n-1] + alpha * y[n-1] */
        float in = input[i];
        float out = in - pp->dc_prev_in + alpha * pp->dc_prev_out;
        
        pp->dc_prev_in = in;
        pp->dc_prev_out = out;
        
        output[i] = out;
    }
}

void preprocess_preemphasis(preprocess_t *pp, const float *input, float *output, int samples) {
    if (pp == NULL || input == NULL || output == NULL) return;
    
    float coeff = pp->config.preemphasis_coeff;
    
    for (int i = 0; i < samples; i++) {
        /* 预加重: y[n] = x[n] - coeff * x[n-1] */
        float out = input[i] - coeff * pp->preemp_state;
        pp->preemp_state = input[i];
        output[i] = out;
    }
}

void preprocess_deemphasis(preprocess_t *pp, const float *input, float *output, int samples) {
    if (pp == NULL || input == NULL || output == NULL) return;
    
    float coeff = pp->config.preemphasis_coeff;
    
    for (int i = 0; i < samples; i++) {
        /* 去预加重: y[n] = x[n] + coeff * y[n-1] */
        float out = input[i] + coeff * pp->deemp_state;
        pp->deemp_state = out;
        output[i] = out;
    }
}

void preprocess_process(preprocess_t *pp, const float *input, float *output, int samples) {
    if (pp == NULL || input == NULL || output == NULL || samples <= 0) return;
    
    /* 可以就地处理 */
    const float *in_ptr = input;
    float *out_ptr = output;
    
    /* 1. 高通滤波 */
    if (pp->config.enable_highpass) {
        preprocess_highpass(pp, in_ptr, out_ptr, samples);
        in_ptr = out_ptr;
    } else if (input != output) {
        memcpy(output, input, sizeof(float) * samples);
    }
    
    /* 2. DC去除 */
    if (pp->config.enable_dc_removal) {
        preprocess_dc_remove(pp, in_ptr, out_ptr, samples);
        in_ptr = out_ptr;
    }
    
    /* 3. 预加重 */
    if (pp->config.enable_preemphasis) {
        preprocess_preemphasis(pp, in_ptr, out_ptr, samples);
    }
}

void preprocess_set_highpass_freq(preprocess_t *pp, float freq_hz) {
    if (pp == NULL || freq_hz < 10.0f || freq_hz > 500.0f) return;
    
    pp->config.highpass_freq_hz = freq_hz;
    
    /* 重新设计滤波器 */
    for (int i = 0; i < pp->highpass_stages; i++) {
        if (pp->config.highpass_order == 1) {
            design_highpass_first_order(&pp->highpass[i], freq_hz, (float)pp->sample_rate);
        } else {
            design_highpass_biquad(&pp->highpass[i], freq_hz, (float)pp->sample_rate);
        }
    }
}

void preprocess_enable_highpass(preprocess_t *pp, bool enable) {
    if (pp != NULL) pp->config.enable_highpass = enable;
}

void preprocess_enable_dc_removal(preprocess_t *pp, bool enable) {
    if (pp != NULL) pp->config.enable_dc_removal = enable;
}

void preprocess_enable_preemphasis(preprocess_t *pp, bool enable) {
    if (pp != NULL) pp->config.enable_preemphasis = enable;
}

void preprocess_update_config(preprocess_t *pp, const preprocess_config_t *config) {
    if (pp == NULL || config == NULL) return;
    
    memcpy(&pp->config, config, sizeof(preprocess_config_t));
    
    /* 重新设计滤波器 */
    pp->highpass_stages = (config->highpass_order + 1) / 2;
    if (pp->highpass_stages > MAX_BIQUAD_STAGES) {
        pp->highpass_stages = MAX_BIQUAD_STAGES;
    }
    
    for (int i = 0; i < pp->highpass_stages; i++) {
        if (config->highpass_order == 1) {
            design_highpass_first_order(&pp->highpass[i], config->highpass_freq_hz, (float)pp->sample_rate);
        } else {
            design_highpass_biquad(&pp->highpass[i], config->highpass_freq_hz, (float)pp->sample_rate);
        }
    }
    
    preprocess_reset(pp);
}
