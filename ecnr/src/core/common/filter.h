/**
 * @file filter.h
 * @brief 数字滤波器接口定义
 * 
 * 提供高通/低通滤波器、窗函数等功能
 */

#ifndef ECNR_FILTER_H
#define ECNR_FILTER_H

#include "../platform/platform.h"
#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * IIR滤波器 (用于高通/低通滤波)
 *===========================================================================*/
typedef struct {
    float b[3];         /* 前向系数 */
    float a[3];         /* 反馈系数 */
    float x[2];         /* 输入历史 */
    float y[2];         /* 输出历史 */
} ecnr_biquad_t;

/**
 * @brief 初始化高通滤波器 (Butterworth 2阶)
 * @param filter    滤波器结构指针
 * @param cutoff_hz 截止频率 (Hz)
 * @param sample_rate 采样率 (Hz)
 */
void ecnr_biquad_highpass_init(ecnr_biquad_t *filter, 
                                float cutoff_hz, 
                                float sample_rate);

/**
 * @brief 初始化低通滤波器 (Butterworth 2阶)
 * @param filter    滤波器结构指针
 * @param cutoff_hz 截止频率 (Hz)
 * @param sample_rate 采样率 (Hz)
 */
void ecnr_biquad_lowpass_init(ecnr_biquad_t *filter,
                               float cutoff_hz,
                               float sample_rate);

/**
 * @brief 重置滤波器状态
 */
void ecnr_biquad_reset(ecnr_biquad_t *filter);

/**
 * @brief 处理单个采样点
 * @param filter 滤波器结构指针
 * @param input  输入采样点
 * @return 输出采样点
 */
float ecnr_biquad_process_sample(ecnr_biquad_t *filter, float input);

/**
 * @brief 处理一帧数据
 * @param filter  滤波器结构指针
 * @param input   输入数据
 * @param output  输出数据
 * @param samples 采样点数
 */
void ecnr_biquad_process(ecnr_biquad_t *filter,
                          const float *input,
                          float *output,
                          size_t samples);

/*============================================================================
 * DC去除滤波器
 *===========================================================================*/
typedef struct {
    float prev_input;
    float prev_output;
    float alpha;        /* 滤波系数 */
} ecnr_dc_remover_t;

/**
 * @brief 初始化DC去除滤波器
 * @param filter DC去除器结构指针
 * @param alpha  滤波系数 (通常0.95-0.99)
 */
void ecnr_dc_remover_init(ecnr_dc_remover_t *filter, float alpha);

/**
 * @brief 重置DC去除滤波器
 */
void ecnr_dc_remover_reset(ecnr_dc_remover_t *filter);

/**
 * @brief 处理一帧数据
 */
void ecnr_dc_remover_process(ecnr_dc_remover_t *filter,
                              const float *input,
                              float *output,
                              size_t samples);

/*============================================================================
 * 窗函数
 *===========================================================================*/
typedef enum {
    ECNR_WINDOW_RECTANGULAR,
    ECNR_WINDOW_HANN,
    ECNR_WINDOW_HAMMING,
    ECNR_WINDOW_BLACKMAN,
    ECNR_WINDOW_SQRT_HANN      /* 用于STFT overlap-add */
} ecnr_window_type_t;

/**
 * @brief 生成窗函数
 * @param window 输出窗函数数组
 * @param length 窗长度
 * @param type   窗类型
 */
void ecnr_window_generate(float *window, int length, ecnr_window_type_t type);

/**
 * @brief 应用窗函数
 * @param input   输入数据
 * @param output  输出数据
 * @param window  窗函数数组
 * @param length  长度
 */
void ecnr_window_apply(const float *input, 
                        float *output, 
                        const float *window, 
                        int length);

/*============================================================================
 * STFT处理帮助函数
 *===========================================================================*/
typedef struct {
    int fft_size;           /* FFT长度 */
    int hop_size;           /* 跳跃长度 */
    float *analysis_window; /* 分析窗 */
    float *synthesis_window;/* 合成窗 */
    float *overlap_buffer;  /* 重叠缓冲区 */
} ecnr_stft_helper_t;

/**
 * @brief 创建STFT辅助结构
 * @param fft_size FFT长度
 * @param hop_size 跳跃长度
 * @return STFT辅助结构指针
 */
ecnr_stft_helper_t* ecnr_stft_helper_create(int fft_size, int hop_size);

/**
 * @brief 销毁STFT辅助结构
 */
void ecnr_stft_helper_destroy(ecnr_stft_helper_t *stft);

/**
 * @brief 分析帧 (加窗)
 */
void ecnr_stft_analysis(ecnr_stft_helper_t *stft, 
                         const float *input, 
                         float *windowed);

/**
 * @brief 合成帧 (加窗 + overlap-add)
 */
void ecnr_stft_synthesis(ecnr_stft_helper_t *stft,
                          const float *input,
                          float *output);

/*============================================================================
 * 能量/电平计算
 *===========================================================================*/

/**
 * @brief 计算帧能量
 */
float ecnr_calc_frame_energy(const float *data, size_t samples);

/**
 * @brief 计算RMS电平
 */
float ecnr_calc_rms(const float *data, size_t samples);

/**
 * @brief 计算dB值
 */
float ecnr_linear_to_db(float linear);

/**
 * @brief dB转线性
 */
float ecnr_db_to_linear(float db);

/*============================================================================
 * 数据格式转换
 *===========================================================================*/

/**
 * @brief int16转float (归一化到[-1.0, 1.0])
 */
void ecnr_convert_s16_to_float(const int16_t *input, 
                                float *output, 
                                size_t samples);

/**
 * @brief float转int16 (带限幅)
 */
void ecnr_convert_float_to_s16(const float *input,
                                int16_t *output,
                                size_t samples);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_FILTER_H */
