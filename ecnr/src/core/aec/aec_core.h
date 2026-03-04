/**
 * @file aec_core.h
 * @brief AEC核心模块接口定义
 * 
 * 整合延迟估计、自适应滤波、双讲检测和残余抑制
 */

#ifndef ECNR_AEC_CORE_H
#define ECNR_AEC_CORE_H

#include "../../include/ecnr_types.h"
#include "../../include/ecnr_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * AEC核心结构
 *===========================================================================*/
typedef struct aec_core aec_core_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建AEC核心模块
 * @param sample_rate   采样率
 * @param frame_size    帧大小
 * @param config        AEC配置
 * @return AEC核心模块指针
 */
aec_core_t* aec_core_create(int sample_rate, 
                             int frame_size,
                             const ecnr_aec_config_t *config);

/**
 * @brief 销毁AEC核心模块
 */
void aec_core_destroy(aec_core_t *aec);

/**
 * @brief 重置AEC核心模块
 */
void aec_core_reset(aec_core_t *aec);

/**
 * @brief 处理一帧数据
 * @param aec       AEC核心模块
 * @param near_end  近端信号 (麦克风)
 * @param far_end   远端信号 (参考)
 * @param output    输出信号
 * @param samples   采样点数
 */
void aec_core_process(aec_core_t *aec,
                      const float *near_end,
                      const float *far_end,
                      float *output,
                      int samples);

/**
 * @brief 设置AEC模式
 */
void aec_core_set_mode(aec_core_t *aec, ecnr_aec_mode_t mode);

/**
 * @brief 启用/禁用非线性处理
 */
void aec_core_set_nlp_enable(aec_core_t *aec, bool enable);

/**
 * @brief 手动设置延迟
 */
void aec_core_set_delay(aec_core_t *aec, int delay_samples);

/**
 * @brief 获取估计的延迟
 */
int aec_core_get_delay(const aec_core_t *aec);

/**
 * @brief 获取ERLE (回声回损增强)
 */
float aec_core_get_erle(const aec_core_t *aec);

/**
 * @brief 检查是否处于双讲状态
 */
bool aec_core_is_double_talk(const aec_core_t *aec);

/**
 * @brief 获取AEC状态
 */
ecnr_state_t aec_core_get_state(const aec_core_t *aec);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_AEC_CORE_H */
