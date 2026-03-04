/**
 * @file residual_suppressor.c
 * @brief 残余回声抑制器实现
 * 
 * 基于频域维纳滤波的残余回声抑制
 */

#include "residual_suppressor.h"
#include "../common/filter.h"
#include <math.h>
#include <string.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/
#define SMOOTH_FACTOR           0.7f
#define GAIN_FLOOR              0.01f
#define ECHO_ESTIMATE_FACTOR    0.1f

/* 不同抑制等级的参数 */
static const float SUPPRESSION_LEVELS[] = {
    0.0f,   /* Level 0: 关闭 */
    0.3f,   /* Level 1: 轻度 */
    0.6f,   /* Level 2: 中度 */
    0.9f    /* Level 3: 高度 */
};

/*============================================================================
 * 残余抑制器内部结构
 *===========================================================================*/
struct residual_suppressor {
    int frame_size;
    int fft_size;
    int num_bins;
    int sample_rate;
    
    /* FFT */
    ecnr_fft_state_t *fft;
    
    /* 频域缓冲区 */
    ecnr_complex_t *input_spectrum;
    ecnr_complex_t *echo_spectrum;
    ecnr_complex_t *output_spectrum;
    
    /* 时域缓冲区 */
    float *time_buffer;
    float *overlap_buffer;
    
    /* 功率谱估计 */
    float *signal_power;
    float *echo_power;
    float *gain;
    float *smoothed_gain;
    
    /* 参数 */
    int suppression_level;
    float suppression_factor;
    
    /* 统计 */
    float total_suppression_db;
};

/*============================================================================
 * 内部函数
 *===========================================================================*/

/**
 * @brief 计算维纳增益
 */
static void compute_wiener_gain(residual_suppressor_t *rs, float erle) {
    /* 根据ERLE调整抑制强度 */
    float base_factor = rs->suppression_factor;
    
    /* ERLE越低，抑制越强 */
    float erle_factor = 1.0f;
    if (erle < 10.0f) {
        erle_factor = 1.5f;
    } else if (erle > 20.0f) {
        erle_factor = 0.7f;
    }
    
    float factor = base_factor * erle_factor * RES_SUP_OVERSUPP_FACTOR;
    
    for (int k = 0; k < rs->num_bins; k++) {
        /* 估计残余回声功率 */
        float residual_echo = rs->echo_power[k] * factor;
        
        /* 维纳增益: G = max(1 - echo/signal, floor) */
        float snr = rs->signal_power[k] / (residual_echo + 1e-10f);
        float gain = ecnr_maxf(1.0f - 1.0f / (snr + 1e-10f), GAIN_FLOOR);
        
        /* 平滑更新 */
        rs->smoothed_gain[k] = SMOOTH_FACTOR * rs->smoothed_gain[k] + 
                               (1.0f - SMOOTH_FACTOR) * gain;
        rs->gain[k] = rs->smoothed_gain[k];
    }
}

/**
 * @brief 应用增益
 */
static void apply_gain(residual_suppressor_t *rs) {
    for (int k = 0; k < rs->num_bins; k++) {
        rs->output_spectrum[k].re = rs->input_spectrum[k].re * rs->gain[k];
        rs->output_spectrum[k].im = rs->input_spectrum[k].im * rs->gain[k];
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

residual_suppressor_t* residual_suppressor_create(int frame_size, int sample_rate) {
    residual_suppressor_t *rs = (residual_suppressor_t*)ecnr_calloc(1, sizeof(residual_suppressor_t));
    if (rs == NULL) return NULL;
    
    rs->frame_size = frame_size;
    rs->fft_size = frame_size * 2;
    rs->num_bins = rs->fft_size / 2 + 1;
    rs->sample_rate = sample_rate;
    rs->suppression_level = 2;  /* 默认中度 */
    rs->suppression_factor = SUPPRESSION_LEVELS[2];
    
    /* 创建FFT */
    rs->fft = ecnr_fft_create(rs->fft_size);
    if (rs->fft == NULL) goto error;
    
    /* 分配频域缓冲区 */
    rs->input_spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * rs->num_bins, ECNR_ALIGN_SIZE);
    rs->echo_spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * rs->num_bins, ECNR_ALIGN_SIZE);
    rs->output_spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * rs->num_bins, ECNR_ALIGN_SIZE);
    
    /* 分配时域缓冲区 */
    rs->time_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->fft_size, ECNR_ALIGN_SIZE);
    rs->overlap_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    
    /* 分配功率谱和增益 */
    rs->signal_power = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->num_bins, ECNR_ALIGN_SIZE);
    rs->echo_power = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->num_bins, ECNR_ALIGN_SIZE);
    rs->gain = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->num_bins, ECNR_ALIGN_SIZE);
    rs->smoothed_gain = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->num_bins, ECNR_ALIGN_SIZE);
    
    if (!rs->input_spectrum || !rs->echo_spectrum || !rs->output_spectrum ||
        !rs->time_buffer || !rs->overlap_buffer ||
        !rs->signal_power || !rs->echo_power || !rs->gain || !rs->smoothed_gain) {
        goto error;
    }
    
    residual_suppressor_reset(rs);
    return rs;
    
error:
    residual_suppressor_destroy(rs);
    return NULL;
}

