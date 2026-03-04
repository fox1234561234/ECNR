/**
 * @file pbfdaf.h
 * @brief 分块频域自适应滤波器 (PBFDAF) 接口定义
 * 
 * Partitioned Block Frequency-Domain Adaptive Filter
 * 用于回声消除的线性自适应滤波
 */

#ifndef ECNR_PBFDAF_H
#define ECNR_PBFDAF_H

#include "../common/fft_wrapper.h"
#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 配置参数
 *===========================================================================*/
#define PBFDAF_MIN_MU           0.0001f     /* 最小步长 */
#define PBFDAF_MAX_MU           1.0f        /* 最大步长 */
#define PBFDAF_DEFAULT_MU       0.5f        /* 默认步长 */
#define PBFDAF_REG_FACTOR       1e-8f       /* 正则化因子 */

/*============================================================================
 * PBFDAF结构
 *===========================================================================*/
typedef struct pbfdaf pbfdaf_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建PBFDAF滤波器
 * @param frame_size    帧大小 (采样点)
 * @param num_partitions 分区数 (决定滤波器长度)
 * @return PBFDAF指针
 */
pbfdaf_t* pbfdaf_create(int frame_size, int num_partitions);

/**
 * @brief 销毁PBFDAF滤波器
 */
void pbfdaf_destroy(pbfdaf_t *pf);

/**
 * @brief 重置PBFDAF滤波器
 */
void pbfdaf_reset(pbfdaf_t *pf);

/**
 * @brief 处理一帧数据
 * @param pf            PBFDAF滤波器
 * @param capture       近端输入 (麦克风信号)
 * @param render        远端输入 (参考信号)
 * @param output        输出 (回声消除后的信号)
 * @param adapt_enable  是否启用自适应 (双讲时应禁用)
 */
void pbfdaf_process(pbfdaf_t *pf,
                    const float *capture,
                    const float *render,
                    float *output,
                    bool adapt_enable);

/**
 * @brief 仅进行滤波 (不更新系数)
 */
void pbfdaf_filter_only(pbfdaf_t *pf,
                        const float *capture,
                        const float *render,
                        float *output);

/**
 * @brief 获取回声估计信号
 */
void pbfdaf_get_echo_estimate(pbfdaf_t *pf, float *echo_est);

/**
 * @brief 设置步长参数
 */
void pbfdaf_set_mu(pbfdaf_t *pf, float mu);

/**
 * @brief 获取当前步长
 */
float pbfdaf_get_mu(const pbfdaf_t *pf);

/**
 * @brief 获取滤波器长度 (采样点)
 */
int pbfdaf_get_filter_length(const pbfdaf_t *pf);

/**
 * @brief 计算回声回损增强 (ERLE)
 */
float pbfdaf_get_erle(const pbfdaf_t *pf);

/**
 * @brief 获取滤波器系数能量
 */
float pbfdaf_get_filter_energy(const pbfdaf_t *pf);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_PBFDAF_H */
