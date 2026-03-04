/**
 * @file fft_wrapper.c
 * @brief FFT封装层实现
 * 
 * 基于Radix-2 Cooley-Tukey FFT算法的实现
 */

#include "fft_wrapper.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/*============================================================================
 * FFT状态结构
 *===========================================================================*/
struct ecnr_fft_state {
    int fft_size;           /* FFT长度 */
    int num_bins;           /* 频域bins数 */
    
    /* 旋转因子表 (twiddle factors) */
    ecnr_complex_t *twiddles;
    
    /* 位逆序查找表 */
    int *bit_reverse;
    
    /* 临时缓冲区 */
    ecnr_complex_t *temp_buffer;
    float *window;          /* 窗函数 (可选) */
};

/*============================================================================
 * 内部函数声明
 *===========================================================================*/
static void compute_twiddle_factors(ecnr_fft_state_t *state);
static void compute_bit_reverse_table(ecnr_fft_state_t *state);
static void fft_radix2(ecnr_complex_t *data, int n, 
                       const ecnr_complex_t *twiddles, 
                       const int *bit_reverse,
                       int inverse);

/*============================================================================
 * 位逆序函数
 *===========================================================================*/
static int bit_reverse_index(int x, int num_bits) {
    int result = 0;
    for (int i = 0; i < num_bits; i++) {
        if (x & (1 << i)) {
            result |= 1 << (num_bits - 1 - i);
        }
    }
    return result;
}

/*============================================================================
 * 计算旋转因子
 *===========================================================================*/
static void compute_twiddle_factors(ecnr_fft_state_t *state) {
    int n = state->fft_size;
    for (int i = 0; i < n / 2; i++) {
        float angle = -2.0f * M_PI * (float)i / (float)n;
        state->twiddles[i].re = cosf(angle);
        state->twiddles[i].im = sinf(angle);
    }
}

/*============================================================================
 * 计算位逆序表
 *===========================================================================*/
static void compute_bit_reverse_table(ecnr_fft_state_t *state) {
    int n = state->fft_size;
    int num_bits = 0;
    int temp = n;
    while (temp > 1) {
        temp >>= 1;
        num_bits++;
    }
    
    for (int i = 0; i < n; i++) {
        state->bit_reverse[i] = bit_reverse_index(i, num_bits);
    }
}

/*============================================================================
 * Radix-2 FFT核心算法
 *===========================================================================*/
static void fft_radix2(ecnr_complex_t *data, int n,
                       const ecnr_complex_t *twiddles,
                       const int *bit_reverse,
                       int inverse) {
    /* 位逆序重排 */
    for (int i = 0; i < n; i++) {
        int j = bit_reverse[i];
        if (i < j) {
            ecnr_complex_t temp = data[i];
            data[i] = data[j];
            data[j] = temp;
        }
    }
    
    /* Cooley-Tukey蝶形运算 */
    for (int stage = 1; stage < n; stage *= 2) {
        int stride = n / (2 * stage);
        
        for (int group = 0; group < n; group += 2 * stage) {
            for (int pair = 0; pair < stage; pair++) {
                int idx1 = group + pair;
                int idx2 = idx1 + stage;
                
                /* 获取旋转因子 */
                ecnr_complex_t w = twiddles[pair * stride];
                if (inverse) {
                    w.im = -w.im;  /* 共轭 */
                }
                
                /* 蝶形运算 */
                ecnr_complex_t t;
                t.re = w.re * data[idx2].re - w.im * data[idx2].im;
                t.im = w.re * data[idx2].im + w.im * data[idx2].re;
                
                data[idx2].re = data[idx1].re - t.re;
                data[idx2].im = data[idx1].im - t.im;
                data[idx1].re = data[idx1].re + t.re;
                data[idx1].im = data[idx1].im + t.im;
            }
        }
    }
    
    /* 逆变换时进行归一化 */
    if (inverse) {
        float scale = 1.0f / (float)n;
        for (int i = 0; i < n; i++) {
            data[i].re *= scale;
            data[i].im *= scale;
        }
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

ecnr_fft_state_t* ecnr_fft_create(int fft_size) {
    /* 检查是否为2的幂 */
    if (fft_size <= 0 || (fft_size & (fft_size - 1)) != 0) {
        return NULL;
    }
    
    ecnr_fft_state_t *state = (ecnr_fft_state_t*)ecnr_calloc(1, sizeof(ecnr_fft_state_t));
    if (state == NULL) {
        return NULL;
    }
    
    state->fft_size = fft_size;
    state->num_bins = fft_size / 2 + 1;
    
    /* 分配旋转因子表 */
    state->twiddles = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * (fft_size / 2), ECNR_ALIGN_SIZE);
    if (state->twiddles == NULL) {
        goto error;
    }
    
    /* 分配位逆序表 */
    state->bit_reverse = (int*)ecnr_malloc(sizeof(int) * fft_size);
    if (state->bit_reverse == NULL) {
        goto error;
    }
    
    /* 分配临时缓冲区 */
    state->temp_buffer = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * fft_size, ECNR_ALIGN_SIZE);
    if (state->temp_buffer == NULL) {
        goto error;
    }
    
    /* 初始化表 */
    compute_twiddle_factors(state);
    compute_bit_reverse_table(state);
    
    return state;
    
error:
    ecnr_fft_destroy(state);
    return NULL;
}

