/**
 * @file dtd.h
 * @brief 双讲检测器 (Double-Talk Detector) 接口定义
 */

#ifndef ECNR_DTD_H
#define ECNR_DTD_H

#include "../../include/ecnr_types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 配置参数
 *===========================================================================*/
#define DTD_HANGOVER_FRAMES     5       /* 双讲结束后的挂起帧数 */
#define DTD_COHERENCE_THRESHOLD 0.7f    /* 相干性阈值 */
#define DTD_ENERGY_RATIO_TH     2.0f    /* 能量比阈值 */

/*============================================================================
 * DTD结构
 *===========================================================================*/
typedef struct dtd_detector dtd_detector_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建DTD检测器
 * @param frame_size    帧大小
 * @param sample_rate   采样率
 * @return DTD检测器指针
 */
dtd_detector_t* dtd_create(int frame_size, int sample_rate);

/**
 * @brief 销毁DTD检测器
 */
void dtd_destroy(dtd_detector_t *dtd);

/**
 * @brief 重置DTD检测器
 */
void dtd_reset(dtd_detector_t *dtd);

/**
 * @brief 检测双讲
 * @param dtd           DTD检测器
 * @param near_end      近端信号
 * @param far_end       远端信号
 * @param error         AEC误差信号
 * @param samples       采样点数
 * @return true表示检测到双讲
 */
bool dtd_detect(dtd_detector_t *dtd,
                const float *near_end,
                const float *far_end,
                const float *error,
                int samples);

/**
 * @brief 获取当前双讲状态
 */
bool dtd_is_double_talk(const dtd_detector_t *dtd);

/**
 * @brief 获取近端活动状态
 */
bool dtd_is_near_end_active(const dtd_detector_t *dtd);

/**
 * @brief 获取远端活动状态
 */
bool dtd_is_far_end_active(const dtd_detector_t *dtd);

/**
 * @brief 获取相干性值
 */
float dtd_get_coherence(const dtd_detector_t *dtd);

/**
 * @brief 设置相干性阈值
 */
void dtd_set_threshold(dtd_detector_t *dtd, float threshold);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_DTD_H */
