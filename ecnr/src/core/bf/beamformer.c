/**
 * @file beamformer.c
 * @brief 波束成形器实现
 * 
 * 基于Delay-and-Sum (DSB) 的简单波束成形
 */

#include "beamformer.h"
#include "../common/fft_wrapper.h"
#include "../common/filter.h"
#include "../common/ring_buffer.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

#define SOUND_SPEED     343.0f  /* 声速 (m/s) */

/*============================================================================
 * 波束成形器内部结构
 *===========================================================================*/
struct beamformer {
    int sample_rate;
    int frame_size;
    int fft_size;
    int num_bins;
    ecnr_bf_config_t config;
    
    /* FFT */
    ecnr_fft_state_t *fft;
    
    /* 延迟计算 */
    float mic_distance_m;   /* MIC间距 (米) */
    float target_angle_rad; /* 目标角度 (弧度) */
    int delay_samples;      /* 延迟采样数 */
    
    /* 延迟缓冲 */
    ecnr_ring_buffer_t *delay_buffer;
    
    /* 频域缓冲区 */
    float *input_buffer0;
    float *input_buffer1;
    float *output_buffer;
    float *overlap_buffer;
    float *window;
    ecnr_complex_t *spectrum0;
    ecnr_complex_t *spectrum1;
    ecnr_complex_t *spectrum_out;
    
    /* 频域延迟补偿 (steering vector) */
    ecnr_complex_t *steering_vector;
};

/*============================================================================
 * 内部函数
 *===========================================================================*/

/**
 * @brief 计算延迟采样数
 */
static int calc_delay_samples(float angle_rad, float mic_distance_m, int sample_rate) {
    /* 延迟 = d * sin(theta) / c */
    float delay_sec = mic_distance_m * sinf(angle_rad) / SOUND_SPEED;
    return (int)(delay_sec * sample_rate + 0.5f);
}

/**
 * @brief 更新steering vector
 */
