/**
 * @file ns_core.h
 * @brief NS核心模块接口定义
 * 
 * 支持两种降噪模式:
 * - 传统NS (MCRA + MMSE)
 * - DNN NS (RNNoise等)
 */

#ifndef ECNR_NS_CORE_H
#define ECNR_NS_CORE_H

#include "../../include/ecnr_types.h"
#include "../../include/ecnr_config.h"
#include "ns_dnn.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief NS处理模式
 */
typedef enum {
    NS_MODE_TRADITIONAL = 0,    /* 传统MCRA + MMSE */
    NS_MODE_DNN,                /* 纯DNN降噪 */
    NS_MODE_HYBRID              /* 混合模式 (传统 + DNN) */
} ns_mode_t;

/**
 * @brief NS扩展配置
 */
typedef struct {
    ecnr_ns_config_t basic;     /* 基础配置 */
    ns_mode_t mode;             /* 处理模式 */
    ns_dnn_backend_t dnn_backend;  /* DNN后端类型 */
    const char *dnn_model_path; /* DNN模型路径 */
    float dnn_weight;           /* 混合模式下DNN权重 [0-1] */
} ns_extended_config_t;

typedef struct ns_core ns_core_t;

/**
 * @brief 创建NS核心模块
 */
ns_core_t* ns_core_create(int sample_rate, int frame_size, const ecnr_ns_config_t *config);

/**
 * @brief 创建NS核心模块 (扩展配置)
 */
ns_core_t* ns_core_create_ex(int sample_rate, int frame_size, const ns_extended_config_t *config);

/**
 * @brief 销毁NS核心模块
 */
void ns_core_destroy(ns_core_t *ns);

/**
 * @brief 重置NS核心模块
 */
void ns_core_reset(ns_core_t *ns);

/**
 * @brief 处理一帧数据
 */
void ns_core_process(ns_core_t *ns, const float *input, float *output, int samples);

/**
 * @brief 设置噪声抑制等级
 */
void ns_core_set_level(ns_core_t *ns, ecnr_ns_level_t level);

/**
 * @brief 获取当前噪声抑制量 (dB)
 */
float ns_core_get_suppression(const ns_core_t *ns);

/**
 * @brief 设置NS处理模式
 * @param ns   NS句柄
 * @param mode 处理模式
 * @return 0成功, 负值失败
 */
int ns_core_set_mode(ns_core_t *ns, ns_mode_t mode);

/**
 * @brief 获取当前处理模式
 */
ns_mode_t ns_core_get_mode(const ns_core_t *ns);

/**
 * @brief 设置混合模式DNN权重
 * @param ns     NS句柄
 * @param weight DNN权重 [0-1], 0=纯传统, 1=纯DNN
 */
void ns_core_set_dnn_weight(ns_core_t *ns, float weight);

/**
 * @brief 获取VAD概率 (DNN模式下可用)
 */
float ns_core_get_vad(const ns_core_t *ns);

/**
 * @brief 检查DNN后端是否可用
 */
bool ns_core_dnn_available(ns_dnn_backend_t backend);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_NS_CORE_H */
