/**
 * @file beamformer.h
 * @brief 波束成形器接口定义
 * 
 * 双MIC波束成形，支持DSB和MVDR算法
 */

#ifndef ECNR_BEAMFORMER_H
#define ECNR_BEAMFORMER_H

#include "../../include/ecnr_types.h"
#include "../../include/ecnr_config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct beamformer beamformer_t;

/**
 * @brief 创建波束成形器
 */
beamformer_t* beamformer_create(int sample_rate, int frame_size, const ecnr_bf_config_t *config);

/**
 * @brief 销毁波束成形器
 */
void beamformer_destroy(beamformer_t *bf);

/**
 * @brief 重置波束成形器
 */
void beamformer_reset(beamformer_t *bf);

/**
 * @brief 处理双MIC信号
 * @param bf        波束成形器
 * @param mic0      主麦克风信号
 * @param mic1      辅麦克风信号
 * @param output    输出信号
 * @param samples   采样点数
 */
void beamformer_process(beamformer_t *bf,
                        const float *mic0,
                        const float *mic1,
                        float *output,
                        int samples);

/**
 * @brief 设置目标方向角度
 * @param bf        波束成形器
 * @param angle_deg 角度 (度), 0为正前方
 */
void beamformer_set_angle(beamformer_t *bf, float angle_deg);

/**
 * @brief 获取当前方向角度
 */
float beamformer_get_angle(const beamformer_t *bf);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_BEAMFORMER_H */
