/**
 * @file agc_core.c
 * @brief AGC (Automatic Gain Control) 核心模块实现
 * 
 * 实现功能:
 * - RMS/Peak电平检测
 * - 增益计算与包络平滑
 * - 动态压缩器 (Compressor)
 * - 扩展器 (Expander/Gate)
 * - 限幅器 (Limiter)
 */

#include "agc_core.h"
#include "../platform/platform.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/
#define LEVEL_FLOOR_LINEAR      (1e-10f)
#define LEVEL_FLOOR_DB          (-100.0f)
#define LEVEL_SMOOTH_ALPHA      (0.9f)
#define DB_TO_LINEAR_MAX        (100.0f)

/*============================================================================
 * AGC内部结构
 *===========================================================================*/
struct agc_core {
    /* 基础参数 */
    int sample_rate;
    int frame_size;
    agc_config_t config;
    
    /* 时间常数 (采样点) */
    float attack_coeff;         /* 启动系数 */
    float release_coeff;        /* 释放系数 */
    float limiter_attack_coeff;
    float limiter_release_coeff;
    int hold_samples;           /* 保持样本数 */
    
    /* 电平检测状态 */
    float input_level_rms;      /* RMS电平 (线性) */
    float input_level_peak;     /* 峰值电平 (线性) */
    float smoothed_level;       /* 平滑后电平 */
    
    /* 增益控制状态 */
    float current_gain;         /* 当前增益 (线性) */
    float target_gain;          /* 目标增益 (线性) */
    int hold_counter;           /* 保持计数器 */
    
    /* 压缩器状态 */
    float comp_gain;            /* 压缩增益 (线性) */
    float comp_env;             /* 压缩包络 */
    
    /* 限幅器状态 */
    float limiter_gain;         /* 限幅增益 (线性) */
    float limiter_env;          /* 限幅包络 */
    bool is_limiting;           /* 是否正在限幅 */
    
    /* 输出电平 */
    float output_level;         /* 输出电平 (线性) */
    
    /* 统计 */
    float compression_amount;   /* 压缩量 (dB) */
    float limiter_reduction;    /* 限幅衰减 (dB) */
};

/*============================================================================
 * 内部工具函数
 *===========================================================================*/

/**
 * @brief 线性值转dB
 */
static inline float linear_to_db(float linear) {
    if (linear <= LEVEL_FLOOR_LINEAR) {
        return LEVEL_FLOOR_DB;
    }
    return 20.0f * log10f(linear);
}

/**
 * @brief dB转线性值
 */
static inline float db_to_linear(float db) {
    if (db <= LEVEL_FLOOR_DB) {
        return LEVEL_FLOOR_LINEAR;
    }
    if (db > DB_TO_LINEAR_MAX) {
        db = DB_TO_LINEAR_MAX;
    }
    return powf(10.0f, db / 20.0f);
}

/**
 * @brief 计算时间常数系数
 * @param time_ms 时间常数 (ms)
 * @param sample_rate 采样率
 * @return 一阶滤波系数
 */
static float calc_time_coeff(float time_ms, int sample_rate) {
    if (time_ms <= 0.0f) {
        return 0.0f;
    }
    float time_samples = time_ms * sample_rate / 1000.0f;
    return expf(-1.0f / time_samples);
}

/**
 * @brief 限幅
 */
static inline float clampf_agc(float value, float min_val, float max_val) {
    if (value < min_val) return min_val;
    if (value > max_val) return max_val;
    return value;
}

/*============================================================================
 * 电平检测
 *===========================================================================*/

/**
 * @brief 计算RMS电平
 */
static float calc_rms_level(const float *input, int samples) {
    float sum_sq = 0.0f;
    for (int i = 0; i < samples; i++) {
        sum_sq += input[i] * input[i];
    }
    return sqrtf(sum_sq / samples + LEVEL_FLOOR_LINEAR);
}

/**
 * @brief 计算峰值电平
 */
static float calc_peak_level(const float *input, int samples) {
    float peak = 0.0f;
    for (int i = 0; i < samples; i++) {
        float abs_val = fabsf(input[i]);
        if (abs_val > peak) {
            peak = abs_val;
        }
    }
    return peak + LEVEL_FLOOR_LINEAR;
}

