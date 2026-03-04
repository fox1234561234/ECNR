/**
 * @file resampler.c
 * @brief 采样率转换模块实现
 * 
 * 实现方法:
 * - 整数倍率转换: 多相滤波器
 * - 非整数比率: 线性插值 + 抗混叠滤波
 * 
 * 针对车载常用场景优化:
 * - 8k <-> 16k (2倍)
 * - 16k <-> 48k (3倍)
 * - 8k <-> 48k (6倍)
 */

#include "resampler.h"
#include "../platform/platform.h"
#include "../common/filter.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/

/* 各质量等级的滤波器长度 */
static const int kFilterLength[4] = { 8, 16, 32, 48 };

/* 低通滤波器系数 (归一化截止频率0.45) */
static const float kLowpassCoeffs16[] = {
    0.001f, 0.004f, 0.010f, 0.020f, 0.035f, 0.055f, 0.078f, 0.102f,
    0.124f, 0.140f, 0.148f, 0.148f, 0.140f, 0.124f, 0.102f, 0.078f,
    0.055f, 0.035f, 0.020f, 0.010f, 0.004f, 0.001f
};

/*============================================================================
 * 内部结构
 *===========================================================================*/

struct resampler {
    int input_rate;
    int output_rate;
    resampler_quality_t quality;
    int num_channels;
    
    /* 比率信息 */
    int up_factor;              /* 上采样因子 */
    int down_factor;            /* 下采样因子 */
    int gcd_factor;             /* 最大公约数 */
    
    /* 滤波器 */
    int filter_length;
    float *filter_coeffs;
    
    /* 状态缓冲区 */
    float *state_buffer;
    int state_length;
    int state_index;
    
    /* 相位累加器 (用于非整数比率) */
    float phase_acc;
    float phase_inc;
    
    /* 工作缓冲区 */
    float *work_buffer;
    int work_buffer_size;
};

/*============================================================================
 * 工具函数
 *===========================================================================*/

/**
 * @brief 计算最大公约数
 */
static int gcd(int a, int b) {
    while (b != 0) {
        int t = b;
        b = a % b;
        a = t;
    }
    return a;
}

/**
 * @brief 生成低通滤波器系数
 */
static void generate_lowpass_filter(float *coeffs, int length, float cutoff) {
    int center = length / 2;
    float sum = 0.0f;
    
    for (int i = 0; i < length; i++) {
        float x = (float)(i - center);
        
        if (x == 0.0f) {
            coeffs[i] = 2.0f * cutoff;
        } else {
            /* sinc函数 */
            float sinc = sinf(2.0f * (float)M_PI * cutoff * x) / ((float)M_PI * x);
            
            /* Hamming窗 */
            float window = 0.54f - 0.46f * cosf(2.0f * (float)M_PI * i / (length - 1));
            
            coeffs[i] = sinc * window;
        }
        sum += coeffs[i];
    }
    
    /* 归一化 */
    for (int i = 0; i < length; i++) {
        coeffs[i] /= sum;
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

void resampler_config_init_default(resampler_config_t *config) {
    if (config == NULL) return;
    
    config->input_rate = 16000;
    config->output_rate = 16000;
    config->quality = RESAMPLER_QUALITY_MEDIUM;
    config->num_channels = 1;
}

int resampler_is_rate_supported(int sample_rate) {
    switch (sample_rate) {
        case 8000:
        case 16000:
        case 32000:
        case 44100:
        case 48000:
            return 1;
        default:
            return 0;
    }
}

resampler_t* resampler_create(int input_rate, int output_rate, resampler_quality_t quality) {
    resampler_config_t config;
    config.input_rate = input_rate;
    config.output_rate = output_rate;
    config.quality = quality;
    config.num_channels = 1;
    
    return resampler_create_ex(&config);
}

resampler_t* resampler_create_ex(const resampler_config_t *config) {
    if (config == NULL) return NULL;
    
    /* 验证采样率 */
    if (!resampler_is_rate_supported(config->input_rate) ||
        !resampler_is_rate_supported(config->output_rate)) {
        return NULL;
    }
    
    resampler_t *rs = (resampler_t*)ecnr_calloc(1, sizeof(resampler_t));
    if (rs == NULL) return NULL;
    
    rs->input_rate = config->input_rate;
    rs->output_rate = config->output_rate;
    rs->quality = config->quality;
    rs->num_channels = config->num_channels;
    
    /* 计算采样率比率 */
    rs->gcd_factor = gcd(config->input_rate, config->output_rate);
    rs->up_factor = config->output_rate / rs->gcd_factor;
    rs->down_factor = config->input_rate / rs->gcd_factor;
    
    /* 相位参数 */
    rs->phase_inc = (float)config->input_rate / config->output_rate;
    rs->phase_acc = 0.0f;
    
    /* 滤波器 */
    rs->filter_length = kFilterLength[config->quality];
    rs->filter_coeffs = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->filter_length, ECNR_ALIGN_SIZE);
    if (rs->filter_coeffs == NULL) {
        resampler_destroy(rs);
        return NULL;
    }
    
    /* 生成低通滤波器 */
    float cutoff = 0.45f / fmaxf((float)rs->up_factor, (float)rs->down_factor);
    generate_lowpass_filter(rs->filter_coeffs, rs->filter_length, cutoff);
    
    /* 状态缓冲区 */
    rs->state_length = rs->filter_length + 16;
    rs->state_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->state_length * rs->num_channels, ECNR_ALIGN_SIZE);
    if (rs->state_buffer == NULL) {
        resampler_destroy(rs);
        return NULL;
    }
    
    /* 工作缓冲区 */
    rs->work_buffer_size = 4096;
    rs->work_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * rs->work_buffer_size, ECNR_ALIGN_SIZE);
    if (rs->work_buffer == NULL) {
        resampler_destroy(rs);
        return NULL;
    }
    
    resampler_reset(rs);
    
    return rs;
}

