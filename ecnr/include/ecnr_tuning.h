/**
 * @file ecnr_tuning.h
 * @brief ECNR调音参数定义
 * 
 * 定义实际调音过程中需要调整的各种参数
 * 这些参数可通过XML/CONF配置文件进行灵活配置
 */

#ifndef ECNR_TUNING_H
#define ECNR_TUNING_H

#include "ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * AEC调音参数
 *===========================================================================*/
typedef struct {
    /* 自适应滤波器参数 */
    float filter_step_size;         /* 自适应步长 mu (0.01-1.0), 默认0.5 */
    float filter_regularization;    /* 正则化因子 (1e-8 - 1e-4), 默认1e-6 */
    int filter_num_partitions;      /* 滤波器分区数 (2-16), 默认8 */
    
    /* 延迟估计参数 */
    int delay_search_min_ms;        /* 延迟搜索最小值 (ms), 默认0 */
    int delay_search_max_ms;        /* 延迟搜索最大值 (ms), 默认200 */
    float delay_correlation_threshold; /* 相关阈值 (0.3-0.9), 默认0.5 */
    int delay_update_interval_frames;  /* 延迟更新间隔 (帧数), 默认50 */
    
    /* 双讲检测参数 */
    float dtd_threshold;            /* 双讲检测阈值 (0.5-2.0), 默认0.85 */
    float dtd_hangover_frames;      /* 双讲检测保持帧数, 默认10 */
    float dtd_near_energy_min_db;   /* 近端能量最小门限 (dB), 默认-50 */
    float dtd_coherence_threshold;  /* 相干性阈值 (0.3-0.9), 默认0.6 */
    
    /* 残余回声抑制参数 */
    float res_suppression_min_db;   /* 最小抑制量 (dB), 默认-6 */
    float res_suppression_max_db;   /* 最大抑制量 (dB), 默认-40 */
    float res_echo_return_loss_db;  /* 回波返回损耗估计 (dB), 默认15 */
    float res_smoothing_factor;     /* 平滑因子 (0.7-0.99), 默认0.9 */
    bool res_enable_comfort_noise;  /* 是否添加舒适噪声 */
    float res_comfort_noise_level_db; /* 舒适噪声电平 (dB), 默认-60 */
} ecnr_aec_tuning_t;

/*============================================================================
 * NS调音参数
 *===========================================================================*/
typedef struct {
    /* 噪声估计参数 (MCRA) */
    float noise_est_alpha_s;        /* 平滑系数 alpha_s (0.8-0.99), 默认0.95 */
    float noise_est_alpha_d;        /* 噪声更新系数 (0.8-0.99), 默认0.85 */
    float noise_est_delta;          /* 最小值追踪偏移, 默认2.0 */
    int noise_est_min_track_len;    /* 最小值追踪窗口 (帧数), 默认96 */
    
    /* 语音存在概率 */
    float speech_prob_threshold;    /* 语音概率阈值 (0.3-0.8), 默认0.5 */
    float speech_prob_alpha;        /* 概率平滑系数 (0.7-0.95), 默认0.9 */
    
    /* MMSE增益计算参数 */
    float gain_floor_db;            /* 增益下限 (dB), 默认-25 */
    float gain_max_db;              /* 增益上限 (dB), 默认0 */
    float over_subtraction;         /* 过减因子 (1.0-4.0), 默认1.5 */
    float spectral_floor;           /* 谱下限 (0.01-0.1), 默认0.03 */
    
    /* 后处理参数 */
    float time_smoothing;           /* 时间域平滑 (0.5-0.95), 默认0.8 */
    float freq_smoothing;           /* 频率域平滑 (0.3-0.7), 默认0.5 */
    bool enable_music_noise_reduction; /* 启用音乐噪声抑制 */
} ecnr_ns_tuning_t;

/*============================================================================
 * 波束成形调音参数 (双MIC)
 *===========================================================================*/
