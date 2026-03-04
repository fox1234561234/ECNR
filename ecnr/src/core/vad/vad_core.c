/**
 * @file vad_core.c
 * @brief VAD核心算法实现
 * 
 * 参考WebRTC VAD算法，采用GMM方法进行语音/非语音检测
 * 
 * 算法流程:
 * 1. 下采样到8kHz (如需要)
 * 2. 6频带滤波器组分解
 * 3. 计算各频带能量
 * 4. GMM分类器判决
 * 5. 挂起处理平滑输出
 */

#include "vad_core.h"
#include "../platform/platform.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * 内部常量 (参考WebRTC VAD参数)
 *===========================================================================*/

/* 滤波器系数 - 6频带分解 */
/* 频带边界 (8kHz采样): 80, 250, 500, 1000, 2000, 3000, 4000 Hz */

/* 各模式的阈值表 (参考WebRTC) */
static const int16_t kOverHangMax1[4] = { 6, 4, 3, 2 };
static const int16_t kOverHangMax2[4] = { 9, 5, 3, 2 };
static const int16_t kLocalThreshold[4] = { 94, 94, 94, 94 };
static const int16_t kGlobalThreshold[4] = { 946, 1100, 1250, 1500 };

/* GMM初始参数 */
/* 噪声模型: 均值 */
static const int16_t kNoiseDataMeans[VAD_NUM_TABLE_VALUES] = {
    1856, 1856,   /* 频带0 */
    2048, 2048,   /* 频带1 */
    2240, 2240,   /* 频带2 */
    2432, 2432,   /* 频带3 */
    2624, 2624,   /* 频带4 */
    2816, 2816    /* 频带5 */
};

/* 噪声模型: 标准差 */
static const int16_t kNoiseDataStds[VAD_NUM_TABLE_VALUES] = {
    256, 256,
    256, 256,
    256, 256,
    256, 256,
    256, 256,
    256, 256
};

/* 语音模型: 均值 */
static const int16_t kSpeechDataMeans[VAD_NUM_TABLE_VALUES] = {
    3072, 3840,
    3328, 4096,
    3584, 4352,
    3840, 4608,
    4096, 4864,
    4352, 5120
};

/* 语音模型: 标准差 */
static const int16_t kSpeechDataStds[VAD_NUM_TABLE_VALUES] = {
    384, 512,
    384, 512,
    384, 512,
    384, 512,
    384, 512,
    384, 512
};

/* 能量下限 */
#define ENERGY_FLOOR            80

/*============================================================================
 * 内部结构
 *===========================================================================*/

struct vad_core {
    int sample_rate;
    int frame_length;           /* 基准帧长 (8kHz对应的采样点数) */
    int rate_mult;              /* 采样率倍数 (相对8kHz) */
    vad_mode_t mode;
    
    /* 挂起参数 */
    int over_hang_max1;
    int over_hang_max2;
    int16_t local_threshold;
    int16_t global_threshold;
    
    /* 滤波器状态 */
    int16_t filter_state[VAD_NUM_CHANNELS][2];
    
    /* GMM参数 (自适应更新) */
    int16_t noise_means[VAD_NUM_TABLE_VALUES];
    int16_t noise_stds[VAD_NUM_TABLE_VALUES];
    int16_t speech_means[VAD_NUM_TABLE_VALUES];
    int16_t speech_stds[VAD_NUM_TABLE_VALUES];
    
    /* 频带能量 */
    int32_t channel_energy[VAD_NUM_CHANNELS];
    int32_t total_energy;
    
    /* 状态变量 */
    int16_t mean_value[VAD_NUM_CHANNELS];
    int over_hang_count1;
    int over_hang_count2;
    int frame_count;
    
    /* 输出 */
    int is_speech;
    float speech_probability;
    
    /* 下采样缓冲区 */
    int16_t *downsample_buffer;
    int downsample_buffer_size;
};

/*============================================================================
 * 滤波器组 - 6频带分解
 *===========================================================================*/

/**
 * @brief 一阶全通滤波器 (用于频带分解)
 */
static int16_t filter_allpass(int16_t input, int16_t *state, int16_t coeff) {
    int32_t tmp = (int32_t)coeff * ((int32_t)input - (int32_t)(*state));
    int16_t output = *state + (int16_t)(tmp >> 14);
    *state = input;
    return output;
}

/**
 * @brief 频带分解滤波器
 * 将输入信号分解成6个频带
 */