static void update_steering_vector(beamformer_t *bf) {
    float angle = bf->target_angle_rad;
    float d = bf->mic_distance_m;
    float fs = (float)bf->sample_rate;
    
    for (int k = 0; k < bf->num_bins; k++) {
        float freq = (float)k * fs / bf->fft_size;
        float phase = 2.0f * M_PI * freq * d * sinf(angle) / SOUND_SPEED;
        
        bf->steering_vector[k].re = cosf(phase);
        bf->steering_vector[k].im = sinf(phase);
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

beamformer_t* beamformer_create(int sample_rate, int frame_size, const ecnr_bf_config_t *config) {
    beamformer_t *bf = (beamformer_t*)ecnr_calloc(1, sizeof(beamformer_t));
    if (bf == NULL) return NULL;
    
    bf->sample_rate = sample_rate;
    bf->frame_size = frame_size;
    bf->fft_size = frame_size * 2;
    bf->num_bins = bf->fft_size / 2 + 1;
    
    if (config) {
        bf->config = *config;
    } else {
        bf->config.mic_distance_mm = 60.0f;
        bf->config.target_angle_deg = 0.0f;
        bf->config.enable_adaptive = false;
    }
    
    bf->mic_distance_m = bf->config.mic_distance_mm / 1000.0f;
    bf->target_angle_rad = bf->config.target_angle_deg * M_PI / 180.0f;
    bf->delay_samples = calc_delay_samples(bf->target_angle_rad, bf->mic_distance_m, sample_rate);
    
    /* 创建FFT */
    bf->fft = ecnr_fft_create(bf->fft_size);
    if (bf->fft == NULL) goto error;
    
    /* 创建延迟缓冲 */
    int max_delay = (int)(bf->mic_distance_m * sample_rate / SOUND_SPEED) + 10;
    bf->delay_buffer = ecnr_ring_buffer_create(max_delay + frame_size);
    if (bf->delay_buffer == NULL) goto error;
    
    /* 分配缓冲区 */
    bf->input_buffer0 = (float*)ecnr_aligned_malloc(sizeof(float) * bf->fft_size, ECNR_ALIGN_SIZE);
    bf->input_buffer1 = (float*)ecnr_aligned_malloc(sizeof(float) * bf->fft_size, ECNR_ALIGN_SIZE);
    bf->output_buffer = (float*)ecnr_aligned_malloc(sizeof(float) * bf->fft_size, ECNR_ALIGN_SIZE);
    bf->overlap_buffer = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    bf->window = (float*)ecnr_aligned_malloc(sizeof(float) * bf->fft_size, ECNR_ALIGN_SIZE);
    bf->spectrum0 = (ecnr_complex_t*)ecnr_aligned_malloc(sizeof(ecnr_complex_t) * bf->num_bins, ECNR_ALIGN_SIZE);
    bf->spectrum1 = (ecnr_complex_t*)ecnr_aligned_malloc(sizeof(ecnr_complex_t) * bf->num_bins, ECNR_ALIGN_SIZE);
    bf->spectrum_out = (ecnr_complex_t*)ecnr_aligned_malloc(sizeof(ecnr_complex_t) * bf->num_bins, ECNR_ALIGN_SIZE);
    bf->steering_vector = (ecnr_complex_t*)ecnr_aligned_malloc(sizeof(ecnr_complex_t) * bf->num_bins, ECNR_ALIGN_SIZE);
    
    if (!bf->input_buffer0 || !bf->input_buffer1 || !bf->output_buffer || !bf->overlap_buffer ||
        !bf->window || !bf->spectrum0 || !bf->spectrum1 || !bf->spectrum_out || !bf->steering_vector) {
        goto error;
    }
    
    /* 生成窗函数 */
    ecnr_window_generate(bf->window, bf->fft_size, ECNR_WINDOW_SQRT_HANN);
    
    /* 初始化steering vector */
    update_steering_vector(bf);
    
    beamformer_reset(bf);
    return bf;
    
error:
    beamformer_destroy(bf);
    return NULL;
}

void beamformer_destroy(beamformer_t *bf) {
    if (bf == NULL) return;
    
    if (bf->fft) ecnr_fft_destroy(bf->fft);
    if (bf->delay_buffer) ecnr_ring_buffer_destroy(bf->delay_buffer);
    
    if (bf->input_buffer0) ecnr_aligned_free(bf->input_buffer0);
    if (bf->input_buffer1) ecnr_aligned_free(bf->input_buffer1);
    if (bf->output_buffer) ecnr_aligned_free(bf->output_buffer);
    if (bf->overlap_buffer) ecnr_aligned_free(bf->overlap_buffer);
    if (bf->window) ecnr_aligned_free(bf->window);
    if (bf->spectrum0) ecnr_aligned_free(bf->spectrum0);
    if (bf->spectrum1) ecnr_aligned_free(bf->spectrum1);
    if (bf->spectrum_out) ecnr_aligned_free(bf->spectrum_out);
    if (bf->steering_vector) ecnr_aligned_free(bf->steering_vector);
    
    ecnr_free(bf);
}

void beamformer_reset(beamformer_t *bf) {
    if (bf == NULL) return;
    
    ecnr_ring_buffer_reset(bf->delay_buffer);
    ecnr_memzero(bf->input_buffer0, sizeof(float) * bf->fft_size);
    ecnr_memzero(bf->input_buffer1, sizeof(float) * bf->fft_size);
    ecnr_memzero(bf->overlap_buffer, sizeof(float) * bf->frame_size);
}

void beamformer_process(beamformer_t *bf,
                        const float *mic0,
                        const float *mic1,
                        float *output,
                        int samples) {
    if (bf == NULL || mic0 == NULL || mic1 == NULL || output == NULL) return;
    
    int N = bf->frame_size;
    
    /* 1. 准备FFT输入 (overlap-save) */
    memmove(bf->input_buffer0, bf->input_buffer0 + N, sizeof(float) * N);
    memcpy(bf->input_buffer0 + N, mic0, sizeof(float) * N);
    
    memmove(bf->input_buffer1, bf->input_buffer1 + N, sizeof(float) * N);
    memcpy(bf->input_buffer1 + N, mic1, sizeof(float) * N);
    
    /* 2. 加窗 + FFT */
    for (int i = 0; i < bf->fft_size; i++) {
        bf->output_buffer[i] = bf->input_buffer0[i] * bf->window[i];
    }
    ecnr_fft_forward(bf->fft, bf->output_buffer, bf->spectrum0);
    
    for (int i = 0; i < bf->fft_size; i++) {
        bf->output_buffer[i] = bf->input_buffer1[i] * bf->window[i];
    }
    ecnr_fft_forward(bf->fft, bf->output_buffer, bf->spectrum1);
    
    /* 3. Delay-and-Sum波束成形 */
    /* 对mic1应用相位补偿，然后与mic0相加 */
    for (int k = 0; k < bf->num_bins; k++) {
        /* 相位补偿: X1 * conj(steering) */
        ecnr_complex_t aligned = ecnr_complex_mul(bf->spectrum1[k], 
                                                   ecnr_complex_conj(bf->steering_vector[k]));
        
        /* Delay-and-Sum: (X0 + X1_aligned) / 2 */
        bf->spectrum_out[k].re = (bf->spectrum0[k].re + aligned.re) * 0.5f;
        bf->spectrum_out[k].im = (bf->spectrum0[k].im + aligned.im) * 0.5f;
    }
    
    /* 4. IFFT */
    ecnr_fft_inverse(bf->fft, bf->spectrum_out, bf->output_buffer);
    
    /* 5. 加窗 + overlap-add */
    for (int i = 0; i < bf->fft_size; i++) {
        bf->output_buffer[i] *= bf->window[i];
    }
    
    for (int i = 0; i < N; i++) {
        output[i] = bf->output_buffer[N + i] + bf->overlap_buffer[i];
        bf->overlap_buffer[i] = bf->output_buffer[i];
    }
}

void beamformer_set_angle(beamformer_t *bf, float angle_deg) {
    if (bf == NULL) return;
    
    bf->config.target_angle_deg = angle_deg;
    bf->target_angle_rad = angle_deg * M_PI / 180.0f;
    bf->delay_samples = calc_delay_samples(bf->target_angle_rad, bf->mic_distance_m, bf->sample_rate);
    
    update_steering_vector(bf);
}

float beamformer_get_angle(const beamformer_t *bf) {
    return bf ? bf->config.target_angle_deg : 0.0f;
}
