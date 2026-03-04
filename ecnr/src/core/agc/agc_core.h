/**
 * @file agc_core.h
 * @brief AGC (Automatic Gain Control) 核心模块接口定义
 * 
 * 自动增益控制模块，包含:
 * - 电平检测 (RMS/Peak)
 * - 增益计算与平滑
 * - 动态压缩器
 * - 限幅器
 */

#ifndef ECNR_AGC_CORE_H
#define ECNR_AGC_CORE_H

#include "../../include/ecnr_types.h"
#include "../../include/ecnr_tuning.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 常量定义
 *===========================================================================*/

/* 默认参数 */
#define AGC_DEFAULT_TARGET_LEVEL_DBFS   (-3.0f)
#define AGC_DEFAULT_MAX_GAIN_DB         (20.0f)
#define AGC_DEFAULT_MIN_GAIN_DB         (-10.0f)
#define AGC_DEFAULT_ATTACK_MS           (5.0f)
#define AGC_DEFAULT_RELEASE_MS          (50.0f)
#define AGC_DEFAULT_HOLD_MS             (20.0f)

/* 压缩器默认参数 */
#define AGC_DEFAULT_COMP_THRESHOLD_DB   (-20.0f)
#define AGC_DEFAULT_COMP_RATIO          (2.0f)
#define AGC_DEFAULT_EXP_THRESHOLD_DB    (-60.0f)
#define AGC_DEFAULT_EXP_RATIO           (0.5f)

/* 限幅器默认参数 */
#define AGC_DEFAULT_LIMITER_THRESHOLD   (-1.0f)
#define AGC_DEFAULT_LIMITER_ATTACK_MS   (0.5f)
#define AGC_DEFAULT_LIMITER_RELEASE_MS  (50.0f)

/* 范围限制 */
#define AGC_MIN_TARGET_LEVEL_DBFS       (-20.0f)
#define AGC_MAX_TARGET_LEVEL_DBFS       (0.0f)
#define AGC_MIN_GAIN_DB                 (-40.0f)
#define AGC_MAX_GAIN_DB                 (40.0f)

/*============================================================================
 * 数据结构
 *===========================================================================*/

/**
 * @brief AGC电平检测模式
 */
typedef enum {
    AGC_LEVEL_MODE_RMS = 0,     /* RMS电平检测 */
    AGC_LEVEL_MODE_PEAK,        /* 峰值电平检测 */
    AGC_LEVEL_MODE_HYBRID       /* 混合模式 (RMS + Peak) */
} agc_level_mode_t;

/**
 * @brief AGC配置结构
 */
typedef struct {
    /* 基础参数 */
    float target_level_dbfs;        /* 目标电平 (dBFS), -20到0, 默认-3 */
    float max_gain_db;              /* 最大增益 (dB), 0-40, 默认20 */
    float min_gain_db;              /* 最小增益 (dB), -40到0, 默认-10 */
    agc_level_mode_t level_mode;    /* 电平检测模式 */
    
    /* 动态响应参数 */
    float attack_time_ms;           /* 启动时间 (ms), 1-50, 默认5 */
    float release_time_ms;          /* 释放时间 (ms), 10-500, 默认50 */
    float hold_time_ms;             /* 保持时间 (ms), 0-200, 默认20 */
    
    /* 压缩器参数 */
    bool enable_compressor;         /* 启用压缩器 */
    float compression_threshold_db; /* 压缩门限 (dBFS), -40到0, 默认-20 */
    float compression_ratio;        /* 压缩比 (1.0-10.0), 默认2.0 */
    
    /* 扩展器参数 */
    bool enable_expander;           /* 启用扩展器 */
    float expansion_threshold_db;   /* 扩展门限 (dBFS), -80到-40, 默认-60 */
    float expansion_ratio;          /* 扩展比 (0.1-1.0), 默认0.5 */
    
    /* 限幅器参数 */
    bool enable_limiter;            /* 启用限幅器 */
    float limiter_threshold_dbfs;   /* 限幅门限 (dBFS), -6到0, 默认-1 */
    float limiter_attack_ms;        /* 限幅启动时间 (ms), 0.1-5, 默认0.5 */
    float limiter_release_ms;       /* 限幅释放时间 (ms), 10-100, 默认50 */
    
    /* VAD联动 */
    bool enable_vad_gate;           /* 启用VAD门控，静音不增益 */
    float vad_threshold;            /* VAD阈值 (0-1), 默认0.5 */
} agc_config_t;

/**
 * @brief AGC状态信息
 */