void ecnr_fft_destroy(ecnr_fft_state_t *state) {
    if (state == NULL) {
        return;
    }
    
    if (state->twiddles) {
        ecnr_aligned_free(state->twiddles);
    }
    if (state->bit_reverse) {
        ecnr_free(state->bit_reverse);
    }
    if (state->temp_buffer) {
        ecnr_aligned_free(state->temp_buffer);
    }
    if (state->window) {
        ecnr_aligned_free(state->window);
    }
    
    ecnr_free(state);
}

void ecnr_fft_forward(ecnr_fft_state_t *state,
                      const float *time_in,
                      ecnr_complex_t *freq_out) {
    if (state == NULL || time_in == NULL || freq_out == NULL) {
        return;
    }
    
    int n = state->fft_size;
    ecnr_complex_t *buffer = state->temp_buffer;
    
    /* 实数输入转复数 */
    for (int i = 0; i < n; i++) {
        buffer[i].re = time_in[i];
        buffer[i].im = 0.0f;
    }
    
    /* 执行FFT */
    fft_radix2(buffer, n, state->twiddles, state->bit_reverse, 0);
    
    /* 复制到输出 (只需要前N/2+1个bins) */
    for (int i = 0; i < state->num_bins; i++) {
        freq_out[i] = buffer[i];
    }
}

void ecnr_fft_inverse(ecnr_fft_state_t *state,
                      const ecnr_complex_t *freq_in,
                      float *time_out) {
    if (state == NULL || freq_in == NULL || time_out == NULL) {
        return;
    }
    
    int n = state->fft_size;
    ecnr_complex_t *buffer = state->temp_buffer;
    
    /* 复制频域数据，利用共轭对称性填充完整频谱 */
    for (int i = 0; i < state->num_bins; i++) {
        buffer[i] = freq_in[i];
    }
    
    /* 共轭对称填充 */
    for (int i = state->num_bins; i < n; i++) {
        int mirror = n - i;
        buffer[i].re = freq_in[mirror].re;
        buffer[i].im = -freq_in[mirror].im;
    }
    
    /* 执行IFFT */
    fft_radix2(buffer, n, state->twiddles, state->bit_reverse, 1);
    
    /* 提取实部 */
    for (int i = 0; i < n; i++) {
        time_out[i] = buffer[i].re;
    }
}

void ecnr_fft_forward_complex(ecnr_fft_state_t *state,
                              const ecnr_complex_t *in,
                              ecnr_complex_t *out) {
    if (state == NULL || in == NULL || out == NULL) {
        return;
    }
    
    int n = state->fft_size;
    
    /* 复制到临时缓冲区 */
    memcpy(state->temp_buffer, in, sizeof(ecnr_complex_t) * n);
    
    /* 执行FFT */
    fft_radix2(state->temp_buffer, n, state->twiddles, state->bit_reverse, 0);
    
    /* 复制到输出 */
    memcpy(out, state->temp_buffer, sizeof(ecnr_complex_t) * n);
}

void ecnr_fft_inverse_complex(ecnr_fft_state_t *state,
                              const ecnr_complex_t *in,
                              ecnr_complex_t *out) {
    if (state == NULL || in == NULL || out == NULL) {
        return;
    }
    
    int n = state->fft_size;
    
    /* 复制到临时缓冲区 */
    memcpy(state->temp_buffer, in, sizeof(ecnr_complex_t) * n);
    
    /* 执行IFFT */
    fft_radix2(state->temp_buffer, n, state->twiddles, state->bit_reverse, 1);
    
    /* 复制到输出 */
    memcpy(out, state->temp_buffer, sizeof(ecnr_complex_t) * n);
}

int ecnr_fft_get_size(ecnr_fft_state_t *state) {
    return state ? state->fft_size : 0;
}

int ecnr_fft_get_num_bins(ecnr_fft_state_t *state) {
    return state ? state->num_bins : 0;
}
