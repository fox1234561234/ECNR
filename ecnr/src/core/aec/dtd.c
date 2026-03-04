/**
 * @file dtd.c
 * @brief 双讲检测器实现
 * 
 * 基于相干性和能量比的双讲检测
 */

#include "dtd.h"
#include "../platform/platform.h"
#include <math.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/
#define SMOOTH_FACTOR           0.9f
#define ENERGY_FLOOR            1e-10f
#define NEAR_END_ENERGY_TH      1e-8f
#define FAR_END_ENERGY_TH       1e-8f

/*============================================================================
 * DTD内部结构
 *===========================================================================*/
struct dtd_detector {
    int frame_size;
    int sample_rate;
    
    /* 能量估计 */
    float near_end_energy;
    float far_end_energy;
    float error_energy;
    
    /* 相干性估计 */
    float Sxy_re;           /* 交叉谱密度实部 */
    float Sxy_im;           /* 交叉谱密度虚部 */
    float Sxx;              /* 近端自功率谱 */
    float Syy;              /* 远端自功率谱 */
    float coherence;        /* 相干性 */
    
    /* 状态 */
    bool double_talk;
    bool near_end_active;
    bool far_end_active;
    int hangover_count;
    
    /* 阈值 */
    float coherence_threshold;
    float energy_ratio_threshold;
};

/*============================================================================
 * 内部函数
 *===========================================================================*/

/**
 * @brief 计算帧能量
 */
static float calc_energy(const float *data, int samples) {
    float energy = 0.0f;
    for (int i = 0; i < samples; i++) {
        energy += data[i] * data[i];
    }
    return energy / samples + ENERGY_FLOOR;
}

/**
 * @brief 平滑更新
 */
static float smooth_update(float old_val, float new_val, float alpha) {
    return alpha * old_val + (1.0f - alpha) * new_val;
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

dtd_detector_t* dtd_create(int frame_size, int sample_rate) {
    dtd_detector_t *dtd = (dtd_detector_t*)ecnr_calloc(1, sizeof(dtd_detector_t));
    if (dtd == NULL) return NULL;
    
    dtd->frame_size = frame_size;
    dtd->sample_rate = sample_rate;
    dtd->coherence_threshold = DTD_COHERENCE_THRESHOLD;
    dtd->energy_ratio_threshold = DTD_ENERGY_RATIO_TH;
    
    dtd_reset(dtd);
    return dtd;
}

void dtd_destroy(dtd_detector_t *dtd) {
    if (dtd) {
        ecnr_free(dtd);
    }
}

void dtd_reset(dtd_detector_t *dtd) {
    if (dtd == NULL) return;
    
    dtd->near_end_energy = ENERGY_FLOOR;
    dtd->far_end_energy = ENERGY_FLOOR;
    dtd->error_energy = ENERGY_FLOOR;
    
    dtd->Sxy_re = 0.0f;
    dtd->Sxy_im = 0.0f;
    dtd->Sxx = ENERGY_FLOOR;
    dtd->Syy = ENERGY_FLOOR;
    dtd->coherence = 0.0f;
    
    dtd->double_talk = false;
    dtd->near_end_active = false;
    dtd->far_end_active = false;
    dtd->hangover_count = 0;
}

bool dtd_detect(dtd_detector_t *dtd,
                const float *near_end,
                const float *far_end,
                const float *error,
                int samples) {
    if (dtd == NULL || near_end == NULL || far_end == NULL) {
        return false;
    }
    
    /* 计算当前帧能量 */
    float ne_energy = calc_energy(near_end, samples);
    float fe_energy = calc_energy(far_end, samples);
    float err_energy = error ? calc_energy(error, samples) : ne_energy;
    
    /* 平滑更新能量估计 */
    dtd->near_end_energy = smooth_update(dtd->near_end_energy, ne_energy, SMOOTH_FACTOR);
    dtd->far_end_energy = smooth_update(dtd->far_end_energy, fe_energy, SMOOTH_FACTOR);
    dtd->error_energy = smooth_update(dtd->error_energy, err_energy, SMOOTH_FACTOR);
    
    /* 检测近端/远端活动 */
    dtd->near_end_active = (dtd->near_end_energy > NEAR_END_ENERGY_TH);
    dtd->far_end_active = (dtd->far_end_energy > FAR_END_ENERGY_TH);
    
    /* 计算交叉相关 (简化版，仅计算零延迟点) */
    float cross_re = 0.0f;
    for (int i = 0; i < samples; i++) {
        cross_re += near_end[i] * far_end[i];
    }
    cross_re /= samples;
    
    /* 平滑更新交叉谱密度 */
    dtd->Sxy_re = smooth_update(dtd->Sxy_re, cross_re, SMOOTH_FACTOR);
    dtd->Sxx = smooth_update(dtd->Sxx, ne_energy, SMOOTH_FACTOR);
    dtd->Syy = smooth_update(dtd->Syy, fe_energy, SMOOTH_FACTOR);
    
    /* 计算相干性: |Sxy|^2 / (Sxx * Syy) */
    float denom = dtd->Sxx * dtd->Syy + ENERGY_FLOOR;
    float coh_sq = (dtd->Sxy_re * dtd->Sxy_re + dtd->Sxy_im * dtd->Sxy_im) / denom;
    dtd->coherence = sqrtf(ecnr_clampf(coh_sq, 0.0f, 1.0f));
    
    /* 双讲检测逻辑 */
    bool current_dt = false;
    
    if (dtd->near_end_active && dtd->far_end_active) {
        /* 方法1: 相干性检测 - 高相干性表示回声，低相干性表示双讲 */
        if (dtd->coherence < dtd->coherence_threshold) {
            current_dt = true;
        }
        
        /* 方法2: 能量比检测 - 误差能量与远端能量比 */
        float ratio = dtd->error_energy / (dtd->far_end_energy + ENERGY_FLOOR);
        if (ratio > dtd->energy_ratio_threshold) {
            current_dt = true;
        }
    }
    
    /* 挂起处理，防止抖动 */
    if (current_dt) {
        dtd->double_talk = true;
        dtd->hangover_count = DTD_HANGOVER_FRAMES;
    } else if (dtd->hangover_count > 0) {
        dtd->hangover_count--;
        dtd->double_talk = true;
    } else {
        dtd->double_talk = false;
    }
    
    return dtd->double_talk;
}

bool dtd_is_double_talk(const dtd_detector_t *dtd) {
    return dtd ? dtd->double_talk : false;
}

bool dtd_is_near_end_active(const dtd_detector_t *dtd) {
    return dtd ? dtd->near_end_active : false;
}

bool dtd_is_far_end_active(const dtd_detector_t *dtd) {
    return dtd ? dtd->far_end_active : false;
}

float dtd_get_coherence(const dtd_detector_t *dtd) {
    return dtd ? dtd->coherence : 0.0f;
}

void dtd_set_threshold(dtd_detector_t *dtd, float threshold) {
    if (dtd) {
        dtd->coherence_threshold = ecnr_clampf(threshold, 0.1f, 0.95f);
    }
}
