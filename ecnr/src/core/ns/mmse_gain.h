/**
 * @file mmse_gain.h
 * @brief MMSE-STSA增益计算接口定义
 */

#ifndef ECNR_MMSE_GAIN_H
#define ECNR_MMSE_GAIN_H

#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * MMSE增益计算器结构
 *===========================================================================*/
typedef struct mmse_gain mmse_gain_t;

/**
 * @brief 创建MMSE增益计算器
 */
mmse_gain_t* mmse_gain_create(int num_bins);

/**
 * @brief 销毁MMSE增益计算器
 */
void mmse_gain_destroy(mmse_gain_t *mg);

/**
 * @brief 重置MMSE增益计算器
 */
void mmse_gain_reset(mmse_gain_t *mg);

/**
 * @brief 计算MMSE-STSA增益
 * @param mg            增益计算器
 * @param signal_power  信号功率谱
 * @param noise_power   噪声功率谱
 * @param gain          输出增益
 * @param num_bins      频点数
 */
void mmse_gain_compute(mmse_gain_t *mg,
                        const float *signal_power,
                        const float *noise_power,
                        float *gain,
                        int num_bins);

/**
 * @brief 设置噪声抑制等级
 */
void mmse_gain_set_level(mmse_gain_t *mg, int level);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_MMSE_GAIN_H */