typedef struct {
    /* 几何参数 */
    float mic_distance_mm;          /* MIC间距 (mm), 30-100, 默认60 */
    float target_angle_deg;         /* 目标方向角 (度), -90到+90, 默认0 */
    float beam_width_deg;           /* 波束宽度 (度), 30-120, 默认60 */
    
    /* DSB波束成形参数 */
    float dsb_weight_main;          /* 主麦克风权重 (0.5-1.0), 默认0.7 */
    float dsb_weight_ref;           /* 参考麦克风权重 (0.0-0.5), 默认0.3 */
    
    /* 自适应波束成形参数 */
    float adaptive_step_size;       /* 自适应步长 (0.01-0.5), 默认0.1 */
    float adaptive_constraint;      /* 约束因子 (0.1-1.0), 默认0.5 */
    int adaptive_update_interval;   /* 更新间隔 (帧数), 默认10 */
    
    /* 后滤波参数 */
    bool enable_postfilter;         /* 启用后滤波 */
    float postfilter_alpha;         /* 后滤波平滑因子 (0.8-0.99), 默认0.95 */
    float postfilter_beta;          /* 后滤波抑制因子 (0.5-2.0), 默认1.0 */
} ecnr_bf_tuning_t;

/*============================================================================
 * AGC调音参数
 *===========================================================================*/
typedef struct {
    /* 基础参数 */
    float target_level_dbfs;        /* 目标电平 (dBFS), -20到0, 默认-3 */
    float max_gain_db;              /* 最大增益 (dB), 0-30, 默认20 */
    float min_gain_db;              /* 最小增益 (dB), -30到0, 默认-10 */
    
    /* 动态响应参数 */
    float attack_time_ms;           /* 启动时间 (ms), 1-50, 默认5 */
    float release_time_ms;          /* 释放时间 (ms), 10-500, 默认50 */
    float hold_time_ms;             /* 保持时间 (ms), 0-200, 默认20 */
    
    /* 压缩参数 */
    float compression_threshold_db; /* 压缩门限 (dBFS), -40到0, 默认-20 */
    float compression_ratio;        /* 压缩比 (1.0-10.0), 默认2.0 */
    float expansion_threshold_db;   /* 扩展门限 (dBFS), -80到-40, 默认-60 */
    float expansion_ratio;          /* 扩展比 (0.1-1.0), 默认0.5 */
    
    /* 限幅参数 */
    float limiter_threshold_dbfs;   /* 限幅门限 (dBFS), -6到0, 默认-1 */
    float limiter_attack_ms;        /* 限幅启动时间 (ms), 0.1-5, 默认0.5 */
    float limiter_release_ms;       /* 限幅释放时间 (ms), 10-100, 默认50 */
} ecnr_agc_tuning_t;

/*============================================================================
 * 预处理调音参数
 *===========================================================================*/
typedef struct {
    /* 高通滤波器 */
    bool enable_highpass;           /* 启用高通滤波 */
    float highpass_freq_hz;         /* 高通截止频率 (Hz), 50-200, 默认80 */
    int highpass_order;             /* 滤波器阶数 (1-4), 默认2 */
    
    /* DC去除 */
    bool enable_dc_removal;         /* 启用DC去除 */
    float dc_removal_alpha;         /* DC去除系数 (0.99-0.9999), 默认0.995 */
    
    /* 预加重 */
    bool enable_preemphasis;        /* 启用预加重 */
    float preemphasis_coeff;        /* 预加重系数 (0.9-0.99), 默认0.97 */
} ecnr_preprocess_tuning_t;

/*============================================================================
 * VAD调音参数
 *===========================================================================*/
typedef struct {
    int mode;                       /* VAD模式 (0-3), 0=Quality, 3=Very Aggressive */
    float hangover_time_ms;         /* 挂起时间 (ms), 50-300, 默认150 */
    float speech_threshold;         /* 语音概率阈值 (0.3-0.8), 默认0.5 */
} ecnr_vad_tuning_t;

/*============================================================================
 * CNG舒适噪声调音参数
 *===========================================================================*/
