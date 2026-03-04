/**
 * @file noise_estimator.h
 * @brief 噪声估计器接口定义
 * 
 * 基于MCRA (Minima Controlled Recursive Averaging) 算法
 */

#ifndef ECNR_NOISE_ESTIMATOR_H
#define ECNR_NOISE_ESTIMATOR_H

#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 噪声估计器结构
 *===========================================================================*/
typedef struct noise_estimator noise_estimator_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建噪声估计器
 * @param num_bins  频点数
 * @param sample_rate 采样率
 * @return 噪声估计器指针
 */
noise_estimator_t* noise_estimator_create(int num_bins, int sample_rate);

/**
 * @brief 销毁噪声估计器
 */
void noise_estimator_destroy(noise_estimator_t *ne);

/**
 * @brief 重置噪声估计器
 */
void noise_estimator_reset(noise_estimator_t *ne);

/**
 * @brief 更新噪声估计
 * @param ne            噪声估计器
 * @param signal_power  输入信号功率谱
 * @param num_bins      频点数
 */
void noise_estimator_update(noise_estimator_t *ne,
                             const float *signal_power,
                             int num_bins);

/**
 * @brief 获取噪声功率谱估计
 * @param ne            噪声估计器
 * @param noise_power   输出噪声功率谱
 * @param num_bins      频点数
 */
void noise_estimator_get_noise(const noise_estimator_t *ne,
                                float *noise_power,
                                int num_bins);

/**
 * @brief 获取语音存在概率
 * @param ne            噪声估计器
 * @param speech_prob   输出语音存在概率
 * @param num_bins      频点数
 */
void noise_estimator_get_speech_prob(const noise_estimator_t *ne,
                                      float *speech_prob,
                                      int num_bins);

/**
 * @brief 获取后验SNR
 */
void noise_estimator_get_snr(const noise_estimator_t *ne,
                              float *snr,
                              int num_bins);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_NOISE_ESTIMATOR_H */
