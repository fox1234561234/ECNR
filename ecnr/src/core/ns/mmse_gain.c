/**
 * @file mmse_gain.c
 * @brief MMSE-STSA增益计算实现
 */

#include "mmse_gain.h"
#include "../platform/platform.h"
#include <math.h>

/*============================================================================
 * MMSE参数
 *===========================================================================*/
#define GAIN_FLOOR              0.1f    /* 最小增益 */
#define XI_SMOOTH               0.98f   /* 先验SNR平滑因子 */
#define AA                      0.98f   /* DD估计参数 */

/* 不同抑制等级的增益下限 */
static const float GAIN_FLOORS[] = {
    0.5f,   /* Level 0: 关闭 */
    0.25f,  /* Level 1: 轻度 */
    0.1f,   /* Level 2: 中度 */
    0.05f,  /* Level 3: 重度 */
    0.02f   /* Level 4: 激进 */
};

/*============================================================================
 * MMSE增益计算器内部结构
 *===========================================================================*/
struct mmse_gain {
    int num_bins;
    float *xi;          /* 先验SNR */
    float *xi_prev;     /* 上一帧先验SNR */
    float *gain_prev;   /* 上一帧增益 */
    int level;          /* 抑制等级 */
    float gain_floor;   /* 增益下限 */
};

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

mmse_gain_t* mmse_gain_create(int num_bins) {
    mmse_gain_t *mg = (mmse_gain_t*)ecnr_calloc(1, sizeof(mmse_gain_t));
    if (mg == NULL) return NULL;
    
    mg->num_bins = num_bins;
    mg->level = 2;
    mg->gain_floor = GAIN_FLOORS[2];
    
    mg->xi = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    mg->xi_prev = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    mg->gain_prev = (float*)ecnr_aligned_malloc(sizeof(float) * num_bins, ECNR_ALIGN_SIZE);
    
    if (!mg->xi || !mg->xi_prev || !mg->gain_prev) {
        mmse_gain_destroy(mg);
        return NULL;
    }
    
    mmse_gain_reset(mg);
    return mg;
}

void mmse_gain_destroy(mmse_gain_t *mg) {
    if (mg == NULL) return;
    
    if (mg->xi) ecnr_aligned_free(mg->xi);
    if (mg->xi_prev) ecnr_aligned_free(mg->xi_prev);
    if (mg->gain_prev) ecnr_aligned_free(mg->gain_prev);
    
    ecnr_free(mg);
}

void mmse_gain_reset(mmse_gain_t *mg) {
    if (mg == NULL) return;
    
    for (int k = 0; k < mg->num_bins; k++) {
        mg->xi[k] = 1.0f;
        mg->xi_prev[k] = 1.0f;
        mg->gain_prev[k] = 1.0f;
    }
}

void mmse_gain_compute(mmse_gain_t *mg,
                        const float *signal_power,
                        const float *noise_power,
                        float *gain,
                        int num_bins) {
    if (mg == NULL || signal_power == NULL || noise_power == NULL || gain == NULL) {
        return;
    }
    
    int N = (num_bins < mg->num_bins) ? num_bins : mg->num_bins;
    float floor = mg->gain_floor;
    
    for (int k = 0; k < N; k++) {
        /* 后验SNR: gamma = |Y|^2 / lambda_d */
        float gamma = signal_power[k] / (noise_power[k] + 1e-10f);
        
        /* 先验SNR估计 (Decision-Directed方法) */
        /* xi = aa * G_prev^2 * gamma_prev + (1-aa) * max(gamma-1, 0) */
        float xi_ml = ecnr_maxf(gamma - 1.0f, 0.0f);
        mg->xi[k] = AA * mg->gain_prev[k] * mg->gain_prev[k] * mg->xi_prev[k] + 
                    (1.0f - AA) * xi_ml;
        mg->xi[k] = ecnr_maxf(mg->xi[k], 1e-3f);
        
        /* MMSE-STSA增益: G = sqrt(xi/(1+xi)) * exp(0.5 * E1(v)) */
        /* 简化版本: G = xi / (1 + xi) */
        float g = mg->xi[k] / (1.0f + mg->xi[k]);
        
        /* 应用增益下限 */
        g = ecnr_maxf(g, floor);
        
        /* 平滑 */
        gain[k] = 0.5f * g + 0.5f * mg->gain_prev[k];
        
        /* 更新历史 */
        mg->xi_prev[k] = gamma;
        mg->gain_prev[k] = gain[k];
    }
}

void mmse_gain_set_level(mmse_gain_t *mg, int level) {
    if (mg == NULL) return;
    
    level = ecnr_clampf(level, 0, 4);
    mg->level = level;
    mg->gain_floor = GAIN_FLOORS[level];
}
