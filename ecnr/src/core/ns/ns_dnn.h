/**
 * @file ns_dnn.h
 * @brief DNN降噪模块接口定义
 * 
 * 提供轻量级DNN降噪的抽象接口层，支持：
 * - RNNoise集成
 * - 自定义训练模型集成
 * - 运行时动态切换传统NS和DNN NS
 * 
 * 设计原则：
 * 1. 后端无关 - 通过回调函数支持不同的DNN实现
 * 2. 零拷贝 - 直接操作音频缓冲区
 * 3. 可选依赖 - DNN模块可完全禁用编译
 */

#ifndef ECNR_NS_DNN_H
#define ECNR_NS_DNN_H

#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * DNN后端类型定义
 *===========================================================================*/

/**
 * @brief DNN后端类型枚举
 */
typedef enum {
    NS_DNN_BACKEND_NONE = 0,        /* 禁用DNN */
    NS_DNN_BACKEND_RNNOISE,         /* RNNoise (Mozilla) */
    NS_DNN_BACKEND_NSNET2,          /* NSNet2 (Microsoft) */
    NS_DNN_BACKEND_CUSTOM,          /* 自定义模型 */
    NS_DNN_BACKEND_COUNT
} ns_dnn_backend_t;

/**
 * @brief DNN模型信息结构
 */
typedef struct {
    const char *name;               /* 模型名称 */
    const char *version;            /* 模型版本 */
    int sample_rate;                /* 支持的采样率 */
    int frame_size;                 /* 需要的帧大小 (samples) */
    int lookahead;                  /* 前瞻延迟 (samples) */
    size_t model_size_bytes;        /* 模型大小 */
    size_t state_size_bytes;        /* 运行时状态大小 */
    bool supports_vad;              /* 是否支持VAD输出 */
} ns_dnn_model_info_t;

/*============================================================================
 * DNN后端回调接口
 * 
 * 通过实现这些回调函数来适配不同的DNN框架
 *===========================================================================*/

/**
 * @brief DNN后端回调函数集
 */
typedef struct {
    /**
     * @brief 初始化DNN模型
     * @param model_path  模型文件路径 (可为NULL使用内置模型)
     * @param sample_rate 采样率
     * @param user_data   用户数据指针
     * @return 成功返回模型句柄, 失败返回NULL
     */
    void* (*init)(const char *model_path, int sample_rate, void *user_data);
    
    /**
     * @brief 释放DNN模型
     * @param handle 模型句柄
     */
    void (*destroy)(void *handle);
    
    /**
     * @brief 重置模型状态
     * @param handle 模型句柄
     */
    void (*reset)(void *handle);
    
    /**
     * @brief 处理一帧音频
     * @param handle    模型句柄
     * @param input     输入音频帧 (浮点, [-1,1])
     * @param output    输出音频帧 (浮点, [-1,1])
     * @param samples   采样点数
     * @return 0成功, 负值失败
     * 
     * @note input和output可以指向同一缓冲区
     */
    int (*process)(void *handle, const float *input, float *output, int samples);
    
    /**
     * @brief 获取频带增益掩码 (可选)
     * @param handle    模型句柄
     * @param gains     输出增益数组
     * @param num_bands 频带数量
     * @return 0成功, 负值表示不支持
     */
    int (*get_gains)(void *handle, float *gains, int num_bands);
    
    /**
     * @brief 获取VAD概率 (可选)
     * @param handle 模型句柄
     * @return VAD概率 [0,1], 负值表示不支持
     */
    float (*get_vad)(void *handle);
    
    /**
     * @brief 获取模型信息
     * @param info 输出模型信息结构
     */
    void (*get_info)(ns_dnn_model_info_t *info);
    
} ns_dnn_backend_ops_t;

/*============================================================================
 * DNN降噪器主结构
 *===========================================================================*/

typedef struct ns_dnn ns_dnn_t;

/**
 * @brief DNN降噪配置
 */
typedef struct {
    ns_dnn_backend_t backend;       /* 后端类型 */
    const char *model_path;         /* 模型路径 (NULL=内置模型) */
    int sample_rate;                /* 采样率 */
    int frame_size;                 /* 帧大小 (samples) */
    
    /* 混合模式参数 */
    bool enable_hybrid;             /* 启用混合模式 (DNN + 传统NS) */
    float dnn_weight;               /* DNN结果权重 [0,1] */
    
    /* VAD相关 */
    bool use_dnn_vad;               /* 使用DNN的VAD输出 */
    float vad_threshold;            /* VAD阈值 */
    
    /* 自定义后端 */
    const ns_dnn_backend_ops_t *custom_ops;  /* 自定义后端回调 */
    void *custom_user_data;         /* 自定义用户数据 */
} ns_dnn_config_t;

