/**
 * @file noise_estimator.c
 * @brief 噪声估计器实现
 * 
 * 基于MCRA (Minima Controlled Recursive Averaging) 算法
 */

#include "noise_estimator.h"
#include "../platform/platform.h"
#include <math.h>
#include <string.h>

/*============================================================================
 * MCRA参数
 *===========================================================================*/
#define MCRA_ALPHA_S            0.8f    /* 功率谱平滑因子 */
#define MCRA_ALPHA_D            0.85f   /* 噪声估计平滑因子 */
#define MCRA_DELTA              5.0f    /* 语音检测阈值 */
#define MCRA_L                  75      /* 最小值搜索窗口 (帧数) */
#define NOISE_FLOOR             1e-10f  /* 噪声下限 */

/*============================================================================
 * 噪声估计器内部结构
 *===========================================================================*/
struct noise_estimator {
    int num_bins;
    int sample_rate;
    
    /* 功率谱平滑 */
    float *S;               /* 平滑功率谱 */
    float *S_min;           /* 最小功率谱 */
    float *S_tmp;           /* 临时最小值 */
    
    /* 噪声估计 */
    float *noise_power;     /* 噪声功率谱估计 */
    
    /* 语音存在概率 */
    float *speech_prob;     /* 语音存在概率 */
    
    /* 后验SNR */
    float *gamma;           /* 后验SNR */
    float *xi;              /* 先验SNR */
    float *xi_prev;         /* 上一帧先验SNR */
    
    /* 最小值追踪 */
    int subframe_count;     /* 子帧计数 */
    int l_counter;          /* L帧计数器 */
    
    /* 初始化状态 */
    bool initialized;
    int init_frames;        /* 初始化帧数 */
};

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

noise_estimator_t* noise_estimator_create(int num_bins, int sample_rate) {
    noise_estimator_t *ne = (noise_estimator_t*)ecnr_calloc(1, sizeof(noise_estimator_t));
    if (ne == NULL) return NULL;
    
    ne->num_bins = num_bins;
    ne->sample_rate = sample_rate;
    
    /* 分配数组 */
    ne->S = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->S_min = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->S_tmp = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->noise_power = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->speech_prob = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->gamma = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->xi = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    ne->xi_prev = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    
    if (!ne->S || !ne->S_min || !ne->S_tmp || !ne->noise_power ||
        !ne->speech_prob || !ne->gamma || !ne->xi || !ne->xi_prev) {
        noise_estimator_destroy(ne);
        return NULL;
    }
    
    noise_estimator_reset(ne);
    return ne;
}

void noise_estimator_destroy(noise_estimator_t *ne) {
    if (ne == NULL) return;
    
    if (ne->S) ecnr_aligned_free(ne->S);
    if (ne->S_min) ecnr_aligned_free(ne->S_min);
    if (ne->S_tmp) ecnr_aligned_free(ne->S_tmp);
    if (ne->noise_power) ecnr_aligned_free(ne->noise_power);
    if (ne->speech_prob) ecnr_aligned_free(ne->speech_prob);
    if (ne->gamma) ecnr_aligned_free(ne->gamma);
    if (ne->xi) ecnr_aligned_free(ne->xi);
    if (ne->xi_prev) ecnr_aligned_free(ne->xi_prev);
    
    ecnr_free(ne);
}

void noise_estimator_reset(noise_estimator_t *ne) {
    if (ne == NULL) return;
    
    for (int k = 0; k < ne->num_bins; k++) {
        ne->S[k] = NOISE_FLOOR;
        ne->S_min[k] = NOISE_FLOOR;
        ne->S_tmp[k] = NOISE_FLOOR;
        ne->noise_power[k] = NOISE_FLOOR;
        ne->speech_prob[k] = 0.0f;
        ne->gamma[k] = 1.0f;
        ne->xi[k] = 1.0f;
        ne->xi_prev[k] = 1.0f;
    }
    
    ne->subframe_count = 0;
    ne->l_counter = 0;
    ne->initialized = false;
    ne->init_frames = 0;
}

