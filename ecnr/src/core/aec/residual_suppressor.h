/**
 * @file residual_suppressor.h
 * @brief 残余回声抑制器接口定义
 * 
 * 非线性处理模块，用于抑制线性滤波器无法消除的残余回声
 */

#ifndef ECNR_RESIDUAL_SUPPRESSOR_H
#define ECNR_RESIDUAL_SUPPRESSOR_H

#include "../common/fft_wrapper.h"
#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 配置参数
 *===========================================================================*/
#define RES_SUP_MIN_GAIN        0.01f       /* 最小增益 (-40dB) */
#define RES_SUP_OVERSUPP_FACTOR 1.2f        /* 过抑制因子 */

/*============================================================================
 * 残余抑制器结构
 *===========================================================================*/
typedef struct residual_suppressor residual_suppressor_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建残余回声抑制器
 * @param frame_size    帧大小
 * @param sample_rate   采样率
 * @return 抑制器指针
 */
residual_suppressor_t* residual_suppressor_create(int frame_size, int sample_rate);

/**
 * @brief 销毁残余回声抑制器
 */
void residual_suppressor_destroy(residual_suppressor_t *rs);

/**
 * @brief 重置残余回声抑制器
 */
void residual_suppressor_reset(residual_suppressor_t *rs);

/**
 * @brief 处理一帧数据
 * @param rs            抑制器
 * @param aec_output    AEC输出 (误差信号)
 * @param echo_estimate 回声估计
 * @param far_end       远端信号
 * @param output        输出信号
 * @param samples       采样点数
 * @param erle          当前ERLE值
 */
void residual_suppressor_process(residual_suppressor_t *rs,
                                  const float *aec_output,
                                  const float *echo_estimate,
                                  const float *far_end,
                                  float *output,
                                  int samples,
                                  float erle);

/**
 * @brief 设置抑制强度
 * @param rs        抑制器
 * @param level     抑制等级 (0-3)
 */
void residual_suppressor_set_level(residual_suppressor_t *rs, int level);

/**
 * @brief 获取当前抑制量 (dB)
 */
float residual_suppressor_get_suppression(const residual_suppressor_t *rs);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_RESIDUAL_SUPPRESSOR_H */
