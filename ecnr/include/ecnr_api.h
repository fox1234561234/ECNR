/**
 * @file ecnr_api.h
 * @brief ECNR对外API定义
 * 
 * 车载回声消除与噪声抑制算法 - 公开接口
 * 
 * 使用流程:
 *   1. ecnr_create()    - 创建实例
 *   2. ecnr_process_*() - 处理音频帧
 *   3. ecnr_destroy()   - 销毁实例
 */

#ifndef ECNR_API_H
#define ECNR_API_H

#include "ecnr_types.h"
#include "ecnr_config.h"
#include "ecnr_tuning.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * API导出宏
 *===========================================================================*/
#if defined(_WIN32) || defined(__CYGWIN__)
    #ifdef ECNR_EXPORT
        #define ECNR_API __declspec(dllexport)
    #else
        #define ECNR_API __declspec(dllimport)
    #endif
#else
    #if __GNUC__ >= 4
        #define ECNR_API __attribute__((visibility("default")))
    #else
        #define ECNR_API
    #endif
#endif

/*============================================================================
 * 生命周期管理API
 *===========================================================================*/

/**
 * @brief 创建ECNR实例
 * 
 * @param config 配置参数指针
 * @return 成功返回ECNR句柄, 失败返回NULL
 * 
 * @note 使用完毕后必须调用ecnr_destroy()释放资源
 */
ECNR_API ecnr_handle_t ecnr_create(const ecnr_config_t *config);

/**
 * @brief 从调音配置创建ECNR实例
 * 
 * @param tuning_config 调音配置参数指针
 * @return 成功返回ECNR句柄, 失败返回NULL
 * 
 * @note 调音配置包含更多可调参数，适用于调音场景
 */
ECNR_API ecnr_handle_t ecnr_create_with_tuning(const ecnr_tuning_config_t *tuning_config);

/**
 * @brief 从配置文件创建ECNR实例
 * 
 * @param config_path 配置文件路径 (支持.xml和.ini格式)
 * @return 成功返回ECNR句柄, 失败返回NULL
 * 
 * @note 根据文件扩展名自动选择解析器
 */
ECNR_API ecnr_handle_t ecnr_create_from_file(const char *config_path);

/**
 * @brief 销毁ECNR实例
 * 
 * @param handle ECNR句柄
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_destroy(ecnr_handle_t handle);

/**
 * @brief 重置ECNR实例状态
 * 
 * @param handle ECNR句柄
 * @return ECNR_OK成功, 其他为错误码
 * 
 * @note 适用于通话切换场景,快速重置内部状态
 */
ECNR_API ecnr_error_t ecnr_reset(ecnr_handle_t handle);

/*============================================================================
 * 音频处理API
 *===========================================================================*/

/**
 * @brief 单MIC音频处理
 * 
 * @param handle    ECNR句柄
 * @param near_end  近端(麦克风)信号输入, 16位PCM
 * @param far_end   远端(参考)信号输入, 16位PCM, 可为NULL表示无回声消除
 * @param output    处理后的输出信号, 16位PCM
 * @param samples   每通道采样点数(必须等于配置的帧大小)
 * @return ECNR_OK成功, 其他为错误码
 * 
 * @note near_end和output可以指向相同的缓冲区(原地处理)
 */
ECNR_API ecnr_error_t ecnr_process_single_mic(
    ecnr_handle_t handle,
    const int16_t *near_end,
    const int16_t *far_end,
    int16_t *output,
    size_t samples
);