void residual_suppressor_destroy(residual_suppressor_t *rs) {
    if (rs == NULL) return;
    
    if (rs->fft) ecnr_fft_destroy(rs->fft);
    if (rs->input_spectrum) ecnr_aligned_free(rs->input_spectrum);
    if (rs->echo_spectrum) ecnr_aligned_free(rs->echo_spectrum);
    if (rs->output_spectrum) ecnr_aligned_free(rs->output_spectrum);
    if (rs->time_buffer) ecnr_aligned_free(rs->time_buffer);
    if (rs->overlap_buffer) ecnr_aligned_free(rs->overlap_buffer);
    if (rs->signal_power) ecnr_aligned_free(rs->signal_power);
    if (rs->echo_power) ecnr_aligned_free(rs->echo_power);
    if (rs->gain) ecnr_aligned_free(rs->gain);
    if (rs->smoothed_gain) ecnr_aligned_free(rs->smoothed_gain);
    
    ecnr_free(rs);
}

void residual_suppressor_reset(residual_suppressor_t *rs) {
    if (rs == NULL) return;
    
    ecnr_memzero(rs->overlap_buffer, sizeof(float) * rs->frame_size);
    
    for (int k = 0; k < rs->num_bins; k++) {
        rs->signal_power[k] = 1e-10f;
        rs->echo_power[k] = 1e-10f;
        rs->gain[k] = 1.0f;
        rs->smoothed_gain[k] = 1.0f;
    }
    
    rs->total_suppression_db = 0.0f;
}

void residual_suppressor_process(residual_suppressor_t *rs,
                                  const float *aec_output,
                                  const float *echo_estimate,
                                  const float *far_end,
                                  float *output,
                                  int samples,
                                  float erle) {
    if (rs == NULL || aec_output == NULL || output == NULL) {
        return;
    }
    
    /* 如果抑制关闭，直接复制 */
    if (rs->suppression_level == 0) {
        memcpy(output, aec_output, sizeof(float) * samples);
        return;
    }
    
    int N = rs->frame_size;
    
    /* 1. 准备FFT输入 (overlap-save) */
    memmove(rs->time_buffer, rs->time_buffer + N, sizeof(float) * N);
    memcpy(rs->time_buffer + N, aec_output, sizeof(float) * N);
    
    /* 2. FFT */
    ecnr_fft_forward(rs->fft, rs->time_buffer, rs->input_spectrum);
    
    /* 3. 计算信号功率谱 */
    for (int k = 0; k < rs->num_bins; k++) {
        float power = ecnr_complex_mag_sq(rs->input_spectrum[k]);
        rs->signal_power[k] = SMOOTH_FACTOR * rs->signal_power[k] + 
                              (1.0f - SMOOTH_FACTOR) * power;
    }
    
    /* 4. 如果有回声估计，计算回声功率谱 */
    if (echo_estimate != NULL) {
        ecnr_memzero(rs->time_buffer, sizeof(float) * N);
        memcpy(rs->time_buffer + N, echo_estimate, sizeof(float) * N);
        ecnr_fft_forward(rs->fft, rs->time_buffer, rs->echo_spectrum);
        
        for (int k = 0; k < rs->num_bins; k++) {
            float power = ecnr_complex_mag_sq(rs->echo_spectrum[k]);
            rs->echo_power[k] = SMOOTH_FACTOR * rs->echo_power[k] + 
                                (1.0f - SMOOTH_FACTOR) * power * ECHO_ESTIMATE_FACTOR;
        }
    } else if (far_end != NULL) {
        /* 使用远端信号估计回声 */
        ecnr_memzero(rs->time_buffer, sizeof(float) * N);
        memcpy(rs->time_buffer + N, far_end, sizeof(float) * N);
        ecnr_fft_forward(rs->fft, rs->time_buffer, rs->echo_spectrum);
        
        for (int k = 0; k < rs->num_bins; k++) {
            float power = ecnr_complex_mag_sq(rs->echo_spectrum[k]);
            rs->echo_power[k] = SMOOTH_FACTOR * rs->echo_power[k] + 
                                (1.0f - SMOOTH_FACTOR) * power * ECHO_ESTIMATE_FACTOR;
        }
    }
    
    /* 5. 计算维纳增益 */
    compute_wiener_gain(rs, erle);
    
    /* 6. 应用增益 */
    apply_gain(rs);
    
    /* 7. IFFT */
    ecnr_fft_inverse(rs->fft, rs->output_spectrum, rs->time_buffer);
    
    /* 8. overlap-add 输出 */
    for (int i = 0; i < N; i++) {
        output[i] = rs->time_buffer[N + i] + rs->overlap_buffer[i];
        rs->overlap_buffer[i] = rs->time_buffer[i];
    }
    
    /* 计算抑制量统计 */
    float gain_sum = 0.0f;
    for (int k = 0; k < rs->num_bins; k++) {
        gain_sum += rs->gain[k];
    }
    float avg_gain = gain_sum / rs->num_bins;
    rs->total_suppression_db = -20.0f * log10f(avg_gain + 1e-10f);
}

void residual_suppressor_set_level(residual_suppressor_t *rs, int level) {
    if (rs == NULL) return;
    
    level = (level < 0) ? 0 : (level > 3) ? 3 : level;
    rs->suppression_level = level;
    rs->suppression_factor = SUPPRESSION_LEVELS[level];
}

float residual_suppressor_get_suppression(const residual_suppressor_t *rs) {
    return rs ? rs->total_suppression_db : 0.0f;
}
