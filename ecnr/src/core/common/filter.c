/**
 * @file filter.c
 * @brief 数字滤波器实现
 */

#include "filter.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

/*============================================================================
 * Biquad滤波器实现
 *===========================================================================*/

void ecnr_biquad_highpass_init(ecnr_biquad_t *filter,
                                float cutoff_hz,
                                float sample_rate) {
    if (filter == NULL || cutoff_hz <= 0 || sample_rate <= 0) {
        return;
    }
    
    /* Butterworth 2阶高通滤波器系数计算 */
    float omega = 2.0f * M_PI * cutoff_hz / sample_rate;
    float sin_omega = sinf(omega);
    float cos_omega = cosf(omega);
    float alpha = sin_omega / (2.0f * 0.7071f);  /* Q = 0.7071 (Butterworth) */
    
    float norm = 1.0f / (1.0f + alpha);
    
    filter->b[0] = ((1.0f + cos_omega) / 2.0f) * norm;
    filter->b[1] = (-(1.0f + cos_omega)) * norm;
    filter->b[2] = ((1.0f + cos_omega) / 2.0f) * norm;
    filter->a[0] = 1.0f;
    filter->a[1] = (-2.0f * cos_omega) * norm;
    filter->a[2] = (1.0f - alpha) * norm;
    
    filter->x[0] = filter->x[1] = 0.0f;
    filter->y[0] = filter->y[1] = 0.0f;
}

void ecnr_biquad_lowpass_init(ecnr_biquad_t *filter,
                               float cutoff_hz,
                               float sample_rate) {
    if (filter == NULL || cutoff_hz <= 0 || sample_rate <= 0) {
        return;
    }
    
    /* Butterworth 2阶低通滤波器系数计算 */
    float omega = 2.0f * M_PI * cutoff_hz / sample_rate;
    float sin_omega = sinf(omega);
    float cos_omega = cosf(omega);
    float alpha = sin_omega / (2.0f * 0.7071f);
    
    float norm = 1.0f / (1.0f + alpha);
    
    filter->b[0] = ((1.0f - cos_omega) / 2.0f) * norm;
    filter->b[1] = (1.0f - cos_omega) * norm;
    filter->b[2] = ((1.0f - cos_omega) / 2.0f) * norm;
    filter->a[0] = 1.0f;
    filter->a[1] = (-2.0f * cos_omega) * norm;
    filter->a[2] = (1.0f - alpha) * norm;
    
    filter->x[0] = filter->x[1] = 0.0f;
    filter->y[0] = filter->y[1] = 0.0f;
}

void ecnr_biquad_reset(ecnr_biquad_t *filter) {
    if (filter == NULL) return;
    filter->x[0] = filter->x[1] = 0.0f;
    filter->y[0] = filter->y[1] = 0.0f;
}

float ecnr_biquad_process_sample(ecnr_biquad_t *filter, float input) {
    if (filter == NULL) return input;
    
    /* Direct Form I 实现 */
    float output = filter->b[0] * input 
                 + filter->b[1] * filter->x[0] 
                 + filter->b[2] * filter->x[1]
                 - filter->a[1] * filter->y[0] 
                 - filter->a[2] * filter->y[1];
    
    /* 更新历史 */
    filter->x[1] = filter->x[0];
    filter->x[0] = input;
    filter->y[1] = filter->y[0];
    filter->y[0] = output;
    
    return output;
}

void ecnr_biquad_process(ecnr_biquad_t *filter,
                          const float *input,
                          float *output,
                          size_t samples) {
    if (filter == NULL || input == NULL || output == NULL) return;
    
    for (size_t i = 0; i < samples; i++) {
        output[i] = ecnr_biquad_process_sample(filter, input[i]);
    }
}

/*============================================================================
 * DC去除滤波器实现
 *===========================================================================*/

void ecnr_dc_remover_init(ecnr_dc_remover_t *filter, float alpha) {
    if (filter == NULL) return;
    filter->prev_input = 0.0f;
    filter->prev_output = 0.0f;
    filter->alpha = alpha;
}

void ecnr_dc_remover_reset(ecnr_dc_remover_t *filter) {
    if (filter == NULL) return;
    filter->prev_input = 0.0f;
    filter->prev_output = 0.0f;
}

void ecnr_dc_remover_process(ecnr_dc_remover_t *filter,
                              const float *input,
                              float *output,
                              size_t samples) {
    if (filter == NULL || input == NULL || output == NULL) return;
    
    /* y[n] = x[n] - x[n-1] + alpha * y[n-1] */
    for (size_t i = 0; i < samples; i++) {
        float x = input[i];
        float y = x - filter->prev_input + filter->alpha * filter->prev_output;
        output[i] = y;
        filter->prev_input = x;
        filter->prev_output = y;
    }
}

/*============================================================================
 * 窗函数实现
 *===========================================================================*/

void ecnr_window_generate(float *window, int length, ecnr_window_type_t type) {
    if (window == NULL || length <= 0) return;
    
    switch (type) {
        case ECNR_WINDOW_RECTANGULAR:
            for (int i = 0; i < length; i++) {
                window[i] = 1.0f;
            }
            break;
            
        case ECNR_WINDOW_HANN:
            for (int i = 0; i < length; i++) {
                window[i] = 0.5f * (1.0f - cosf(2.0f * M_PI * i / (length - 1)));
            }
            break;
            
        case ECNR_WINDOW_HAMMING:
            for (int i = 0; i < length; i++) {
                window[i] = 0.54f - 0.46f * cosf(2.0f * M_PI * i / (length - 1));
            }
            break;
            
        case ECNR_WINDOW_BLACKMAN:
            for (int i = 0; i < length; i++) {
                float n = (float)i / (length - 1);
                window[i] = 0.42f - 0.5f * cosf(2.0f * M_PI * n) 
                          + 0.08f * cosf(4.0f * M_PI * n);
            }
            break;
            
        case ECNR_WINDOW_SQRT_HANN:
            for (int i = 0; i < length; i++) {
                window[i] = sqrtf(0.5f * (1.0f - cosf(2.0f * M_PI * i / (length - 1))));
            }
            break;
    }
}