/**
 * @brief 双MIC音频处理
 * 
 * @param handle    ECNR句柄
 * @param mic0      主麦克风信号输入, 16位PCM
 * @param mic1      辅麦克风信号输入, 16位PCM
 * @param far_end   远端(参考)信号输入, 16位PCM, 可为NULL表示无回声消除
 * @param output    处理后的输出信号, 16位PCM
 * @param samples   每通道采样点数(必须等于配置的帧大小)
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_process_dual_mic(
    ecnr_handle_t handle,
    const int16_t *mic0,
    const int16_t *mic1,
    const int16_t *far_end,
    int16_t *output,
    size_t samples
);

/**
 * @brief 浮点格式单MIC音频处理
 * 
 * @param handle    ECNR句柄
 * @param near_end  近端信号输入, 浮点格式[-1.0, 1.0]
 * @param far_end   远端信号输入, 浮点格式[-1.0, 1.0], 可为NULL
 * @param output    处理后的输出信号, 浮点格式
 * @param samples   每通道采样点数
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_process_single_mic_float(
    ecnr_handle_t handle,
    const float *near_end,
    const float *far_end,
    float *output,
    size_t samples
);

/**
 * @brief 浮点格式双MIC音频处理
 * 
 * @param handle    ECNR句柄
 * @param mic0      主麦克风信号输入, 浮点格式[-1.0, 1.0]
 * @param mic1      辅麦克风信号输入, 浮点格式[-1.0, 1.0]
 * @param far_end   远端信号输入, 浮点格式[-1.0, 1.0], 可为NULL
 * @param output    处理后的输出信号, 浮点格式
 * @param samples   每通道采样点数
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_process_dual_mic_float(
    ecnr_handle_t handle,
    const float *mic0,
    const float *mic1,
    const float *far_end,
    float *output,
    size_t samples
);

/*============================================================================
 * 运行时控制API
 *===========================================================================*/

/**
 * @brief 设置噪声抑制等级
 * 
 * @param handle ECNR句柄
 * @param level  噪声抑制等级
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_ns_level(ecnr_handle_t handle, ecnr_ns_level_t level);

/**
 * @brief 启用/禁用AEC
 * 
 * @param handle ECNR句柄
 * @param enable true启用, false禁用
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_aec_enable(ecnr_handle_t handle, bool enable);

/**
 * @brief 设置AEC模式
 * 
 * @param handle ECNR句柄
 * @param mode   AEC模式
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_aec_mode(ecnr_handle_t handle, ecnr_aec_mode_t mode);

/**
 * @brief 设置波束成形目标角度 (双MIC模式)
 * 
 * @param handle    ECNR句柄
 * @param angle_deg 目标角度(度), 0为正前方
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_bf_angle(ecnr_handle_t handle, float angle_deg);

/**
 * @brief 启用/禁用AGC
 * 
 * @param handle ECNR句柄
 * @param enable true启用, false禁用
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_agc_enable(ecnr_handle_t handle, bool enable);

/**
 * @brief 设置AGC目标电平
 * 
 * @param handle    ECNR句柄
 * @param target_db 目标电平 (dBFS), 范围[-20, 0], 默认-3
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_agc_target_level(ecnr_handle_t handle, float target_db);

/**
 * @brief 设置AGC最大增益
 * 
 * @param handle      ECNR句柄
 * @param max_gain_db 最大增益 (dB), 范围[0, 40], 默认20
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_agc_max_gain(ecnr_handle_t handle, float max_gain_db);

/**
 * @brief 启用/禁用VAD
 * 
 * @param handle ECNR句柄
 * @param enable true启用, false禁用
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_vad_enable(ecnr_handle_t handle, bool enable);

/**
 * @brief 设置VAD模式
 * 
 * @param handle ECNR句柄
 * @param mode   VAD模式 (0-3, 0=Quality, 3=Very Aggressive)
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_vad_mode(ecnr_handle_t handle, int mode);

/**
 * @brief 获取当前VAD结果
 * 
 * @param handle ECNR句柄
 * @param is_speech 输出是否为语音
 * @param probability 输出语音概率 [0, 1]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_get_vad_result(ecnr_handle_t handle, bool *is_speech, float *probability);

/**
 * @brief 启用/禁用预处理
 * 
 * @param handle ECNR句柄
 * @param enable true启用, false禁用
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_preprocess_enable(ecnr_handle_t handle, bool enable);

/**
 * @brief 设置高通滤波器截止频率
 * 
 * @param handle  ECNR句柄
 * @param freq_hz 截止频率 (Hz), 范围[50, 200]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_highpass_freq(ecnr_handle_t handle, float freq_hz);

/**
 * @brief 启用/禁用CNG舒适噪声
 * 
 * @param handle ECNR句柄
 * @param enable true启用, false禁用
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_cng_enable(ecnr_handle_t handle, bool enable);

/**
 * @brief 设置CNG噪声电平
 * 
 * @param handle   ECNR句柄
 * @param level_db 噪声电平 (dBFS), 范围[-60, -20]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_cng_level(ecnr_handle_t handle, float level_db);

/**
 * @brief 手动设置回声延迟
 * 
 * @param handle    ECNR句柄
 * @param delay_ms  延迟时间(毫秒)
 * @return ECNR_OK成功, 其他为错误码
 * 
 * @note 当自动延迟估计效果不佳时可手动设置
 */