typedef struct {
    float input_level_db;           /* 输入电平 (dB) */
    float output_level_db;          /* 输出电平 (dB) */
    float current_gain_db;          /* 当前增益 (dB) */
    float compression_amount_db;    /* 压缩量 (dB) */
    float limiter_reduction_db;     /* 限幅衰减量 (dB) */
    bool is_compressing;            /* 是否正在压缩 */
    bool is_limiting;               /* 是否正在限幅 */
    bool is_expanding;              /* 是否正在扩展 */
} agc_state_info_t;

/* AGC句柄类型 */
typedef struct agc_core agc_core_t;

/*============================================================================
 * 生命周期管理
 *===========================================================================*/

/**
 * @brief 创建AGC实例
 * 
 * @param sample_rate 采样率 (Hz)
 * @param frame_size  帧大小 (采样点数)
 * @param config      配置参数，NULL使用默认配置
 * @return AGC句柄，失败返回NULL
 */
agc_core_t* agc_core_create(int sample_rate, int frame_size, const agc_config_t *config);

/**
 * @brief 从调音参数创建AGC实例
 */
agc_core_t* agc_core_create_from_tuning(int sample_rate, int frame_size, 
                                         const ecnr_agc_tuning_t *tuning);

/**
 * @brief 销毁AGC实例
 */
void agc_core_destroy(agc_core_t *agc);

/**
 * @brief 重置AGC状态
 */
void agc_core_reset(agc_core_t *agc);

/*============================================================================
 * 处理接口
 *===========================================================================*/

/**
 * @brief 处理一帧数据
 * 
 * @param agc     AGC句柄
 * @param input   输入信号 (浮点, 范围[-1,1])
 * @param output  输出信号
 * @param samples 采样点数
 */
void agc_core_process(agc_core_t *agc, const float *input, float *output, int samples);

/**
 * @brief 处理一帧数据 (带VAD输入)
 * 
 * @param agc         AGC句柄
 * @param input       输入信号
 * @param output      输出信号
 * @param samples     采样点数
 * @param vad_prob    VAD概率 (0-1)
 */
void agc_core_process_with_vad(agc_core_t *agc, const float *input, float *output, 
                                int samples, float vad_prob);

/*============================================================================
 * 参数设置接口
 *===========================================================================*/

/**
 * @brief 设置目标电平
 * @param target_db 目标电平 (dBFS)
 */
void agc_core_set_target_level(agc_core_t *agc, float target_db);

/**
 * @brief 设置最大增益
 */
void agc_core_set_max_gain(agc_core_t *agc, float max_gain_db);

/**
 * @brief 设置最小增益
 */
void agc_core_set_min_gain(agc_core_t *agc, float min_gain_db);

/**
 * @brief 设置Attack时间
 */
void agc_core_set_attack_time(agc_core_t *agc, float attack_ms);

/**
 * @brief 设置Release时间
 */
void agc_core_set_release_time(agc_core_t *agc, float release_ms);

/**
 * @brief 设置压缩器参数
 */
void agc_core_set_compressor(agc_core_t *agc, float threshold_db, float ratio);

/**
 * @brief 设置限幅器参数
 */
void agc_core_set_limiter(agc_core_t *agc, float threshold_db);

/**
 * @brief 启用/禁用压缩器
 */
void agc_core_enable_compressor(agc_core_t *agc, bool enable);

/**
 * @brief 启用/禁用限幅器
 */
void agc_core_enable_limiter(agc_core_t *agc, bool enable);

/**
 * @brief 更新完整配置
 */
void agc_core_update_config(agc_core_t *agc, const agc_config_t *config);

/*============================================================================
 * 状态查询接口
 *===========================================================================*/

/**
 * @brief 获取当前增益值 (dB)
 */
float agc_core_get_gain(const agc_core_t *agc);

/**
 * @brief 获取输入电平 (dB)
 */
float agc_core_get_input_level(const agc_core_t *agc);

/**
 * @brief 获取输出电平 (dB)
 */
float agc_core_get_output_level(const agc_core_t *agc);

/**
 * @brief 获取详细状态信息
 */
void agc_core_get_state(const agc_core_t *agc, agc_state_info_t *state);

/**
 * @brief 检查是否正在限幅
 */
bool agc_core_is_limiting(const agc_core_t *agc);

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief 初始化默认AGC配置
 */
void agc_config_init_default(agc_config_t *config);

/**
 * @brief 从调音参数转换为AGC配置
 */
void agc_config_from_tuning(agc_config_t *config, const ecnr_agc_tuning_t *tuning);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_AGC_CORE_H */
