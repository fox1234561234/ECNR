/**
 * @file delay_estimator.c
 * @brief 延迟估计器实现
 * 
 * 使用频域互相关进行延迟估计
 */

#include "delay_estimator.h"
#include "../common/filter.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/
#define MIN_CONFIDENCE_THRESHOLD    0.5f
#define DELAY_SMOOTH_FACTOR         0.8f
#define ENERGY_THRESHOLD            1e-10f

/*============================================================================
 * 延迟估计器内部结构
 *===========================================================================*/
struct delay_estimator {
    int sample_rate;
    int frame_size;
    int max_delay_samples;
    int fft_size;
    int num_bins;
    
    /* FFT状态 */
    ecnr_fft_state_t *fft;
    
    /* 历史缓冲区 */
    ecnr_ring_buffer_t *capture_buffer;
    ecnr_ring_buffer_t *render_buffer;
    
    /* 频域缓冲区 */
    ecnr_complex_t *capture_spectrum;
    ecnr_complex_t *render_spectrum;
    ecnr_complex_t *cross_spectrum;
    float *correlation;
    float *temp_buffer;
    
    /* 估计结果 */
    int estimated_delay;
    int previous_delay;
    float confidence;
    int stable_count;
    int frame_count;
    
    /* 平滑滤波器 */
    float smoothed_delay;
    bool delay_locked;
};

/*============================================================================
 * 内部函数
 *===========================================================================*/

/**
 * @brief 计算互功率谱
 */
static void compute_cross_spectrum(delay_estimator_t *de,
                                    const ecnr_complex_t *cap_spec,
                                    const ecnr_complex_t *ref_spec) {
    for (int i = 0; i < de->num_bins; i++) {
        /* 计算 X(f) * conj(Y(f)) */
        ecnr_complex_t conj_ref = ecnr_complex_conj(ref_spec[i]);
        de->cross_spectrum[i] = ecnr_complex_mul(cap_spec[i], conj_ref);
    }
}

/**
 * @brief PHAT加权 (Phase Transform)
 */
static void apply_phat_weighting(delay_estimator_t *de) {
    for (int i = 0; i < de->num_bins; i++) {
        float mag = sqrtf(ecnr_complex_mag_sq(de->cross_spectrum[i]));
        if (mag > ENERGY_THRESHOLD) {
            de->cross_spectrum[i].re /= mag;
            de->cross_spectrum[i].im /= mag;
        }
    }
}

/**
 * @brief 查找相关峰值
 */
static int find_correlation_peak(const float *corr, int length, float *peak_value) {
    int peak_idx = 0;
    float max_val = corr[0];
    
    for (int i = 1; i < length; i++) {
        if (corr[i] > max_val) {
            max_val = corr[i];
            peak_idx = i;
        }
    }
    
    if (peak_value) {
        *peak_value = max_val;
    }
    
    return peak_idx;
}

/**
 * @brief 计算峰值置信度
 */
static float compute_confidence(const float *corr, int length, int peak_idx) {
    float peak_val = corr[peak_idx];
    float sum = 0.0f;
    int count = 0;
    
    /* 计算除峰值外的平均值 */
    for (int i = 0; i < length; i++) {
        if (abs(i - peak_idx) > 5) {  /* 排除峰值附近 */
            sum += fabsf(corr[i]);
            count++;
        }
    }
    
    if (count == 0 || sum < ENERGY_THRESHOLD) {
        return 0.0f;
    }
    
    float avg = sum / count;
    float ratio = peak_val / (avg + ENERGY_THRESHOLD);
    
    /* 归一化到[0, 1] */
    float conf = 1.0f - 1.0f / (1.0f + ratio * 0.1f);
    return ecnr_clampf(conf, 0.0f, 1.0f);
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

delay_estimator_t* delay_estimator_create(int sample_rate,
                                           int frame_size,
                                           int max_delay_ms) {
    delay_estimator_t *de = (delay_estimator_t*)ecnr_calloc(1, sizeof(delay_estimator_t));
    if (de == NULL) return NULL;
    
    de->sample_rate = sample_rate;
    de->frame_size = frame_size;
    de->max_delay_samples = (sample_rate * max_delay_ms) / 1000;
    
    /* 计算FFT大小 (至少是帧大小+最大延迟的2倍，且为2的幂) */
    int min_fft_size = frame_size + de->max_delay_samples * 2;
    de->fft_size = 1;
    while (de->fft_size < min_fft_size) {
        de->fft_size *= 2;
    }
    de->num_bins = de->fft_size / 2 + 1;
    
    /* 创建FFT */
    de->fft = ecnr_fft_create(de->fft_size);
    if (de->fft == NULL) goto error;
    
    /* 创建环形缓冲区 */
    int buffer_size = de->fft_size * 2;
    de->capture_buffer = ecnr_ring_buffer_create(buffer_size);
    de->render_buffer = ecnr_ring_buffer_create(buffer_size);
    if (!de->capture_buffer || !de->render_buffer) goto error;
    
    /* 分配频域缓冲区 */
    de->capture_spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * de->num_bins, ECNR_ALIGN_SIZE);
    de->render_spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * de->num_bins, ECNR_ALIGN_SIZE);
    de->cross_spectrum = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * de->num_bins, ECNR_ALIGN_SIZE);
    de->correlation = (float*)ecnr_aligned_malloc(
        sizeof(float) * de->fft_size, ECNR_ALIGN_SIZE);
    de->temp_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * de->fft_size, ECNR_ALIGN_SIZE);
    
    if (!de->capture_spectrum || !de->render_spectrum || 
        !de->cross_spectrum || !de->correlation || !de->temp_buffer) {
        goto error;
    }
    
    delay_estimator_reset(de);
    return de;
    