void resampler_destroy(resampler_t *rs) {
    if (rs == NULL) return;
    
    if (rs->filter_coeffs) ecnr_aligned_free(rs->filter_coeffs);
    if (rs->state_buffer) ecnr_aligned_free(rs->state_buffer);
    if (rs->work_buffer) ecnr_aligned_free(rs->work_buffer);
    
    ecnr_free(rs);
}

void resampler_reset(resampler_t *rs) {
    if (rs == NULL) return;
    
    ecnr_memzero(rs->state_buffer, sizeof(float) * rs->state_length * rs->num_channels);
    rs->state_index = 0;
    rs->phase_acc = 0.0f;
}

int resampler_get_output_frames(const resampler_t *rs, int input_frames) {
    if (rs == NULL) return 0;
    
    return (int)((int64_t)input_frames * rs->output_rate / rs->input_rate);
}

int resampler_get_delay(const resampler_t *rs) {
    if (rs == NULL) return 0;
    return rs->filter_length / 2;
}

/**
 * @brief 线性插值重采样 (内部函数)
 */
static void resample_linear(resampler_t *rs, const float *input, int in_frames,
                            float *output, int *out_frames) {
    int out_idx = 0;
    int max_out = *out_frames;
    
    while (out_idx < max_out && rs->phase_acc < in_frames) {
        int in_idx = (int)rs->phase_acc;
        float frac = rs->phase_acc - (float)in_idx;
        
        if (in_idx + 1 < in_frames) {
            /* 线性插值 */
            output[out_idx] = input[in_idx] * (1.0f - frac) + input[in_idx + 1] * frac;
        } else if (in_idx < in_frames) {
            output[out_idx] = input[in_idx];
        }
        
        out_idx++;
        rs->phase_acc += rs->phase_inc;
    }
    
    /* 更新相位 */
    rs->phase_acc -= (float)in_frames;
    if (rs->phase_acc < 0) rs->phase_acc = 0;
    
    *out_frames = out_idx;
}

/**
 * @brief FIR滤波 (内部函数)
 */
static float fir_filter(const float *input, const float *coeffs, int length) {
    float sum = 0.0f;
    for (int i = 0; i < length; i++) {
        sum += input[i] * coeffs[i];
    }
    return sum;
}