void ecnr_window_apply(const float *input,
                        float *output,
                        const float *window,
                        int length) {
    if (input == NULL || output == NULL || window == NULL) return;
    
    for (int i = 0; i < length; i++) {
        output[i] = input[i] * window[i];
    }
}

/*============================================================================
 * STFT辅助实现
 *===========================================================================*/

ecnr_stft_helper_t* ecnr_stft_helper_create(int fft_size, int hop_size) {
    if (fft_size <= 0 || hop_size <= 0 || hop_size > fft_size) {
        return NULL;
    }
    
    ecnr_stft_helper_t *stft = (ecnr_stft_helper_t*)ecnr_calloc(1, sizeof(ecnr_stft_helper_t));
    if (stft == NULL) return NULL;
    
    stft->fft_size = fft_size;
    stft->hop_size = hop_size;
    
    /* 分配窗函数 */
    stft->analysis_window = (float*)ecnr_aligned_malloc(sizeof(float) * fft_size, ECNR_ALIGN_SIZE);
    stft->synthesis_window = (float*)ecnr_aligned_malloc(sizeof(float) * fft_size, ECNR_ALIGN_SIZE);
    stft->overlap_buffer = (float*)ecnr_aligned_malloc(sizeof(float) * fft_size, ECNR_ALIGN_SIZE);
    
    if (!stft->analysis_window || !stft->synthesis_window || !stft->overlap_buffer) {
        ecnr_stft_helper_destroy(stft);
        return NULL;
    }
    
    /* 使用sqrt-Hann窗实现完美重构 */
    ecnr_window_generate(stft->analysis_window, fft_size, ECNR_WINDOW_SQRT_HANN);
    ecnr_window_generate(stft->synthesis_window, fft_size, ECNR_WINDOW_SQRT_HANN);
    
    ecnr_memzero(stft->overlap_buffer, sizeof(float) * fft_size);
    
    return stft;
}

void ecnr_stft_helper_destroy(ecnr_stft_helper_t *stft) {
    if (stft == NULL) return;
    
    if (stft->analysis_window) ecnr_aligned_free(stft->analysis_window);
    if (stft->synthesis_window) ecnr_aligned_free(stft->synthesis_window);
    if (stft->overlap_buffer) ecnr_aligned_free(stft->overlap_buffer);
    
    ecnr_free(stft);
}

void ecnr_stft_analysis(ecnr_stft_helper_t *stft,
                         const float *input,
                         float *windowed) {
    if (stft == NULL || input == NULL || windowed == NULL) return;
    
    ecnr_window_apply(input, windowed, stft->analysis_window, stft->fft_size);
}

void ecnr_stft_synthesis(ecnr_stft_helper_t *stft,
                          const float *input,
                          float *output) {
    if (stft == NULL || input == NULL || output == NULL) return;
    
    int fft_size = stft->fft_size;
    int hop_size = stft->hop_size;
    
    /* 应用合成窗 */
    for (int i = 0; i < fft_size; i++) {
        stft->overlap_buffer[i] += input[i] * stft->synthesis_window[i];
    }
    
    /* 输出前hop_size个样本 */
    memcpy(output, stft->overlap_buffer, sizeof(float) * hop_size);
    
    /* 移位重叠缓冲区 */
    memmove(stft->overlap_buffer, 
            stft->overlap_buffer + hop_size, 
            sizeof(float) * (fft_size - hop_size));
    ecnr_memzero(stft->overlap_buffer + (fft_size - hop_size), 
                 sizeof(float) * hop_size);
}

/*============================================================================
 * 能量/电平计算实现
 *===========================================================================*/

float ecnr_calc_frame_energy(const float *data, size_t samples) {
    if (data == NULL || samples == 0) return 0.0f;
    
    float energy = 0.0f;
    for (size_t i = 0; i < samples; i++) {
        energy += data[i] * data[i];
    }
    return energy;
}

float ecnr_calc_rms(const float *data, size_t samples) {
    if (data == NULL || samples == 0) return 0.0f;
    
    float energy = ecnr_calc_frame_energy(data, samples);
    return sqrtf(energy / (float)samples);
}

float ecnr_linear_to_db(float linear) {
    if (linear <= 0.0f) return -120.0f;  /* 静音阈值 */
    return 20.0f * log10f(linear);
}

float ecnr_db_to_linear(float db) {
    return powf(10.0f, db / 20.0f);
}

/*============================================================================
 * 数据格式转换实现
 *===========================================================================*/

void ecnr_convert_s16_to_float(const int16_t *input,
                                float *output,
                                size_t samples) {
    if (input == NULL || output == NULL) return;
    
    const float scale = 1.0f / 32768.0f;
    for (size_t i = 0; i < samples; i++) {
        output[i] = (float)input[i] * scale;
    }
}

void ecnr_convert_float_to_s16(const float *input,
                                int16_t *output,
                                size_t samples) {
    if (input == NULL || output == NULL) return;
    
    for (size_t i = 0; i < samples; i++) {
        float sample = input[i] * 32767.0f;
        /* 限幅 */
        if (sample > 32767.0f) sample = 32767.0f;
        if (sample < -32768.0f) sample = -32768.0f;
        output[i] = (int16_t)sample;
    }
}