error:
    delay_estimator_destroy(de);
    return NULL;
}

void delay_estimator_destroy(delay_estimator_t *de) {
    if (de == NULL) return;
    
    if (de->fft) ecnr_fft_destroy(de->fft);
    if (de->capture_buffer) ecnr_ring_buffer_destroy(de->capture_buffer);
    if (de->render_buffer) ecnr_ring_buffer_destroy(de->render_buffer);
    if (de->capture_spectrum) ecnr_aligned_free(de->capture_spectrum);
    if (de->render_spectrum) ecnr_aligned_free(de->render_spectrum);
    if (de->cross_spectrum) ecnr_aligned_free(de->cross_spectrum);
    if (de->correlation) ecnr_aligned_free(de->correlation);
    if (de->temp_buffer) ecnr_aligned_free(de->temp_buffer);
    
    ecnr_free(de);
}

void delay_estimator_reset(delay_estimator_t *de) {
    if (de == NULL) return;
    
    ecnr_ring_buffer_reset(de->capture_buffer);
    ecnr_ring_buffer_reset(de->render_buffer);
    
    de->estimated_delay = 0;
    de->previous_delay = 0;
    de->confidence = 0.0f;
    de->stable_count = 0;
    de->frame_count = 0;
    de->smoothed_delay = 0.0f;
    de->delay_locked = false;
}

void delay_estimator_process(delay_estimator_t *de,
                              const float *capture,
                              const float *render,
                              int samples) {
    if (de == NULL || capture == NULL || render == NULL) return;
    
    /* 写入缓冲区 */
    ecnr_ring_buffer_write(de->capture_buffer, capture, samples);
    ecnr_ring_buffer_write(de->render_buffer, render, samples);
    
    de->frame_count++;
    
    /* 每隔几帧更新一次延迟估计 */
    if (de->frame_count % DELAY_EST_UPDATE_INTERVAL != 0) {
        return;
    }
    
    /* 检查是否有足够数据 */
    size_t available = ecnr_ring_buffer_available(de->capture_buffer);
    if (available < (size_t)de->fft_size) {
        return;
    }
    
    /* 读取数据到临时缓冲区 */
    ecnr_ring_buffer_peek(de->capture_buffer, de->temp_buffer, de->fft_size, 0);
    ecnr_fft_forward(de->fft, de->temp_buffer, de->capture_spectrum);
    
    ecnr_ring_buffer_peek(de->render_buffer, de->temp_buffer, de->fft_size, 0);
    ecnr_fft_forward(de->fft, de->temp_buffer, de->render_spectrum);
    
    /* 计算互功率谱 */
    compute_cross_spectrum(de, de->capture_spectrum, de->render_spectrum);
    
    /* 应用PHAT加权 */
    apply_phat_weighting(de);
    
    /* 逆FFT得到相关函数 */
    ecnr_fft_inverse(de->fft, de->cross_spectrum, de->correlation);
    
    /* 查找峰值 */
    float peak_val;
    int peak_idx = find_correlation_peak(de->correlation, de->max_delay_samples, &peak_val);
    
    /* 计算置信度 */
    float conf = compute_confidence(de->correlation, de->max_delay_samples, peak_idx);
    
    /* 更新估计 */
    if (conf > MIN_CONFIDENCE_THRESHOLD) {
        /* 平滑更新 */
        de->smoothed_delay = DELAY_SMOOTH_FACTOR * de->smoothed_delay + 
                            (1.0f - DELAY_SMOOTH_FACTOR) * (float)peak_idx;
        
        int new_delay = (int)(de->smoothed_delay + 0.5f);
        
        /* 检查稳定性 */
        if (abs(new_delay - de->previous_delay) <= 2) {
            de->stable_count++;
            if (de->stable_count > 5) {
                de->delay_locked = true;
            }
        } else {
            de->stable_count = 0;
            de->delay_locked = false;
        }
        
        de->previous_delay = de->estimated_delay;
        de->estimated_delay = new_delay;
        de->confidence = conf;
    }
    
    /* 清理已处理的数据 */
    size_t to_skip = available - de->fft_size + de->frame_size;
    ecnr_ring_buffer_skip(de->capture_buffer, to_skip);
    ecnr_ring_buffer_skip(de->render_buffer, to_skip);
}

int delay_estimator_get_delay(const delay_estimator_t *de) {
    return de ? de->estimated_delay : 0;
}

float delay_estimator_get_confidence(const delay_estimator_t *de) {
    return de ? de->confidence : 0.0f;
}

void delay_estimator_set_delay(delay_estimator_t *de, int delay_samples) {
    if (de == NULL) return;
    de->estimated_delay = delay_samples;
    de->smoothed_delay = (float)delay_samples;
    de->delay_locked = true;
    de->confidence = 1.0f;
}

bool delay_estimator_is_stable(const delay_estimator_t *de) {
    return de ? de->delay_locked : false;
}
