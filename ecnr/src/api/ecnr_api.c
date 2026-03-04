/**
 * @file ecnr_api.c
 * @brief ECNR API实现
 * 
 * 整合AEC、NS、AGC、VAD、CNG、预处理、波束成形模块的顶层API
 */

#include "../../include/ecnr_api.h"
#include "../core/aec/aec_core.h"
#include "../core/ns/ns_core.h"
#include "../core/agc/agc_core.h"
#include "../core/vad/vad_core.h"
#include "../core/preprocess/preprocess.h"
#include "../core/cng/cng.h"
#include "../core/resampler/resampler.h"
#include "../core/bf/beamformer.h"
#include "../core/common/filter.h"
#include "../platform/platform.h"
#include <string.h>
#include <stdio.h>

/*============================================================================
 * 版本字符串
 *===========================================================================*/
static const char ECNR_VERSION_STRING[] = "1.0.0";

/*============================================================================
 * ECNR内部结构
 *===========================================================================*/
typedef struct {
    /* 配置 */
    ecnr_config_t config;
    int frame_size;
    
    /* 核心模块 */
    aec_core_t *aec;
    ns_core_t *ns;
    agc_core_t *agc;        /* AGC模块 */
    vad_core_t *vad;        /* VAD模块 */
    preprocess_t *preprocess;   /* 预处理模块 */
    cng_core_t *cng;        /* CNG模块 */
    resampler_t *resampler_in;  /* 输入重采样 */
    resampler_t *resampler_out; /* 输出重采样 */
    beamformer_t *bf;       /* 双MIC模式 */
    
    /* 工作缓冲区 */
    float *float_buffer_near;
    float *float_buffer_far;
    float *float_buffer_mic0;
    float *float_buffer_mic1;
    float *float_buffer_output;
    float *bf_output;       /* 波束成形输出 */
    float *preprocess_output;   /* 预处理输出 */
    float *aec_output;      /* AEC输出 */
    float *ns_output;       /* NS输出 */
    float *agc_output;      /* AGC输出 */
    
    /* 状态 */
    ecnr_state_t state;
    ecnr_stats_t stats;
    uint32_t frame_count;
    bool aec_enabled;
    bool agc_enabled;       /* AGC使能标志 */
    bool vad_enabled;       /* VAD使能标志 */
    bool preprocess_enabled;    /* 预处理使能标志 */
    bool cng_enabled;       /* CNG使能标志 */
    
    /* VAD状态 */
    bool last_vad_result;
    float last_speech_prob;
} ecnr_instance_t;

/*============================================================================
 * 生命周期管理API
 *===========================================================================*/