/**
 * @brief 多相滤波器重采样 (整数比率)
 */
static void resample_polyphase(resampler_t *rs, const float *input, int in_frames,
                               float *output, int *out_frames) {
    int out_idx = 0;
    int max_out = *out_frames;
    int up = rs->up_factor;
    int down = rs->down_factor;
    
    if (up > down) {
        /* 上采样 */
        for (int i = 0; i < in_frames && out_idx < max_out; i++) {
            for (int p = 0; p < up && out_idx < max_out; p++) {
                if ((i * up + p) % down == 0) {
                    /* 更新状态缓冲区 */
                    rs->state_buffer[rs->state_index] = input[i];
                    rs->state_index = (rs->state_index + 1) % rs->state_length;
                    
                    /* 应用滤波器 */
                    output[out_idx++] = input[i] * up;  /* 简化实现 */
                }
            }
        }
    } else {
        /* 下采样 */
        int phase = 0;
        for (int i = 0; i < in_frames; i++) {
            /* 更新状态 */
            rs->state_buffer[rs->state_index] = input[i];
            rs->state_index = (rs->state_index + 1) % rs->state_length;
            
            phase += up;
            while (phase >= down && out_idx < max_out) {
                phase -= down;
                
                /* 应用低通滤波器 */
                float sum = 0.0f;
                int state_idx = rs->state_index;
                for (int k = 0; k < rs->filter_length && k < rs->state_length; k++) {
                    state_idx = (state_idx - 1 + rs->state_length) % rs->state_length;
                    sum += rs->state_buffer[state_idx] * rs->filter_coeffs[k];
                }
                output[out_idx++] = sum;
            }
        }
    }
    
    *out_frames = out_idx;
}

int resampler_process_float(resampler_t *rs, const float *input, int input_frames,
                            float *output, int *output_frames) {
    if (rs == NULL || input == NULL || output == NULL || output_frames == NULL) {
        return -1;
    }
    
    if (input_frames <= 0) {
        *output_frames = 0;
        return 0;
    }
    
    /* 相同采样率 - 直接复制 */
    if (rs->input_rate == rs->output_rate) {
        int frames = input_frames;
        if (frames > *output_frames) frames = *output_frames;
        memcpy(output, input, sizeof(float) * frames);
        *output_frames = frames;
        return 0;
    }
    
    /* 整数比率 - 使用多相滤波器 */
    if (rs->gcd_factor > 1 && rs->up_factor <= 8 && rs->down_factor <= 8) {
        resample_polyphase(rs, input, input_frames, output, output_frames);
    } else {
        /* 非整数比率 - 使用线性插值 */
        resample_linear(rs, input, input_frames, output, output_frames);
    }
    
    return 0;
}

int resampler_process(resampler_t *rs, const int16_t *input, int input_frames,
                      int16_t *output, int *output_frames) {
    if (rs == NULL || input == NULL || output == NULL || output_frames == NULL) {
        return -1;
    }
    
    /* 转换为浮点 */
    int max_frames = input_frames > *output_frames ? input_frames : *output_frames;
    if (max_frames > rs->work_buffer_size / 2) {
        max_frames = rs->work_buffer_size / 2;
    }
    
    float *float_input = rs->work_buffer;
    float *float_output = rs->work_buffer + max_frames;
    
    /* int16 -> float */
    for (int i = 0; i < input_frames && i < max_frames; i++) {
        float_input[i] = input[i] / 32768.0f;
    }
    
    int actual_in = input_frames < max_frames ? input_frames : max_frames;
    int out_count = *output_frames;
    
    /* 重采样 */
    int ret = resampler_process_float(rs, float_input, actual_in, float_output, &out_count);
    if (ret != 0) return ret;
    
    /* float -> int16 */
    for (int i = 0; i < out_count; i++) {
        float sample = float_output[i] * 32768.0f;
        if (sample > 32767.0f) sample = 32767.0f;
        if (sample < -32768.0f) sample = -32768.0f;
        output[i] = (int16_t)sample;
    }
    
    *output_frames = out_count;
    return 0;
}