/**
 * @brief 检测输入电平
 */
static float detect_level(agc_core_t *agc, const float *input, int samples) {
    float level;
    
    agc->input_level_rms = calc_rms_level(input, samples);
    agc->input_level_peak = calc_peak_level(input, samples);
    
    switch (agc->config.level_mode) {
        case AGC_LEVEL_MODE_RMS:
            level = agc->input_level_rms;
            break;
        case AGC_LEVEL_MODE_PEAK:
            level = agc->input_level_peak;
            break;
        case AGC_LEVEL_MODE_HYBRID:
        default:
            /* 混合模式: 主要基于RMS，但考虑Peak防止过冲 */
            level = 0.7f * agc->input_level_rms + 0.3f * agc->input_level_peak;
            break;
    }
    
    /* 平滑电平检测 */
    agc->smoothed_level = LEVEL_SMOOTH_ALPHA * agc->smoothed_level + 
                          (1.0f - LEVEL_SMOOTH_ALPHA) * level;
    
    return agc->smoothed_level;
}

/*============================================================================
 * 增益计算
 *===========================================================================*/

/**
 * @brief 计算目标增益
 */
static float calc_target_gain(agc_core_t *agc, float input_level_db) {
    float target_level_db = agc->config.target_level_dbfs;
    float gain_db;
    
    /* 基础增益计算: 将输入电平提升到目标电平 */
    gain_db = target_level_db - input_level_db;
    
    /* 压缩器处理 */
    if (agc->config.enable_compressor && 
        input_level_db > agc->config.compression_threshold_db) {
        
        float excess = input_level_db - agc->config.compression_threshold_db;
        float compressed_excess = excess / agc->config.compression_ratio;
        float output_level_db = agc->config.compression_threshold_db + compressed_excess;
        gain_db = output_level_db - input_level_db;
        
        agc->compression_amount = excess - compressed_excess;
    } else {
        agc->compression_amount = 0.0f;
    }
    
    /* 扩展器处理 (噪声门) */
    if (agc->config.enable_expander && 
        input_level_db < agc->config.expansion_threshold_db) {
        
        float below = agc->config.expansion_threshold_db - input_level_db;
        float expanded_below = below / agc->config.expansion_ratio;
        float output_level_db = agc->config.expansion_threshold_db - expanded_below;
        gain_db = output_level_db - input_level_db;
    }
    
    /* 限制增益范围 */
    gain_db = clampf_agc(gain_db, agc->config.min_gain_db, agc->config.max_gain_db);
    
    return db_to_linear(gain_db);
}

/**
 * @brief 增益包络跟踪 (Attack/Release)
 */
static float smooth_gain(agc_core_t *agc, float target_gain) {
    float current = agc->current_gain;
    float coeff;
    
    if (target_gain < current) {
        /* 增益减小 -> 使用Attack时间 (快速响应) */
        coeff = agc->attack_coeff;
        agc->hold_counter = agc->hold_samples;
    } else if (agc->hold_counter > 0) {
        /* 增益需要增大，但在保持时间内 */
        agc->hold_counter--;
        return current;
    } else {
        /* 增益增大 -> 使用Release时间 (缓慢恢复) */
        coeff = agc->release_coeff;
    }
    
    /* 一阶指数平滑 */
    return coeff * current + (1.0f - coeff) * target_gain;
}

/*============================================================================
 * 限幅器
 *===========================================================================*/

/**
 * @brief 限幅器处理
 */