typedef struct {
    float min_noise_level_db;       /* 最小噪声电平 (dBFS), -60到-30, 默认-50 */
    float max_noise_level_db;       /* 最大噪声电平 (dBFS), -30到-10, 默认-20 */
    float smoothing_time_ms;        /* 平滑时间 (ms), 20-200, 默认50 */
    bool enable_spectral_shaping;   /* 启用频谱塑形 */
} ecnr_cng_tuning_t;

/*============================================================================
 * 场景配置
 *===========================================================================*/
typedef enum {
    ECNR_SCENE_BT_PHONE = 0,        /* 蓝牙电话场景 */
    ECNR_SCENE_CARPLAY_PHONE,       /* CarPlay电话场景 */
    ECNR_SCENE_VOICE_RECOGNITION,   /* 语音识别场景 */
    ECNR_SCENE_CUSTOM               /* 自定义场景 */
} ecnr_scene_t;

/*============================================================================
 * 完整调音配置结构
 *===========================================================================*/
typedef struct {
    /* 版本信息 */
    char version[32];               /* 配置版本号 */
    char description[128];          /* 配置描述 */
    
    /* 场景类型 */
    ecnr_scene_t scene;             /* 预设场景 */
    
    /* 基础参数 */
    uint32_t sample_rate;           /* 采样率 */
    uint16_t frame_ms;              /* 帧长 (ms) */
    ecnr_mic_mode_t mic_mode;       /* MIC模式 */
    
    /* 模块使能开关 */
    bool enable_aec;                /* 启用AEC */
    bool enable_ns;                 /* 启用NS */
    bool enable_agc;                /* 启用AGC */
    bool enable_bf;                 /* 启用波束成形 (双MIC) */
    bool enable_preprocess;         /* 启用预处理 */
    bool enable_vad;                /* 启用VAD */
    bool enable_cng;                /* 启用CNG舒适噪声 */
    
    /* 各模块调音参数 */
    ecnr_aec_tuning_t aec;          /* AEC调音参数 */
    ecnr_ns_tuning_t ns;            /* NS调音参数 */
    ecnr_agc_tuning_t agc;          /* AGC调音参数 */
    ecnr_bf_tuning_t bf;            /* 波束成形调音参数 */
    ecnr_preprocess_tuning_t preprocess; /* 预处理参数 */
    ecnr_vad_tuning_t vad;          /* VAD调音参数 */
    ecnr_cng_tuning_t cng;          /* CNG调音参数 */
    
    /* 调试选项 */
    bool enable_debug_output;       /* 启用调试输出 */
    char debug_output_path[256];    /* 调试输出路径 */
} ecnr_tuning_config_t;

/*============================================================================
 * 默认调音参数
 *===========================================================================*/

/* AEC默认调音参数 */
#define ECNR_AEC_TUNING_DEFAULT {                   \
    .filter_step_size = 0.5f,                       \
    .filter_regularization = 1e-6f,                 \
    .filter_num_partitions = 8,                     \
    .delay_search_min_ms = 0,                       \
    .delay_search_max_ms = 200,                     \
    .delay_correlation_threshold = 0.5f,            \
    .delay_update_interval_frames = 50,             \
    .dtd_threshold = 0.85f,                         \
    .dtd_hangover_frames = 10,                      \
    .dtd_near_energy_min_db = -50.0f,               \
    .dtd_coherence_threshold = 0.6f,                \
    .res_suppression_min_db = -6.0f,                \
    .res_suppression_max_db = -40.0f,               \
    .res_echo_return_loss_db = 15.0f,               \
    .res_smoothing_factor = 0.9f,                   \
    .res_enable_comfort_noise = true,               \
    .res_comfort_noise_level_db = -60.0f            \
}

/* NS默认调音参数 */
#define ECNR_NS_TUNING_DEFAULT {                    \
    .noise_est_alpha_s = 0.95f,                     \
    .noise_est_alpha_d = 0.85f,                     \
    .noise_est_delta = 2.0f,                        \
    .noise_est_min_track_len = 96,                  \
    .speech_prob_threshold = 0.5f,                  \
    .speech_prob_alpha = 0.9f,                      \
    .gain_floor_db = -25.0f,                        \
    .gain_max_db = 0.0f,                            \
    .over_subtraction = 1.5f,                       \
    .spectral_floor = 0.03f,                        \
    .time_smoothing = 0.8f,                         \
    .freq_smoothing = 0.5f,                         \
    .enable_music_noise_reduction = true            \
}

