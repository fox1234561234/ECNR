/**
 * @file delay_estimator.h
 * @brief 延迟估计器接口定义
 * 
 * 基于互相关的延迟估计，用于AEC参考信号对齐
 */

#ifndef ECNR_DELAY_ESTIMATOR_H
#define ECNR_DELAY_ESTIMATOR_H

#include "../common/fft_wrapper.h"
#include "../common/ring_buffer.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 配置参数
 *===========================================================================*/
#define DELAY_EST_MAX_DELAY_MS      200     /* 最大延迟 (ms) */
#define DELAY_EST_HISTORY_BLOCKS    16      /* 历史块数 */
#define DELAY_EST_UPDATE_INTERVAL   10      /* 更新间隔 (帧数) */

/*============================================================================
 * 延迟估计器结构
 *===========================================================================*/
typedef struct delay_estimator delay_estimator_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建延迟估计器
 * @param sample_rate   采样率
 * @param frame_size    帧大小 (采样点)
 * @param max_delay_ms  最大延迟 (ms)
 * @return 延迟估计器指针
 */
delay_estimator_t* delay_estimator_create(int sample_rate, 
                                           int frame_size,
                                           int max_delay_ms);

/**
 * @brief 销毁延迟估计器
 */
void delay_estimator_destroy(delay_estimator_t *de);

/**
 * @brief 重置延迟估计器
 */
void delay_estimator_reset(delay_estimator_t *de);

/**
 * @brief 处理一帧，更新延迟估计
 * @param de        延迟估计器
 * @param capture   捕获信号 (近端)
 * @param render    渲染信号 (远端/参考)
 * @param samples   采样点数
 */
void delay_estimator_process(delay_estimator_t *de,
                              const float *capture,
                              const float *render,
                              int samples);

/**
 * @brief 获取估计的延迟 (采样点)
 */
int delay_estimator_get_delay(const delay_estimator_t *de);

/**
 * @brief 获取延迟估计的置信度 [0, 1]
 */
float delay_estimator_get_confidence(const delay_estimator_t *de);

/**
 * @brief 手动设置延迟
 */
void delay_estimator_set_delay(delay_estimator_t *de, int delay_samples);

/**
 * @brief 检查延迟是否稳定
 */
bool delay_estimator_is_stable(const delay_estimator_t *de);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_DELAY_ESTIMATOR_H */