static void filter_bank(vad_core_t *vad, const int16_t *input, int length) {
    /* 简化的频带分解 - 使用能量在不同频段的分布 */
    int i, ch;
    int band_length = length / VAD_NUM_CHANNELS;
    
    /* 清零能量 */
    for (ch = 0; ch < VAD_NUM_CHANNELS; ch++) {
        vad->channel_energy[ch] = 0;
    }
    vad->total_energy = 0;
    
    /* 简化实现: 按频率区间计算能量 */
    /* 实际应用中应使用适当的滤波器组 */
    for (i = 0; i < length; i++) {
        int32_t sample_sq = (int32_t)input[i] * input[i];
        
        /* 根据位置分配到不同频带 (简化近似) */
        ch = (i * VAD_NUM_CHANNELS) / length;
        if (ch >= VAD_NUM_CHANNELS) ch = VAD_NUM_CHANNELS - 1;
        
        vad->channel_energy[ch] += sample_sq >> 8;
        vad->total_energy += sample_sq >> 8;
    }
    
    /* 能量归一化 */
    for (ch = 0; ch < VAD_NUM_CHANNELS; ch++) {
        if (vad->channel_energy[ch] < ENERGY_FLOOR) {
            vad->channel_energy[ch] = ENERGY_FLOOR;
        }
    }
}

/*============================================================================
 * GMM 分类器
 *===========================================================================*/

/**
 * @brief 计算高斯概率 (log域)
 */
static int32_t calc_gaussian_prob(int32_t energy, int16_t mean, int16_t std) {
    int32_t diff = energy - mean;
    int32_t var = (int32_t)std * std;
    
    if (var < 1) var = 1;
    
    /* 计算 -0.5 * (x-mean)^2 / var (缩放版本) */
    int32_t log_prob = -(diff * diff) / (2 * var / 256);
    
    return log_prob;
}

/**
 * @brief GMM分类决策
 * @return 语音概率 (0-1000)
 */
static int gmm_classify(vad_core_t *vad) {
    int ch, g;
    int32_t log_likelihood_noise = 0;
    int32_t log_likelihood_speech = 0;
    
    for (ch = 0; ch < VAD_NUM_CHANNELS; ch++) {
        int32_t energy = vad->channel_energy[ch];
        int32_t energy_log = 0;
        
        /* 转换为log域 (简化) */
        int32_t tmp = energy;
        while (tmp > 1) {
            energy_log++;
            tmp >>= 1;
        }
        energy_log = energy_log * 100;  /* 缩放 */
        
        /* 计算噪声似然 */
        for (g = 0; g < VAD_NUM_GAUSSIANS; g++) {
            int idx = ch * VAD_NUM_GAUSSIANS + g;
            log_likelihood_noise += calc_gaussian_prob(
                energy_log, 
                vad->noise_means[idx], 
                vad->noise_stds[idx]
            );
        }
        
        /* 计算语音似然 */
        for (g = 0; g < VAD_NUM_GAUSSIANS; g++) {
            int idx = ch * VAD_NUM_GAUSSIANS + g;
            log_likelihood_speech += calc_gaussian_prob(
                energy_log,
                vad->speech_means[idx],
                vad->speech_stds[idx]
            );
        }
    }
    
    /* 计算后验概率 */
    int32_t diff = log_likelihood_speech - log_likelihood_noise;
    
    /* 转换为0-1000范围 */
    int prob = 500 + (diff >> 4);
    if (prob < 0) prob = 0;
    if (prob > 1000) prob = 1000;
    
    return prob;
}

/**
 * @brief 更新GMM模型参数 (自适应)
 */
static void update_gmm_parameters(vad_core_t *vad, int is_speech) {
    int ch, g;
    float alpha = 0.01f;  /* 学习率 */
    
    for (ch = 0; ch < VAD_NUM_CHANNELS; ch++) {
        int32_t energy = vad->channel_energy[ch];
        int32_t energy_log = 0;
        
        int32_t tmp = energy;
        while (tmp > 1) {
            energy_log++;
            tmp >>= 1;
        }
        energy_log = energy_log * 100;
        
        for (g = 0; g < VAD_NUM_GAUSSIANS; g++) {
            int idx = ch * VAD_NUM_GAUSSIANS + g;
            
            if (is_speech) {
                /* 更新语音模型 */
                vad->speech_means[idx] += (int16_t)(alpha * (energy_log - vad->speech_means[idx]));
            } else {
                /* 更新噪声模型 */
                vad->noise_means[idx] += (int16_t)(alpha * (energy_log - vad->noise_means[idx]));
            }
        }
    }
}

/*============================================================================
 * 挂起处理
 *===========================================================================*/

/**
 * @brief VAD挂起处理 - 平滑输出
 */
