/**
 * @file vad_core.h
 * @brief VAD (Voice Activity Detection) 语音活动检测模块
 * 
 * 参考WebRTC VAD算法实现，采用GMM (Gaussian Mixture Model) 方法
 * 支持多种aggressiveness模式，适用于车载场景
 * 
 * 特点:
 * - 6频带能量特征提取
 * - GMM分类器 (语音/噪声两类)
 * - 支持8/16/32/48kHz采样率
 * - 4种检测灵敏度模式
 */

#ifndef ECNR_VAD_CORE_H
#define ECNR_VAD_CORE_H

#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 常量定义 (参考WebRTC)
 *===========================================================================*/

/* 频带数和高斯分量数 */
#define VAD_NUM_CHANNELS        6       /* 频带数 */
#define VAD_NUM_GAUSSIANS       2       /* 每频带高斯分量数 */
#define VAD_NUM_TABLE_VALUES    (VAD_NUM_CHANNELS * VAD_NUM_GAUSSIANS)

/* 帧长度 (支持10/20/30ms) */
#define VAD_FRAME_10MS          80      /* 8kHz, 10ms */
#define VAD_FRAME_20MS          160     /* 8kHz, 20ms */
#define VAD_FRAME_30MS          240     /* 8kHz, 30ms */

/* 能量阈值 */
#define VAD_MIN_ENERGY          10

/* 最大采样率倍数 */
#define VAD_MAX_RATE_MULT       6       /* 48kHz / 8kHz = 6 */

/*============================================================================
 * 数据结构
 *===========================================================================*/

/**
 * @brief VAD模式 (检测灵敏度)
 */
typedef enum {
    VAD_MODE_QUALITY = 0,       /* 高质量模式，语音保真优先 */
    VAD_MODE_LOW_BITRATE = 1,   /* 低码率模式，平衡 */
    VAD_MODE_AGGRESSIVE = 2,    /* 激进模式，抑制更多非语音 */
    VAD_MODE_VERY_AGGRESSIVE = 3 /* 非常激进，最大程度抑制噪声 */
} vad_mode_t;

/**
 * @brief VAD配置
 */
typedef struct {
    vad_mode_t mode;            /* 检测模式 */
    int frame_length_ms;        /* 帧长度 (10/20/30 ms) */
    float hangover_time_ms;     /* 挂起时间 */
} vad_config_t;

/**
 * @brief VAD状态信息
 */
typedef struct {
    bool is_speech;             /* 当前帧是否为语音 */
    float speech_probability;   /* 语音概率 [0, 1] */
    float frame_energy_db;      /* 帧能量 (dB) */
    int hangover_count;         /* 挂起计数 */
} vad_state_info_t;

/* VAD句柄 */
typedef struct vad_core vad_core_t;

/*============================================================================
 * 生命周期管理
 *===========================================================================*/

/**
 * @brief 创建VAD实例
 * 
 * @param sample_rate 采样率 (8000/16000/32000/48000)
 * @return VAD句柄，失败返回NULL
 */
vad_core_t* vad_core_create(int sample_rate);

/**
 * @brief 创建VAD实例 (带配置)
 */
vad_core_t* vad_core_create_ex(int sample_rate, const vad_config_t *config);

/**
 * @brief 销毁VAD实例
 */
void vad_core_destroy(vad_core_t *vad);

/**
 * @brief 重置VAD状态
 */
void vad_core_reset(vad_core_t *vad);

/*============================================================================
 * 处理接口
 *===========================================================================*/

/**
 * @brief 处理一帧音频数据
 * 
 * @param vad     VAD句柄
 * @param audio   音频数据 (int16_t PCM)
 * @param samples 采样点数 (必须对应10/20/30ms)
 * @return 1=语音, 0=非语音, -1=错误
 */
int vad_core_process(vad_core_t *vad, const int16_t *audio, int samples);

/**
 * @brief 处理一帧音频数据 (浮点格式)
 * 
 * @param vad     VAD句柄
 * @param audio   音频数据 (浮点, [-1, 1])
 * @param samples 采样点数
 * @return 1=语音, 0=非语音, -1=错误
 */
int vad_core_process_float(vad_core_t *vad, const float *audio, int samples);

/*============================================================================
 * 参数设置
 *===========================================================================*/

/**
 * @brief 设置VAD模式
 * 
 * @param vad  VAD句柄
 * @param mode 模式
 * @return 0成功, -1失败
 */
int vad_core_set_mode(vad_core_t *vad, vad_mode_t mode);

/**
 * @brief 获取当前模式
 */
vad_mode_t vad_core_get_mode(const vad_core_t *vad);

/*============================================================================
 * 状态查询
 *===========================================================================*/

/**
 * @brief 获取语音概率
 * 
 * @param vad VAD句柄
 * @return 语音概率 [0, 1]
 */
float vad_core_get_speech_probability(const vad_core_t *vad);

/**
 * @brief 获取详细状态
 */
void vad_core_get_state(const vad_core_t *vad, vad_state_info_t *state);

/**
 * @brief 检查采样率和帧长度是否有效
 * 
 * @param sample_rate 采样率
 * @param frame_samples 帧采样点数
 * @return 0=有效, -1=无效
 */
int vad_core_validate_rate_and_frame(int sample_rate, int frame_samples);

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief 初始化默认VAD配置
 */
void vad_config_init_default(vad_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_VAD_CORE_H */