ecnr_handle_t ecnr_create(const ecnr_config_t *config) {
    if (config == NULL) {
        return NULL;
    }
    
    /* 验证配置 */
    ecnr_error_t err = ecnr_config_validate(config);
    if (err != ECNR_OK) {
        ECNR_LOG_E("Invalid config: %d", err);
        return NULL;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)ecnr_calloc(1, sizeof(ecnr_instance_t));
    if (inst == NULL) {
        return NULL;
    }
    
    /* 复制配置 */
    inst->config = *config;
    inst->frame_size = ecnr_calc_frame_samples(config->sample_rate, config->frame_ms);
    inst->aec_enabled = (config->aec.mode != ECNR_AEC_MODE_OFF);
    
    /* 创建AEC模块 */
    inst->aec = aec_core_create(config->sample_rate, inst->frame_size, &config->aec);
    if (inst->aec == NULL) {
        ECNR_LOG_E("Failed to create AEC module");
        goto error;
    }
    
    /* 创建NS模块 */
    inst->ns = ns_core_create(config->sample_rate, inst->frame_size, &config->ns);
    if (inst->ns == NULL) {
        ECNR_LOG_E("Failed to create NS module");
        goto error;
    }
    
    /* 创建AGC模块 */
    inst->agc = agc_core_create(config->sample_rate, inst->frame_size, NULL);
    if (inst->agc == NULL) {
        ECNR_LOG_E("Failed to create AGC module");
        goto error;
    }
    inst->agc_enabled = true;  /* 默认启用AGC */
    
    /* 创建VAD模块 */
    inst->vad = vad_core_create(config->sample_rate);
    if (inst->vad == NULL) {
        ECNR_LOG_E("Failed to create VAD module");
        goto error;
    }
    inst->vad_enabled = true;  /* 默认启用VAD */
    
    /* 创建预处理模块 */
    inst->preprocess = preprocess_create(config->sample_rate, NULL);
    if (inst->preprocess == NULL) {
        ECNR_LOG_E("Failed to create preprocess module");
        goto error;
    }
    inst->preprocess_enabled = true;  /* 默认启用预处理 */
    
    /* 创建CNG模块 */
    inst->cng = cng_create(config->sample_rate, inst->frame_size);
    if (inst->cng == NULL) {
        ECNR_LOG_E("Failed to create CNG module");
        goto error;
    }
    inst->cng_enabled = true;  /* 默认启用CNG */
    
    /* 如果是双MIC模式，创建波束成形器 */
    if (config->mic_mode == ECNR_MIC_DUAL) {
        inst->bf = beamformer_create(config->sample_rate, inst->frame_size, &config->bf);
        if (inst->bf == NULL) {
            ECNR_LOG_E("Failed to create beamformer");
            goto error;
        }
        
        inst->bf_output = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
        if (inst->bf_output == NULL) goto error;
    }
    
    /* 分配工作缓冲区 */
    inst->float_buffer_near = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->float_buffer_far = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->float_buffer_mic0 = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->float_buffer_mic1 = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->float_buffer_output = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->preprocess_output = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->aec_output = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->ns_output = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    inst->agc_output = (float*)ecnr_aligned_malloc(sizeof(float) * inst->frame_size, ECNR_ALIGN_SIZE);
    
    if (!inst->float_buffer_near || !inst->float_buffer_far || 
        !inst->float_buffer_mic0 || !inst->float_buffer_mic1 ||
        !inst->float_buffer_output || !inst->preprocess_output ||
        !inst->aec_output || !inst->ns_output || !inst->agc_output) {
        goto error;
    }
    
    inst->state = ECNR_STATE_IDLE;
    
    ECNR_LOG_I("ECNR created: %dHz, %dms frame, %s MIC", 
               config->sample_rate, config->frame_ms,
               config->mic_mode == ECNR_MIC_DUAL ? "Dual" : "Single");
    
    return (ecnr_handle_t)inst;
    
error:
    ecnr_destroy((ecnr_handle_t)inst);
    return NULL;
}