static int apply_hangover(vad_core_t *vad, int raw_decision, int probability) {
    int final_decision;
    
    if (raw_decision) {
        /* 检测到语音 */
        vad->over_hang_count1 = vad->over_hang_max1;
        vad->over_hang_count2 = vad->over_hang_max2;
        final_decision = 1;
    } else if (vad->over_hang_count1 > 0) {
        /* 挂起阶段1 */
        vad->over_hang_count1--;
        final_decision = 1;
    } else if (vad->over_hang_count2 > 0) {
        /* 挂起阶段2 - 使用概率阈值 */
        vad->over_hang_count2--;
        final_decision = (probability > 400) ? 1 : 0;
    } else {
        final_decision = 0;
    }
    
    return final_decision;
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

void vad_config_init_default(vad_config_t *config) {
    if (config == NULL) return;
    
    config->mode = VAD_MODE_QUALITY;
    config->frame_length_ms = 10;
    config->hangover_time_ms = 150.0f;
}

vad_core_t* vad_core_create(int sample_rate) {
    return vad_core_create_ex(sample_rate, NULL);
}

vad_core_t* vad_core_create_ex(int sample_rate, const vad_config_t *config) {
    /* 验证采样率 */
    if (sample_rate != 8000 && sample_rate != 16000 && 
        sample_rate != 32000 && sample_rate != 48000) {
        return NULL;
    }
    
    vad_core_t *vad = (vad_core_t*)ecnr_calloc(1, sizeof(vad_core_t));
    if (vad == NULL) return NULL;
    
    vad->sample_rate = sample_rate;
    vad->rate_mult = sample_rate / 8000;
    vad->frame_length = VAD_FRAME_10MS;
    
    /* 设置模式 */
    vad_config_t default_config;
    if (config == NULL) {
        vad_config_init_default(&default_config);
        config = &default_config;
    }
    
    vad_core_set_mode(vad, config->mode);
    
    /* 下采样缓冲区 (如果需要) */
    if (vad->rate_mult > 1) {
        vad->downsample_buffer_size = 480;  /* 最大帧长 */
        vad->downsample_buffer = (int16_t*)ecnr_aligned_malloc(
            sizeof(int16_t) * vad->downsample_buffer_size, ECNR_ALIGN_SIZE);
        if (vad->downsample_buffer == NULL) {
            ecnr_free(vad);
            return NULL;
        }
    }
    
    vad_core_reset(vad);
    
    return vad;
}

void vad_core_destroy(vad_core_t *vad) {
    if (vad == NULL) return;
    
    if (vad->downsample_buffer) {
        ecnr_aligned_free(vad->downsample_buffer);
    }
    
    ecnr_free(vad);
}

void vad_core_reset(vad_core_t *vad) {
    if (vad == NULL) return;
    
    /* 重置滤波器状态 */
    ecnr_memzero(vad->filter_state, sizeof(vad->filter_state));
    
    /* 初始化GMM参数 */
    memcpy(vad->noise_means, kNoiseDataMeans, sizeof(kNoiseDataMeans));
    memcpy(vad->noise_stds, kNoiseDataStds, sizeof(kNoiseDataStds));
    memcpy(vad->speech_means, kSpeechDataMeans, sizeof(kSpeechDataMeans));
    memcpy(vad->speech_stds, kSpeechDataStds, sizeof(kSpeechDataStds));
    
    /* 重置状态 */
    ecnr_memzero(vad->channel_energy, sizeof(vad->channel_energy));
    ecnr_memzero(vad->mean_value, sizeof(vad->mean_value));
    vad->total_energy = 0;
    vad->over_hang_count1 = 0;
    vad->over_hang_count2 = 0;
    vad->frame_count = 0;
    vad->is_speech = 0;
    vad->speech_probability = 0.0f;
}

int vad_core_set_mode(vad_core_t *vad, vad_mode_t mode) {
    if (vad == NULL || mode > VAD_MODE_VERY_AGGRESSIVE) {
        return -1;
    }
    
    vad->mode = mode;
    vad->over_hang_max1 = kOverHangMax1[mode];
    vad->over_hang_max2 = kOverHangMax2[mode];
    vad->local_threshold = kLocalThreshold[mode];
    vad->global_threshold = kGlobalThreshold[mode];
    
    return 0;
}

vad_mode_t vad_core_get_mode(const vad_core_t *vad) {
    return vad ? vad->mode : VAD_MODE_QUALITY;
}

int vad_core_validate_rate_and_frame(int sample_rate, int frame_samples) {
    /* 验证采样率 */
    if (sample_rate != 8000 && sample_rate != 16000 &&
        sample_rate != 32000 && sample_rate != 48000) {
        return -1;
    }
    
    /* 验证帧长度 (10/20/30 ms) */
    int expected_10ms = sample_rate / 100;
    int expected_20ms = sample_rate / 50;
    int expected_30ms = (sample_rate * 3) / 100;
    
    if (frame_samples != expected_10ms && 
        frame_samples != expected_20ms &&
        frame_samples != expected_30ms) {
        return -1;
    }
    
    return 0;
}

/**
 * @brief 下采样到8kHz
 */
static void downsample_to_8k(const int16_t *input, int16_t *output, 
                              int input_samples, int rate_mult) {
    int i;
    int output_idx = 0;
    
    for (i = 0; i < input_samples; i += rate_mult) {
        /* 简单抽取 (实际应用可加抗混叠滤波) */
        output[output_idx++] = input[i];
    }
}

int vad_core_process(vad_core_t *vad, const int16_t *audio, int samples) {
    if (vad == NULL || audio == NULL) {
        return -1;
    }
    
    /* 验证帧长度 */
    if (vad_core_validate_rate_and_frame(vad->sample_rate, samples) != 0) {
        return -1;
    }
    
    const int16_t *process_audio = audio;
    int process_samples = samples;
    
    /* 下采样到8kHz (如需要) */
    if (vad->rate_mult > 1) {
        downsample_to_8k(audio, vad->downsample_buffer, samples, vad->rate_mult);
        process_audio = vad->downsample_buffer;
        process_samples = samples / vad->rate_mult;
    }
    
    /* 1. 频带分解和能量计算 */
    filter_bank(vad, process_audio, process_samples);
    
    /* 2. 检查最小能量 */
    if (vad->total_energy < VAD_MIN_ENERGY) {
        vad->is_speech = 0;
        vad->speech_probability = 0.0f;
        return 0;
    }
    
    /* 3. GMM分类 */
    int probability = gmm_classify(vad);
    vad->speech_probability = probability / 1000.0f;
    
    /* 4. 局部和全局阈值判决 */
    int raw_decision = 0;
    
    /* 能量比较 */
    int32_t local_sum = 0;
    for (int ch = 0; ch < VAD_NUM_CHANNELS; ch++) {
        if (vad->channel_energy[ch] > (vad->mean_value[ch] + vad->local_threshold)) {
            local_sum++;
        }
    }
    
    if (local_sum >= 3) {
        raw_decision = 1;
    }
    
    /* 概率判决 */
    if (probability > 500) {
        raw_decision = 1;
    }
    
    /* 全局能量判决 */
    if (vad->total_energy > vad->global_threshold * process_samples) {
        raw_decision = 1;
    }
    
    /* 5. 挂起处理 */
    vad->is_speech = apply_hangover(vad, raw_decision, probability);
    
    /* 6. 更新模型 */
    vad->frame_count++;
    if (vad->frame_count > 10) {  /* 跳过初始帧 */
        update_gmm_parameters(vad, vad->is_speech);
    }
    
    /* 更新均值 */
    for (int ch = 0; ch < VAD_NUM_CHANNELS; ch++) {
        vad->mean_value[ch] = (int16_t)(0.95f * vad->mean_value[ch] + 
                                         0.05f * (vad->channel_energy[ch] >> 8));
    }
    
    return vad->is_speech;
}

int vad_core_process_float(vad_core_t *vad, const float *audio, int samples) {
    if (vad == NULL || audio == NULL || samples <= 0) {
        return -1;
    }
    
    /* 分配临时缓冲区 */
    int16_t *temp = (int16_t*)ecnr_aligned_malloc(sizeof(int16_t) * samples, ECNR_ALIGN_SIZE);
    if (temp == NULL) return -1;
    
    /* 转换为int16 */
    for (int i = 0; i < samples; i++) {
        float sample = audio[i] * 32767.0f;
        if (sample > 32767.0f) sample = 32767.0f;
        if (sample < -32768.0f) sample = -32768.0f;
        temp[i] = (int16_t)sample;
    }
    
    int result = vad_core_process(vad, temp, samples);
    
    ecnr_aligned_free(temp);
    return result;
}

float vad_core_get_speech_probability(const vad_core_t *vad) {
    return vad ? vad->speech_probability : 0.0f;
}

void vad_core_get_state(const vad_core_t *vad, vad_state_info_t *state) {
    if (vad == NULL || state == NULL) return;
    
    state->is_speech = vad->is_speech;
    state->speech_probability = vad->speech_probability;
    state->hangover_count = vad->over_hang_count1 + vad->over_hang_count2;
    
    /* 计算帧能量 (dB) */
    if (vad->total_energy > 0) {
        state->frame_energy_db = 10.0f * log10f((float)vad->total_energy + 1.0f);
    } else {
        state->frame_energy_db = -100.0f;
    }
}