ECNR_API ecnr_error_t ecnr_set_delay(ecnr_handle_t handle, float delay_ms);

/*============================================================================
 * 调音参数实时调整API
 *===========================================================================*/

/**
 * @brief 设置AEC自适应滤波器步长
 * 
 * @param handle     ECNR句柄
 * @param step_size  步长 [0.01-1.0]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_aec_step_size(ecnr_handle_t handle, float step_size);

/**
 * @brief 设置双讲检测阈值
 * 
 * @param handle    ECNR句柄
 * @param threshold 阈值 [0.5-2.0]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_dtd_threshold(ecnr_handle_t handle, float threshold);

/**
 * @brief 设置残余回声抑制量
 * 
 * @param handle          ECNR句柄
 * @param suppression_db  最大抑制量 (dB), 负值, 如-40
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_res_suppression(ecnr_handle_t handle, float suppression_db);

/**
 * @brief 设置NS过减因子
 * 
 * @param handle           ECNR句柄
 * @param over_subtraction 过减因子 [1.0-4.0]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_ns_over_subtraction(ecnr_handle_t handle, float over_subtraction);

/**
 * @brief 设置NS谱下限
 * 
 * @param handle         ECNR句柄
 * @param spectral_floor 谱下限 [0.01-0.1]
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_ns_spectral_floor(ecnr_handle_t handle, float spectral_floor);

/**
 * @brief 设置NS增益下限
 * 
 * @param handle       ECNR句柄
 * @param gain_floor_db 增益下限 (dB), 负值, 如-25
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_set_ns_gain_floor(ecnr_handle_t handle, float gain_floor_db);

/**
 * @brief 批量更新调音参数
 * 
 * @param handle        ECNR句柄
 * @param tuning_config 新的调音配置
 * @return ECNR_OK成功, 其他为错误码
 * 
 * @note 部分参数更新可能需要重置内部状态
 */
ECNR_API ecnr_error_t ecnr_update_tuning(ecnr_handle_t handle, const ecnr_tuning_config_t *tuning_config);

/**
 * @brief 从配置文件重新加载调音参数
 * 
 * @param handle      ECNR句柄
 * @param config_path 配置文件路径
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_reload_config(ecnr_handle_t handle, const char *config_path);

/**
 * @brief 保存当前调音参数到文件
 * 
 * @param handle      ECNR句柄
 * @param config_path 配置文件路径
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_save_config(ecnr_handle_t handle, const char *config_path);

/*============================================================================
 * 状态查询API
 *===========================================================================*/

/**
 * @brief 获取处理统计信息
 * 
 * @param handle ECNR句柄
 * @param stats  输出统计信息结构
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_get_stats(ecnr_handle_t handle, ecnr_stats_t *stats);

/**
 * @brief 获取当前配置
 * 
 * @param handle ECNR句柄
 * @param config 输出配置结构
 * @return ECNR_OK成功, 其他为错误码
 */
ECNR_API ecnr_error_t ecnr_get_config(ecnr_handle_t handle, ecnr_config_t *config);

/**
 * @brief 获取当前处理状态
 * 
 * @param handle ECNR句柄
 * @return 当前状态
 */
ECNR_API ecnr_state_t ecnr_get_state(ecnr_handle_t handle);

/**
 * @brief 获取帧大小(采样点数)
 * 
 * @param handle ECNR句柄
 * @return 帧大小, 0表示错误
 */
ECNR_API size_t ecnr_get_frame_size(ecnr_handle_t handle);

/*============================================================================
 * 版本信息API
 *===========================================================================*/

/**
 * @brief 获取版本字符串
 * 
 * @return 版本字符串 (如 "1.0.0")
 */
ECNR_API const char* ecnr_get_version_string(void);

/**
 * @brief 获取版本号
 * 
 * @param major 主版本号指针, 可为NULL
 * @param minor 次版本号指针, 可为NULL
 * @param patch 补丁版本号指针, 可为NULL
 */
ECNR_API void ecnr_get_version(int *major, int *minor, int *patch);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_API_H */