void noise_estimator_update(noise_estimator_t *ne,
                             const float *signal_power,
                             int num_bins) {
    if (ne == NULL || signal_power == NULL) return;
    
    int N = (num_bins < ne->num_bins) ? num_bins : ne->num_bins;
    
    /* 初始化阶段: 假设前几帧是纯噪声 */
    if (!ne->initialized) {
        ne->init_frames++;
        
        for (int k = 0; k < N; k++) {
            float power = signal_power[k] + NOISE_FLOOR;
            
            if (ne->init_frames == 1) {
                ne->S[k] = power;
                ne->S_min[k] = power;
                ne->S_tmp[k] = power;
                ne->noise_power[k] = power;
            } else {
                /* 取平均 */
                ne->noise_power[k] = (ne->noise_power[k] * (ne->init_frames - 1) + power) / ne->init_frames;
                ne->S[k] = ne->noise_power[k];
                ne->S_min[k] = ne->noise_power[k];
                ne->S_tmp[k] = ne->noise_power[k];
            }
        }
        
        if (ne->init_frames >= 10) {
            ne->initialized = true;
        }
        return;
    }
    
    /* MCRA算法 */
    for (int k = 0; k < N; k++) {
        float power = signal_power[k] + NOISE_FLOOR;
        
        /* 1. 平滑功率谱 */
        ne->S[k] = MCRA_ALPHA_S * ne->S[k] + (1.0f - MCRA_ALPHA_S) * power;
        
        /* 2. 计算后验SNR */
        ne->gamma[k] = power / (ne->noise_power[k] + NOISE_FLOOR);
        
        /* 3. 语音存在概率 (基于S_min比较) */
        float Sr = ne->S[k] / (ne->S_min[k] + NOISE_FLOOR);
        float p_speech = 0.0f;
        
        if (Sr > MCRA_DELTA) {
            p_speech = 1.0f;
        } else {
            p_speech = ecnr_clampf((Sr - 1.0f) / (MCRA_DELTA - 1.0f), 0.0f, 1.0f);
        }
        
        ne->speech_prob[k] = p_speech;
        
        /* 4. 更新噪声估计 */
        float alpha_d = MCRA_ALPHA_D + (1.0f - MCRA_ALPHA_D) * p_speech;
        ne->noise_power[k] = alpha_d * ne->noise_power[k] + (1.0f - alpha_d) * power;
        
        /* 5. 更新最小值追踪 */
        ne->S_tmp[k] = ecnr_minf(ne->S_tmp[k], ne->S[k]);
    }
    
    /* 6. 周期性重置最小值 */
    ne->subframe_count++;
    if (ne->subframe_count >= MCRA_L / 4) {
        ne->subframe_count = 0;
        ne->l_counter++;
        
        for (int k = 0; k < N; k++) {
            ne->S_min[k] = ecnr_minf(ne->S_min[k], ne->S_tmp[k]);
        }
        
        if (ne->l_counter >= 4) {
            ne->l_counter = 0;
            for (int k = 0; k < N; k++) {
                ne->S_min[k] = ne->S_tmp[k];
                ne->S_tmp[k] = ne->S[k];
            }
        }
    }
}

void noise_estimator_get_noise(const noise_estimator_t *ne,
                                float *noise_power,
                                int num_bins) {
    if (ne == NULL || noise_power == NULL) return;
    
    int N = (num_bins < ne->num_bins) ? num_bins : ne->num_bins;
    memcpy(noise_power, ne->noise_power, sizeof(float) * N);
}

void noise_estimator_get_speech_prob(const noise_estimator_t *ne,
                                      float *speech_prob,
                                      int num_bins) {
    if (ne == NULL || speech_prob == NULL) return;
    
    int N = (num_bins < ne->num_bins) ? num_bins : ne->num_bins;
    memcpy(speech_prob, ne->speech_prob, sizeof(float) * N);
}

void noise_estimator_get_snr(const noise_estimator_t *ne,
                              float *snr,
                              int num_bins) {
    if (ne == NULL || snr == NULL) return;
    
    int N = (num_bins < ne->num_bins) ? num_bins : ne->num_bins;
    memcpy(snr, ne->gamma, sizeof(float) * N);
}