ecnr_error_t ecnr_destroy(ecnr_handle_t handle) {
    if (handle == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    
    if (inst->aec) aec_core_destroy(inst->aec);
    if (inst->ns) ns_core_destroy(inst->ns);
    if (inst->agc) agc_core_destroy(inst->agc);
    if (inst->vad) vad_core_destroy(inst->vad);
    if (inst->preprocess) preprocess_destroy(inst->preprocess);
    if (inst->cng) cng_destroy(inst->cng);
    if (inst->resampler_in) resampler_destroy(inst->resampler_in);
    if (inst->resampler_out) resampler_destroy(inst->resampler_out);
    if (inst->bf) beamformer_destroy(inst->bf);
    
    if (inst->float_buffer_near) ecnr_aligned_free(inst->float_buffer_near);
    if (inst->float_buffer_far) ecnr_aligned_free(inst->float_buffer_far);
    if (inst->float_buffer_mic0) ecnr_aligned_free(inst->float_buffer_mic0);
    if (inst->float_buffer_mic1) ecnr_aligned_free(inst->float_buffer_mic1);
    if (inst->float_buffer_output) ecnr_aligned_free(inst->float_buffer_output);
    if (inst->preprocess_output) ecnr_aligned_free(inst->preprocess_output);
    if (inst->aec_output) ecnr_aligned_free(inst->aec_output);
    if (inst->ns_output) ecnr_aligned_free(inst->ns_output);
    if (inst->agc_output) ecnr_aligned_free(inst->agc_output);
    if (inst->bf_output) ecnr_aligned_free(inst->bf_output);
    
    ecnr_free(inst);
    return ECNR_OK;
}

ecnr_error_t ecnr_reset(ecnr_handle_t handle) {
    if (handle == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    
    if (inst->aec) aec_core_reset(inst->aec);
    if (inst->ns) ns_core_reset(inst->ns);
    if (inst->agc) agc_core_reset(inst->agc);
    if (inst->vad) vad_core_reset(inst->vad);
    if (inst->preprocess) preprocess_reset(inst->preprocess);
    if (inst->cng) cng_reset(inst->cng);
    if (inst->resampler_in) resampler_reset(inst->resampler_in);
    if (inst->resampler_out) resampler_reset(inst->resampler_out);
    if (inst->bf) beamformer_reset(inst->bf);
    
    inst->frame_count = 0;
    inst->last_vad_result = false;
    inst->last_speech_prob = 0.0f;
    ecnr_memzero(&inst->stats, sizeof(ecnr_stats_t));
    inst->state = ECNR_STATE_IDLE;
    
    return ECNR_OK;
}

/*============================================================================
 * 音频处理API
 *===========================================================================*/

ecnr_error_t ecnr_process_single_mic(ecnr_handle_t handle,
                                      const int16_t *near_end,
                                      const int16_t *far_end,
                                      int16_t *output,
                                      size_t samples) {
    if (handle == NULL || near_end == NULL || output == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    
    if (samples != (size_t)inst->frame_size) {
        return ECNR_ERR_FRAME_SIZE;
    }
    
    inst->state = ECNR_STATE_PROCESSING;
    inst->frame_count++;
    
    /* 转换为浮点 */
    ecnr_convert_s16_to_float(near_end, inst->float_buffer_near, samples);
    
    /* 1. 预处理 (高通滤波 + DC去除) */
    float *current_input = inst->float_buffer_near;
    if (inst->preprocess_enabled && inst->preprocess) {
        preprocess_process(inst->preprocess, current_input, inst->preprocess_output, samples);
        current_input = inst->preprocess_output;
    }
    
    /* 2. AEC处理 */
    if (far_end && inst->aec_enabled) {
        ecnr_convert_s16_to_float(far_end, inst->float_buffer_far, samples);
        aec_core_process(inst->aec, current_input, inst->float_buffer_far,
                         inst->aec_output, samples);
    } else {
        memcpy(inst->aec_output, current_input, sizeof(float) * samples);
    }
    
    /* 3. NS处理 */
    ns_core_process(inst->ns, inst->aec_output, inst->ns_output, samples);
    
    /* 4. VAD检测 */
    bool is_speech = true;
    if (inst->vad_enabled && inst->vad) {
        int vad_result = vad_core_process_float(inst->vad, inst->ns_output, samples);
        is_speech = (vad_result == 1);
        inst->last_vad_result = is_speech;
        inst->last_speech_prob = vad_core_get_speech_probability(inst->vad);
    }
    
    /* 5. AGC处理 (使用VAD结果) */
    if (inst->agc_enabled && inst->agc) {
        agc_core_process_with_vad(inst->agc, inst->ns_output, inst->agc_output, 
                                   samples, inst->last_speech_prob);
    } else {
        memcpy(inst->agc_output, inst->ns_output, sizeof(float) * samples);
    }
    
    /* 6. CNG处理 (静音段用舒适噪声填充) */
    if (inst->cng_enabled && inst->cng) {
        cng_process(inst->cng, inst->agc_output, inst->float_buffer_output, samples, is_speech);
    } else {
        memcpy(inst->float_buffer_output, inst->agc_output, sizeof(float) * samples);
    }
    
    /* 转换为int16 */
    ecnr_convert_float_to_s16(inst->float_buffer_output, output, samples);
    
    /* 更新统计 */
    inst->stats.frame_count = inst->frame_count;
    inst->stats.echo_return_loss_enh = aec_core_get_erle(inst->aec);
    inst->stats.noise_suppression = ns_core_get_suppression(inst->ns);
    inst->stats.double_talk_detected = aec_core_is_double_talk(inst->aec);
    inst->stats.delay_samples = aec_core_get_delay(inst->aec);
    
    return ECNR_OK;
}

ecnr_error_t ecnr_process_dual_mic(ecnr_handle_t handle,
                                    const int16_t *mic0,
                                    const int16_t *mic1,
                                    const int16_t *far_end,
                                    int16_t *output,
                                    size_t samples) {
    if (handle == NULL || mic0 == NULL || mic1 == NULL || output == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    
    if (inst->config.mic_mode != ECNR_MIC_DUAL || inst->bf == NULL) {
        return ECNR_ERR_INVALID_STATE;
    }
    
    if (samples != (size_t)inst->frame_size) {
        return ECNR_ERR_FRAME_SIZE;
    }
    
    inst->state = ECNR_STATE_PROCESSING;
    inst->frame_count++;
    
    /* 转换为浮点 */
    ecnr_convert_s16_to_float(mic0, inst->float_buffer_mic0, samples);
    ecnr_convert_s16_to_float(mic1, inst->float_buffer_mic1, samples);
    
    /* 1. 预处理两个MIC */
    if (inst->preprocess_enabled && inst->preprocess) {
        preprocess_process(inst->preprocess, inst->float_buffer_mic0, inst->float_buffer_mic0, samples);
        preprocess_process(inst->preprocess, inst->float_buffer_mic1, inst->float_buffer_mic1, samples);
    }
    
    /* 2. 波束成形 */
    beamformer_process(inst->bf, inst->float_buffer_mic0, inst->float_buffer_mic1,
                       inst->bf_output, samples);
    
    /* 3. AEC处理 */
    if (far_end && inst->aec_enabled) {
        ecnr_convert_s16_to_float(far_end, inst->float_buffer_far, samples);
        aec_core_process(inst->aec, inst->bf_output, inst->float_buffer_far,
                         inst->aec_output, samples);
    } else {
        memcpy(inst->aec_output, inst->bf_output, sizeof(float) * samples);
    }
    
    /* 4. NS处理 */
    ns_core_process(inst->ns, inst->aec_output, inst->ns_output, samples);
    
    /* 5. VAD检测 */
    bool is_speech = true;
    if (inst->vad_enabled && inst->vad) {
        int vad_result = vad_core_process_float(inst->vad, inst->ns_output, samples);
        is_speech = (vad_result == 1);
        inst->last_vad_result = is_speech;
        inst->last_speech_prob = vad_core_get_speech_probability(inst->vad);
    }
    
    /* 6. AGC处理 (使用VAD结果) */
    if (inst->agc_enabled && inst->agc) {
        agc_core_process_with_vad(inst->agc, inst->ns_output, inst->agc_output,
                                   samples, inst->last_speech_prob);
    } else {
        memcpy(inst->agc_output, inst->ns_output, sizeof(float) * samples);
    }
    
    /* 7. CNG处理 */
    if (inst->cng_enabled && inst->cng) {
        cng_process(inst->cng, inst->agc_output, inst->float_buffer_output, samples, is_speech);
    } else {
        memcpy(inst->float_buffer_output, inst->agc_output, sizeof(float) * samples);
    }
    
    /* 转换为int16 */
    ecnr_convert_float_to_s16(inst->float_buffer_output, output, samples);
    
    /* 更新统计 */
    inst->stats.frame_count = inst->frame_count;
    inst->stats.echo_return_loss_enh = aec_core_get_erle(inst->aec);
    inst->stats.noise_suppression = ns_core_get_suppression(inst->ns);
    inst->stats.double_talk_detected = aec_core_is_double_talk(inst->aec);
    inst->stats.delay_samples = aec_core_get_delay(inst->aec);
    
    return ECNR_OK;
}

ecnr_error_t ecnr_process_single_mic_float(ecnr_handle_t handle,
                                            const float *near_end,
                                            const float *far_end,
                                            float *output,
                                            size_t samples) {
    if (handle == NULL || near_end == NULL || output == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    
    if (samples != (size_t)inst->frame_size) {
        return ECNR_ERR_FRAME_SIZE;
    }
    
    inst->state = ECNR_STATE_PROCESSING;
    inst->frame_count++;
    
    /* 1. 预处理 */
    const float *current_input = near_end;
    if (inst->preprocess_enabled && inst->preprocess) {
        preprocess_process(inst->preprocess, current_input, inst->preprocess_output, samples);
        current_input = inst->preprocess_output;
    }
    
    /* 2. AEC处理 */
    if (far_end && inst->aec_enabled) {
        aec_core_process(inst->aec, current_input, far_end, inst->aec_output, samples);
    } else {
        memcpy(inst->aec_output, current_input, sizeof(float) * samples);
    }
    
    /* 3. NS处理 */
    ns_core_process(inst->ns, inst->aec_output, inst->ns_output, samples);
    
    /* 4. VAD检测 */
    bool is_speech = true;
    if (inst->vad_enabled && inst->vad) {
        int vad_result = vad_core_process_float(inst->vad, inst->ns_output, samples);
        is_speech = (vad_result == 1);
        inst->last_vad_result = is_speech;
        inst->last_speech_prob = vad_core_get_speech_probability(inst->vad);
    }
    
    /* 5. AGC处理 */
    if (inst->agc_enabled && inst->agc) {
        agc_core_process_with_vad(inst->agc, inst->ns_output, inst->agc_output,
                                   samples, inst->last_speech_prob);
    } else {
        memcpy(inst->agc_output, inst->ns_output, sizeof(float) * samples);
    }
    
    /* 6. CNG处理 */
    if (inst->cng_enabled && inst->cng) {
        cng_process(inst->cng, inst->agc_output, output, samples, is_speech);
    } else {
        memcpy(output, inst->agc_output, sizeof(float) * samples);
    }
    
    return ECNR_OK;
}

ecnr_error_t ecnr_process_dual_mic_float(ecnr_handle_t handle,
                                          const float *mic0,
                                          const float *mic1,
                                          const float *far_end,
                                          float *output,
                                          size_t samples) {
    if (handle == NULL || mic0 == NULL || mic1 == NULL || output == NULL) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    
    if (inst->config.mic_mode != ECNR_MIC_DUAL || inst->bf == NULL) {
        return ECNR_ERR_INVALID_STATE;
    }
    
    if (samples != (size_t)inst->frame_size) {
        return ECNR_ERR_FRAME_SIZE;
    }
    
    inst->state = ECNR_STATE_PROCESSING;
    inst->frame_count++;
    
    /* 1. 预处理 (需要临时缓冲区) */
    const float *mic0_proc = mic0;
    const float *mic1_proc = mic1;
    if (inst->preprocess_enabled && inst->preprocess) {
        /* 使用临时缓冲区处理 */
        memcpy(inst->float_buffer_mic0, mic0, sizeof(float) * samples);
        memcpy(inst->float_buffer_mic1, mic1, sizeof(float) * samples);
        preprocess_process(inst->preprocess, inst->float_buffer_mic0, inst->float_buffer_mic0, samples);
        preprocess_process(inst->preprocess, inst->float_buffer_mic1, inst->float_buffer_mic1, samples);
        mic0_proc = inst->float_buffer_mic0;
        mic1_proc = inst->float_buffer_mic1;
    }
    
    /* 2. 波束成形 */
    beamformer_process(inst->bf, mic0_proc, mic1_proc, inst->bf_output, samples);
    
    /* 3. AEC处理 */
    if (far_end && inst->aec_enabled) {
        aec_core_process(inst->aec, inst->bf_output, far_end, inst->aec_output, samples);
    } else {
        memcpy(inst->aec_output, inst->bf_output, sizeof(float) * samples);
    }
    
    /* 4. NS处理 */
    ns_core_process(inst->ns, inst->aec_output, inst->ns_output, samples);
    
    /* 5. VAD检测 */
    bool is_speech = true;
    if (inst->vad_enabled && inst->vad) {
        int vad_result = vad_core_process_float(inst->vad, inst->ns_output, samples);
        is_speech = (vad_result == 1);
        inst->last_vad_result = is_speech;
        inst->last_speech_prob = vad_core_get_speech_probability(inst->vad);
    }
    
    /* 6. AGC处理 */
    if (inst->agc_enabled && inst->agc) {
        agc_core_process_with_vad(inst->agc, inst->ns_output, inst->agc_output,
                                   samples, inst->last_speech_prob);
    } else {
        memcpy(inst->agc_output, inst->ns_output, sizeof(float) * samples);
    }
    
    /* 7. CNG处理 */
    if (inst->cng_enabled && inst->cng) {
        cng_process(inst->cng, inst->agc_output, output, samples, is_speech);
    } else {
        memcpy(output, inst->agc_output, sizeof(float) * samples);
    }
    
    return ECNR_OK;
}

/*============================================================================
 * 运行时控制API
 *===========================================================================*/

ecnr_error_t ecnr_set_ns_level(ecnr_handle_t handle, ecnr_ns_level_t level) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    ns_core_set_level(inst->ns, level);
    inst->config.ns.level = level;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_aec_enable(ecnr_handle_t handle, bool enable) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    inst->aec_enabled = enable;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_aec_mode(ecnr_handle_t handle, ecnr_aec_mode_t mode) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    aec_core_set_mode(inst->aec, mode);
    inst->config.aec.mode = mode;
    inst->aec_enabled = (mode != ECNR_AEC_MODE_OFF);
    return ECNR_OK;
}

ecnr_error_t ecnr_set_bf_angle(ecnr_handle_t handle, float angle_deg) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (inst->bf) {
        beamformer_set_angle(inst->bf, angle_deg);
        inst->config.bf.target_angle_deg = angle_deg;
    }
    return ECNR_OK;
}

ecnr_error_t ecnr_set_agc_enable(ecnr_handle_t handle, bool enable) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    inst->agc_enabled = enable;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_agc_target_level(ecnr_handle_t handle, float target_db) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (inst->agc) {
        agc_core_set_target_level(inst->agc, target_db);
    }
    return ECNR_OK;
}

ecnr_error_t ecnr_set_agc_max_gain(ecnr_handle_t handle, float max_gain_db) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (inst->agc) {
        agc_core_set_max_gain(inst->agc, max_gain_db);
    }
    return ECNR_OK;
}

ecnr_error_t ecnr_set_vad_enable(ecnr_handle_t handle, bool enable) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    inst->vad_enabled = enable;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_vad_mode(ecnr_handle_t handle, int mode) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (inst->vad && mode >= 0 && mode <= 3) {
        vad_core_set_mode(inst->vad, (vad_mode_t)mode);
    }
    return ECNR_OK;
}

