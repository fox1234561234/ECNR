/**
 * @file fft_wrapper.h
 * @brief FFT封装层接口定义
 * 
 * 提供统一的FFT接口，底层可使用KissFFT或其他FFT库
 */

#ifndef ECNR_FFT_WRAPPER_H
#define ECNR_FFT_WRAPPER_H

#include "../platform/platform.h"
#include "../../include/ecnr_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * FFT配置
 *===========================================================================*/
typedef enum {
    ECNR_FFT_128  = 128,
    ECNR_FFT_256  = 256,
    ECNR_FFT_512  = 512,
    ECNR_FFT_1024 = 1024,
    ECNR_FFT_2048 = 2048
} ecnr_fft_size_t;

/*============================================================================
 * FFT句柄
 *===========================================================================*/
typedef struct ecnr_fft_state ecnr_fft_state_t;

/*============================================================================
 * FFT接口函数
 *===========================================================================*/

/**
 * @brief 创建FFT状态
 * @param fft_size FFT长度 (必须是2的幂)
 * @return FFT状态指针, 失败返回NULL
 */
ecnr_fft_state_t* ecnr_fft_create(int fft_size);

/**
 * @brief 销毁FFT状态
 * @param state FFT状态指针
 */
void ecnr_fft_destroy(ecnr_fft_state_t *state);

/**
 * @brief 实数FFT正变换 (时域->频域)
 * @param state     FFT状态
 * @param time_in   时域输入 (fft_size个实数)
 * @param freq_out  频域输出 (fft_size/2+1个复数)
 */
void ecnr_fft_forward(ecnr_fft_state_t *state, 
                      const float *time_in, 
                      ecnr_complex_t *freq_out);

/**
 * @brief 实数FFT逆变换 (频域->时域)
 * @param state     FFT状态
 * @param freq_in   频域输入 (fft_size/2+1个复数)
 * @param time_out  时域输出 (fft_size个实数)
 */
void ecnr_fft_inverse(ecnr_fft_state_t *state,
                      const ecnr_complex_t *freq_in,
                      float *time_out);

/**
 * @brief 复数FFT正变换
 * @param state     FFT状态
 * @param in        输入 (fft_size个复数)
 * @param out       输出 (fft_size个复数)
 */
void ecnr_fft_forward_complex(ecnr_fft_state_t *state,
                              const ecnr_complex_t *in,
                              ecnr_complex_t *out);

/**
 * @brief 复数FFT逆变换
 * @param state     FFT状态
 * @param in        输入 (fft_size个复数)
 * @param out       输出 (fft_size个复数)
 */
void ecnr_fft_inverse_complex(ecnr_fft_state_t *state,
                              const ecnr_complex_t *in,
                              ecnr_complex_t *out);

/**
 * @brief 获取FFT长度
 */
int ecnr_fft_get_size(ecnr_fft_state_t *state);

/**
 * @brief 获取频域bins数量 (FFT_SIZE/2+1)
 */
int ecnr_fft_get_num_bins(ecnr_fft_state_t *state);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_FFT_WRAPPER_H */