static void process_limiter(agc_core_t *agc, float *data, int samples) {
    if (!agc->config.enable_limiter) {
        agc->limiter_gain = 1.0f;
        agc->is_limiting = false;
        agc->limiter_reduction = 0.0f;
        return;
    }
    
    float threshold_linear = db_to_linear(agc->config.limiter_threshold_dbfs);
    float max_reduction_db = 0.0f;
    
    for (int i = 0; i < samples; i++) {
        float abs_sample = fabsf(data[i]);
        float target_gain = 1.0f;
        
        if (abs_sample > threshold_linear) {
            /* 超过门限，需要限幅 */
            target_gain = threshold_linear / abs_sample;
            agc->is_limiting = true;
        }
        
        /* 限幅器包络 */
        float coeff;
        if (target_gain < agc->limiter_gain) {
            /* 快速Attack */
            coeff = agc->limiter_attack_coeff;
        } else {
            /* 缓慢Release */
            coeff = agc->limiter_release_coeff;
        }
        
        agc->limiter_gain = coeff * agc->limiter_gain + (1.0f - coeff) * target_gain;
        
        /* 应用限幅增益 */
        data[i] *= agc->limiter_gain;
        
        /* 记录最大衰减量 */
        float reduction_db = linear_to_db(agc->limiter_gain);
        if (reduction_db < max_reduction_db) {
            max_reduction_db = reduction_db;
        }
    }
    
    agc->limiter_reduction = -max_reduction_db;
    
    /* 如果限幅增益接近1，则不再限幅 */
    if (agc->limiter_gain > 0.99f) {
        agc->is_limiting = false;
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

void agc_config_init_default(agc_config_t *config) {
    if (config == NULL) return;
    
    ecnr_memzero(config, sizeof(agc_config_t));
    
    config->target_level_dbfs = AGC_DEFAULT_TARGET_LEVEL_DBFS;
    config->max_gain_db = AGC_DEFAULT_MAX_GAIN_DB;
    config->min_gain_db = AGC_DEFAULT_MIN_GAIN_DB;
    config->level_mode = AGC_LEVEL_MODE_HYBRID;
    
    config->attack_time_ms = AGC_DEFAULT_ATTACK_MS;
    config->release_time_ms = AGC_DEFAULT_RELEASE_MS;
    config->hold_time_ms = AGC_DEFAULT_HOLD_MS;
    
    config->enable_compressor = true;
    config->compression_threshold_db = AGC_DEFAULT_COMP_THRESHOLD_DB;
    config->compression_ratio = AGC_DEFAULT_COMP_RATIO;
    
    config->enable_expander = false;
    config->expansion_threshold_db = AGC_DEFAULT_EXP_THRESHOLD_DB;
    config->expansion_ratio = AGC_DEFAULT_EXP_RATIO;
    
    config->enable_limiter = true;
    config->limiter_threshold_dbfs = AGC_DEFAULT_LIMITER_THRESHOLD;
    config->limiter_attack_ms = AGC_DEFAULT_LIMITER_ATTACK_MS;
    config->limiter_release_ms = AGC_DEFAULT_LIMITER_RELEASE_MS;
    
    config->enable_vad_gate = false;
    config->vad_threshold = 0.5f;
}

void agc_config_from_tuning(agc_config_t *config, const ecnr_agc_tuning_t *tuning) {
    if (config == NULL || tuning == NULL) return;
    
    agc_config_init_default(config);
    
    config->target_level_dbfs = tuning->target_level_dbfs;
    config->max_gain_db = tuning->max_gain_db;
    config->min_gain_db = tuning->min_gain_db;
    
    config->attack_time_ms = tuning->attack_time_ms;
    config->release_time_ms = tuning->release_time_ms;
    config->hold_time_ms = tuning->hold_time_ms;
    
    config->compression_threshold_db = tuning->compression_threshold_db;
    config->compression_ratio = tuning->compression_ratio;
    config->expansion_threshold_db = tuning->expansion_threshold_db;
    config->expansion_ratio = tuning->expansion_ratio;
    
    config->limiter_threshold_dbfs = tuning->limiter_threshold_dbfs;
    config->limiter_attack_ms = tuning->limiter_attack_ms;
    config->limiter_release_ms = tuning->limiter_release_ms;
}

agc_core_t* agc_core_create(int sample_rate, int frame_size, const agc_config_t *config) {
    if (sample_rate <= 0 || frame_size <= 0) {
        return NULL;
    }
    
    agc_core_t *agc = (agc_core_t*)ecnr_calloc(1, sizeof(agc_core_t));
    if (agc == NULL) return NULL;
    
    agc->sample_rate = sample_rate;
    agc->frame_size = frame_size;
    
    /* 配置初始化 */
    if (config) {
        agc->config = *config;
    } else {
        agc_config_init_default(&agc->config);
    }
    
    /* 计算时间常数系数 */
    agc->attack_coeff = calc_time_coeff(agc->config.attack_time_ms, sample_rate);
    agc->release_coeff = calc_time_coeff(agc->config.release_time_ms, sample_rate);
    agc->limiter_attack_coeff = calc_time_coeff(agc->config.limiter_attack_ms, sample_rate);
    agc->limiter_release_coeff = calc_time_coeff(agc->config.limiter_release_ms, sample_rate);
    agc->hold_samples = (int)(agc->config.hold_time_ms * sample_rate / 1000.0f);
    
    /* 初始化状态 */
    agc_core_reset(agc);
    
    return agc;
}

agc_core_t* agc_core_create_from_tuning(int sample_rate, int frame_size, 
                                         const ecnr_agc_tuning_t *tuning) {
    if (tuning == NULL) {
        return agc_core_create(sample_rate, frame_size, NULL);
    }
    
    agc_config_t config;
    agc_config_from_tuning(&config, tuning);
    return agc_core_create(sample_rate, frame_size, &config);
}

void agc_core_destroy(agc_core_t *agc) {
    if (agc) {
        ecnr_free(agc);
    }
}

void agc_core_reset(agc_core_t *agc) {
    if (agc == NULL) return;
    
    agc->input_level_rms = LEVEL_FLOOR_LINEAR;
    agc->input_level_peak = LEVEL_FLOOR_LINEAR;
    agc->smoothed_level = LEVEL_FLOOR_LINEAR;
    
    agc->current_gain = 1.0f;
    agc->target_gain = 1.0f;
    agc->hold_counter = 0;
    
    agc->comp_gain = 1.0f;
    agc->comp_env = 0.0f;
    
    agc->limiter_gain = 1.0f;
    agc->limiter_env = 0.0f;
    agc->is_limiting = false;
    
    agc->output_level = LEVEL_FLOOR_LINEAR;
    agc->compression_amount = 0.0f;
    agc->limiter_reduction = 0.0f;
}

void agc_core_process(agc_core_t *agc, const float *input, float *output, int samples) {
    agc_core_process_with_vad(agc, input, output, samples, 1.0f);
}

void agc_core_process_with_vad(agc_core_t *agc, const float *input, float *output, 
                                int samples, float vad_prob) {
    if (agc == NULL || input == NULL || output == NULL || samples <= 0) {
        return;
    }
    
    /* 1. 检测输入电平 */
    float input_level = detect_level(agc, input, samples);
    float input_level_db = linear_to_db(input_level);
    
    /* 2. VAD门控检查 */
    if (agc->config.enable_vad_gate && vad_prob < agc->config.vad_threshold) {
        /* 静音段，不增益，平滑过渡到unity gain */
        agc->target_gain = 1.0f;
    } else {
        /* 3. 计算目标增益 */
        agc->target_gain = calc_target_gain(agc, input_level_db);
    }
    
    /* 4. 增益平滑 (Attack/Release) */
    agc->current_gain = smooth_gain(agc, agc->target_gain);
    
    /* 5. 应用增益 */
    for (int i = 0; i < samples; i++) {
        output[i] = input[i] * agc->current_gain;
    }
    
    /* 6. 限幅器处理 */
    process_limiter(agc, output, samples);
    
    /* 7. 计算输出电平 */
    agc->output_level = calc_rms_level(output, samples);
}

/*============================================================================
 * 参数设置接口
 *===========================================================================*/

void agc_core_set_target_level(agc_core_t *agc, float target_db) {
    if (agc == NULL) return;
    agc->config.target_level_dbfs = clampf_agc(target_db, 
                                                AGC_MIN_TARGET_LEVEL_DBFS, 
                                                AGC_MAX_TARGET_LEVEL_DBFS);
}

void agc_core_set_max_gain(agc_core_t *agc, float max_gain_db) {
    if (agc == NULL) return;
    agc->config.max_gain_db = clampf_agc(max_gain_db, 0.0f, AGC_MAX_GAIN_DB);
}

void agc_core_set_min_gain(agc_core_t *agc, float min_gain_db) {
    if (agc == NULL) return;
    agc->config.min_gain_db = clampf_agc(min_gain_db, AGC_MIN_GAIN_DB, 0.0f);
}

void agc_core_set_attack_time(agc_core_t *agc, float attack_ms) {
    if (agc == NULL) return;
    agc->config.attack_time_ms = clampf_agc(attack_ms, 0.1f, 100.0f);
    agc->attack_coeff = calc_time_coeff(attack_ms, agc->sample_rate);
}

void agc_core_set_release_time(agc_core_t *agc, float release_ms) {
    if (agc == NULL) return;
    agc->config.release_time_ms = clampf_agc(release_ms, 10.0f, 1000.0f);
    agc->release_coeff = calc_time_coeff(release_ms, agc->sample_rate);
}

void agc_core_set_compressor(agc_core_t *agc, float threshold_db, float ratio) {
    if (agc == NULL) return;
    agc->config.compression_threshold_db = clampf_agc(threshold_db, -60.0f, 0.0f);
    agc->config.compression_ratio = clampf_agc(ratio, 1.0f, 20.0f);
}

void agc_core_set_limiter(agc_core_t *agc, float threshold_db) {
    if (agc == NULL) return;
    agc->config.limiter_threshold_dbfs = clampf_agc(threshold_db, -12.0f, 0.0f);
}

void agc_core_enable_compressor(agc_core_t *agc, bool enable) {
    if (agc == NULL) return;
    agc->config.enable_compressor = enable;
}

void agc_core_enable_limiter(agc_core_t *agc, bool enable) {
    if (agc == NULL) return;
    agc->config.enable_limiter = enable;
}

void agc_core_update_config(agc_core_t *agc, const agc_config_t *config) {
    if (agc == NULL || config == NULL) return;
    
    agc->config = *config;
    
    /* 更新时间常数 */
    agc->attack_coeff = calc_time_coeff(config->attack_time_ms, agc->sample_rate);
    agc->release_coeff = calc_time_coeff(config->release_time_ms, agc->sample_rate);
    agc->limiter_attack_coeff = calc_time_coeff(config->limiter_attack_ms, agc->sample_rate);
    agc->limiter_release_coeff = calc_time_coeff(config->limiter_release_ms, agc->sample_rate);
    agc->hold_samples = (int)(config->hold_time_ms * agc->sample_rate / 1000.0f);
}

/*============================================================================
 * 状态查询接口
 *===========================================================================*/

float agc_core_get_gain(const agc_core_t *agc) {
    if (agc == NULL) return 0.0f;
    return linear_to_db(agc->current_gain);
}

float agc_core_get_input_level(const agc_core_t *agc) {
    if (agc == NULL) return LEVEL_FLOOR_DB;
    return linear_to_db(agc->smoothed_level);
}

float agc_core_get_output_level(const agc_core_t *agc) {
    if (agc == NULL) return LEVEL_FLOOR_DB;
    return linear_to_db(agc->output_level);
}

void agc_core_get_state(const agc_core_t *agc, agc_state_info_t *state) {
    if (agc == NULL || state == NULL) return;
    
    state->input_level_db = linear_to_db(agc->smoothed_level);
    state->output_level_db = linear_to_db(agc->output_level);
    state->current_gain_db = linear_to_db(agc->current_gain);
    state->compression_amount_db = agc->compression_amount;
    state->limiter_reduction_db = agc->limiter_reduction;
    state->is_compressing = (agc->compression_amount > 0.5f);
    state->is_limiting = agc->is_limiting;
    state->is_expanding = (agc->config.enable_expander && 
                           linear_to_db(agc->smoothed_level) < agc->config.expansion_threshold_db);
}

bool agc_core_is_limiting(const agc_core_t *agc) {
    return agc ? agc->is_limiting : false;
}