ecnr_error_t ecnr_get_vad_result(ecnr_handle_t handle, bool *is_speech, float *probability) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (is_speech) *is_speech = inst->last_vad_result;
    if (probability) *probability = inst->last_speech_prob;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_preprocess_enable(ecnr_handle_t handle, bool enable) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    inst->preprocess_enabled = enable;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_highpass_freq(ecnr_handle_t handle, float freq_hz) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (inst->preprocess) {
        preprocess_set_highpass_freq(inst->preprocess, freq_hz);
    }
    return ECNR_OK;
}

ecnr_error_t ecnr_set_cng_enable(ecnr_handle_t handle, bool enable) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    inst->cng_enabled = enable;
    return ECNR_OK;
}

ecnr_error_t ecnr_set_cng_level(ecnr_handle_t handle, float level_db) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    if (inst->cng) {
        cng_set_level(inst->cng, level_db);
    }
    return ECNR_OK;
}

ecnr_error_t ecnr_set_delay(ecnr_handle_t handle, float delay_ms) {
    if (handle == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    int delay_samples = (int)(delay_ms * inst->config.sample_rate / 1000.0f);
    aec_core_set_delay(inst->aec, delay_samples);
    return ECNR_OK;
}

/*============================================================================
 * 状态查询API
 *===========================================================================*/

ecnr_error_t ecnr_get_stats(ecnr_handle_t handle, ecnr_stats_t *stats) {
    if (handle == NULL || stats == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    *stats = inst->stats;
    return ECNR_OK;
}

ecnr_error_t ecnr_get_config(ecnr_handle_t handle, ecnr_config_t *config) {
    if (handle == NULL || config == NULL) return ECNR_ERR_NULL_POINTER;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    *config = inst->config;
    return ECNR_OK;
}

ecnr_state_t ecnr_get_state(ecnr_handle_t handle) {
    if (handle == NULL) return ECNR_STATE_IDLE;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    return inst->state;
}

size_t ecnr_get_frame_size(ecnr_handle_t handle) {
    if (handle == NULL) return 0;
    ecnr_instance_t *inst = (ecnr_instance_t*)handle;
    return inst->frame_size;
}

/*============================================================================
 * 版本信息API
 *===========================================================================*/

const char* ecnr_get_version_string(void) {
    return ECNR_VERSION_STRING;
}

void ecnr_get_version(int *major, int *minor, int *patch) {
    if (major) *major = ECNR_VERSION_MAJOR;
    if (minor) *minor = ECNR_VERSION_MINOR;
    if (patch) *patch = ECNR_VERSION_PATCH;
}