/* 波束成形默认调音参数 */
#define ECNR_BF_TUNING_DEFAULT {                    \
    .mic_distance_mm = 60.0f,                       \
    .target_angle_deg = 0.0f,                       \
    .beam_width_deg = 60.0f,                        \
    .dsb_weight_main = 0.7f,                        \
    .dsb_weight_ref = 0.3f,                         \
    .adaptive_step_size = 0.1f,                     \
    .adaptive_constraint = 0.5f,                    \
    .adaptive_update_interval = 10,                 \
    .enable_postfilter = true,                      \
    .postfilter_alpha = 0.95f,                      \
    .postfilter_beta = 1.0f                         \
}

/* AGC默认调音参数 */
#define ECNR_AGC_TUNING_DEFAULT {                   \
    .target_level_dbfs = -3.0f,                     \
    .max_gain_db = 20.0f,                           \
    .min_gain_db = -10.0f,                          \
    .attack_time_ms = 5.0f,                         \
    .release_time_ms = 50.0f,                       \
    .hold_time_ms = 20.0f,                          \
    .compression_threshold_db = -20.0f,             \
    .compression_ratio = 2.0f,                      \
    .expansion_threshold_db = -60.0f,               \
    .expansion_ratio = 0.5f,                        \
    .limiter_threshold_dbfs = -1.0f,                \
    .limiter_attack_ms = 0.5f,                      \
    .limiter_release_ms = 50.0f                     \
}

/* 预处理默认调音参数 */
#define ECNR_PREPROCESS_TUNING_DEFAULT {            \
    .enable_highpass = true,                        \
    .highpass_freq_hz = 80.0f,                      \
    .highpass_order = 2,                            \
    .enable_dc_removal = true,                      \
    .dc_removal_alpha = 0.995f,                     \
    .enable_preemphasis = false,                    \
    .preemphasis_coeff = 0.97f                      \
}

/* VAD默认调音参数 */
#define ECNR_VAD_TUNING_DEFAULT {                   \
    .mode = 0,                                      \
    .hangover_time_ms = 150.0f,                     \
    .speech_threshold = 0.5f                        \
}

/* CNG默认调音参数 */
#define ECNR_CNG_TUNING_DEFAULT {                   \
    .min_noise_level_db = -50.0f,                   \
    .max_noise_level_db = -20.0f,                   \
    .smoothing_time_ms = 50.0f,                     \
    .enable_spectral_shaping = true                 \
}

/*============================================================================
 * 调音配置辅助函数
 *===========================================================================*/

/**
 * @brief 初始化默认调音配置
 */
void ecnr_tuning_config_init_default(ecnr_tuning_config_t *config);

/**
 * @brief 从XML文件加载调音配置
 * @param config    配置结构指针
 * @param filepath  配置文件路径
 * @return ECNR_OK 成功, 其他为错误码
 */
ecnr_error_t ecnr_tuning_load_xml(ecnr_tuning_config_t *config, const char *filepath);

/**
 * @brief 将调音配置保存到XML文件
 * @param config    配置结构指针
 * @param filepath  配置文件路径
 * @return ECNR_OK 成功, 其他为错误码
 */
ecnr_error_t ecnr_tuning_save_xml(const ecnr_tuning_config_t *config, const char *filepath);

/**
 * @brief 应用场景预设配置
 * @param config 配置结构指针
 * @param scene  场景类型
 */
void ecnr_tuning_apply_scene(ecnr_tuning_config_t *config, ecnr_scene_t scene);

/**
 * @brief 验证调音参数范围
 * @param config 配置结构指针
 * @return ECNR_OK 表示有效, 其他为错误码
 */
ecnr_error_t ecnr_tuning_validate(const ecnr_tuning_config_t *config);

/**
 * @brief 打印调音配置 (用于调试)
 */
void ecnr_tuning_print(const ecnr_tuning_config_t *config);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_TUNING_H */