/*============================================================================
 * DNN降噪器API
 *===========================================================================*/

/**
 * @brief 创建DNN降噪器
 * @param config 配置参数
 * @return 成功返回句柄, 失败返回NULL
 */
ns_dnn_t* ns_dnn_create(const ns_dnn_config_t *config);

/**
 * @brief 销毁DNN降噪器
 */
void ns_dnn_destroy(ns_dnn_t *dnn);

/**
 * @brief 重置DNN状态
 */
void ns_dnn_reset(ns_dnn_t *dnn);

/**
 * @brief 处理一帧音频
 * @param dnn     DNN句柄
 * @param input   输入帧 (浮点, [-1,1])
 * @param output  输出帧 (浮点, [-1,1])
 * @param samples 采样点数
 * @return 0成功, 负值失败
 */
int ns_dnn_process(ns_dnn_t *dnn, const float *input, float *output, int samples);

/**
 * @brief 处理一帧音频 (int16格式)
 * @param dnn     DNN句柄
 * @param input   输入帧 (int16)
 * @param output  输出帧 (int16)
 * @param samples 采样点数
 * @return 0成功, 负值失败
 */
int ns_dnn_process_i16(ns_dnn_t *dnn, const int16_t *input, int16_t *output, int samples);

/**
 * @brief 获取最后一帧的VAD概率
 * @param dnn DNN句柄
 * @return VAD概率 [0,1]
 */
float ns_dnn_get_vad(const ns_dnn_t *dnn);

/**
 * @brief 获取频带增益掩码
 * @param dnn       DNN句柄
 * @param gains     输出增益数组
 * @param num_bands 频带数量
 * @return 实际返回的频带数, 负值失败
 */
int ns_dnn_get_gains(const ns_dnn_t *dnn, float *gains, int num_bands);

/**
 * @brief 设置DNN权重 (混合模式)
 * @param dnn    DNN句柄
 * @param weight 权重 [0,1], 0=纯传统NS, 1=纯DNN
 */
void ns_dnn_set_weight(ns_dnn_t *dnn, float weight);

/**
 * @brief 获取当前模型信息
 */
int ns_dnn_get_model_info(const ns_dnn_t *dnn, ns_dnn_model_info_t *info);

/*============================================================================
 * 后端注册API
 *===========================================================================*/

/**
 * @brief 注册自定义DNN后端
 * @param backend_id 后端ID (NS_DNN_BACKEND_CUSTOM)
 * @param ops        回调函数集
 * @return 0成功, 负值失败
 */
int ns_dnn_register_backend(ns_dnn_backend_t backend_id, const ns_dnn_backend_ops_t *ops);

/**
 * @brief 检查后端是否可用
 * @param backend_id 后端ID
 * @return true可用, false不可用
 */
bool ns_dnn_backend_available(ns_dnn_backend_t backend_id);

/**
 * @brief 获取后端名称字符串
 */
const char* ns_dnn_backend_name(ns_dnn_backend_t backend_id);

/*============================================================================
 * 内置后端工厂函数 (条件编译)
 *===========================================================================*/

#ifdef ECNR_ENABLE_RNNOISE
/**
 * @brief 获取RNNoise后端操作函数集
 */
const ns_dnn_backend_ops_t* ns_dnn_get_rnnoise_ops(void);
#endif

#ifdef ECNR_ENABLE_NSNET2
/**
 * @brief 获取NSNet2后端操作函数集
 */
const ns_dnn_backend_ops_t* ns_dnn_get_nsnet2_ops(void);
#endif

/*============================================================================
 * 默认配置
 *===========================================================================*/

#define NS_DNN_CONFIG_DEFAULT {                 \
    .backend = NS_DNN_BACKEND_NONE,             \
    .model_path = NULL,                         \
    .sample_rate = 16000,                       \
    .frame_size = 160,                          \
    .enable_hybrid = false,                     \
    .dnn_weight = 1.0f,                         \
    .use_dnn_vad = true,                        \
    .vad_threshold = 0.5f,                      \
    .custom_ops = NULL,                         \
    .custom_user_data = NULL                    \
}

#ifdef __cplusplus
}
#endif

#endif /* ECNR_NS_DNN_H */
