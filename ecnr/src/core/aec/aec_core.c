/**
 * @file aec_core.c
 * @brief AEC核心模块实现
 * 
 * 整合所有AEC子模块的处理流程
 */

#include "aec_core.h"
#include "delay_estimator.h"
#include "pbfdaf.h"
#include "dtd.h"
#include "residual_suppressor.h"
#include "../common/ring_buffer.h"
#include "../common/filter.h"
#include <string.h>

/*============================================================================
 * 内部常量
 *===========================================================================*/
#define DEFAULT_NUM_PARTITIONS  15      /* 默认分区数 (决定滤波器长度) */
#define CONVERGENCE_THRESHOLD   15.0f   /* ERLE收敛阈值 (dB) */
#define CONVERGENCE_FRAMES      50      /* 收敛判定帧数 */

/*============================================================================
 * AEC核心内部结构
 *===========================================================================*/
struct aec_core {
    /* 基本参数 */
    int sample_rate;
    int frame_size;
    ecnr_aec_config_t config;
    
    /* 子模块 */
    delay_estimator_t *delay_est;
    pbfdaf_t *adaptive_filter;
    dtd_detector_t *dtd;
    residual_suppressor_t *res_suppressor;
    
    /* 延迟缓冲 */
    ecnr_delay_buffer_t *far_end_delay_buffer;
    
    /* 预处理滤波器 */
    ecnr_biquad_t hp_filter_near;
    ecnr_biquad_t hp_filter_far;
    
    /* 工作缓冲区 */
    float *near_end_filtered;
    float *far_end_filtered;
    float *far_end_delayed;
    float *linear_output;
    float *echo_estimate;
    
    /* 状态 */
    ecnr_aec_mode_t mode;
    ecnr_state_t state;
    bool nlp_enabled;
    bool enabled;
    
    /* 统计 */
    float erle;
    int convergence_count;
    uint32_t frame_count;
};

/*============================================================================
 * 内部函数
 *===========================================================================*/

/**
 * @brief 根据配置计算分区数
 */
static int calc_num_partitions(int sample_rate, int frame_size, int echo_tail_ms) {
    int echo_tail_samples = (sample_rate * echo_tail_ms) / 1000;
    int num_partitions = (echo_tail_samples + frame_size - 1) / frame_size;
    return (num_partitions < 5) ? 5 : (num_partitions > 30) ? 30 : num_partitions;
}

/**
 * @brief 更新状态
 */
static void update_state(aec_core_t *aec) {
    if (aec->erle > CONVERGENCE_THRESHOLD) {
        aec->convergence_count++;
        if (aec->convergence_count > CONVERGENCE_FRAMES) {
            aec->state = ECNR_STATE_CONVERGED;
        }
    } else {
        aec->convergence_count = 0;
        aec->state = ECNR_STATE_PROCESSING;
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

aec_core_t* aec_core_create(int sample_rate,
                             int frame_size,
                             const ecnr_aec_config_t *config) {
    aec_core_t *aec = (aec_core_t*)ecnr_calloc(1, sizeof(aec_core_t));
    if (aec == NULL) return NULL;
    
    aec->sample_rate = sample_rate;
    aec->frame_size = frame_size;
    aec->enabled = true;
    aec->nlp_enabled = true;
    aec->state = ECNR_STATE_IDLE;
    
    /* 复制配置 */
    if (config) {
        aec->config = *config;
    } else {
        /* 使用默认配置 */
        aec->config.echo_tail_ms = 150;
        aec->config.mode = ECNR_AEC_MODE_MODERATE;
        aec->config.enable_nlp = true;
        aec->config.enable_delay_agnostic = true;
        aec->config.initial_delay_ms = 0.0f;
    }
    aec->mode = aec->config.mode;
    aec->nlp_enabled = aec->config.enable_nlp;
    
    /* 计算分区数 */
    int num_partitions = calc_num_partitions(sample_rate, frame_size, 
                                              aec->config.echo_tail_ms);
    
    /* 创建延迟估计器 */
    if (aec->config.enable_delay_agnostic) {
        aec->delay_est = delay_estimator_create(sample_rate, frame_size, 
                                                 DELAY_EST_MAX_DELAY_MS);
        if (aec->delay_est == NULL) goto error;
    }
    
    /* 创建自适应滤波器 */
    aec->adaptive_filter = pbfdaf_create(frame_size, num_partitions);
    if (aec->adaptive_filter == NULL) goto error;
    
    /* 创建双讲检测器 */
    aec->dtd = dtd_create(frame_size, sample_rate);
    if (aec->dtd == NULL) goto error;
    
    /* 创建残余抑制器 */
    aec->res_suppressor = residual_suppressor_create(frame_size, sample_rate);
    if (aec->res_suppressor == NULL) goto error;
    
    /* 创建延迟缓冲区 */
    int max_delay_samples = (sample_rate * DELAY_EST_MAX_DELAY_MS) / 1000;
    int initial_delay = (int)(sample_rate * aec->config.initial_delay_ms / 1000);
    aec->far_end_delay_buffer = ecnr_delay_buffer_create(max_delay_samples, initial_delay);
    if (aec->far_end_delay_buffer == NULL) goto error;
    
    /* 初始化高通滤波器 */
    ecnr_biquad_highpass_init(&aec->hp_filter_near, 80.0f, (float)sample_rate);
    ecnr_biquad_highpass_init(&aec->hp_filter_far, 80.0f, (float)sample_rate);
    
    /* 分配工作缓冲区 */
    aec->near_end_filtered = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    aec->far_end_filtered = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    aec->far_end_delayed = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    aec->linear_output = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    aec->echo_estimate = (float*)ecnr_aligned_malloc(sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    
    if (!aec->near_end_filtered || !aec->far_end_filtered || !aec->far_end_delayed ||
        !aec->linear_output || !aec->echo_estimate) {
        goto error;
    }
    
    /* 设置残余抑制等级 */
    int res_level = (aec->mode == ECNR_AEC_MODE_HIGH) ? 3 :
                    (aec->mode == ECNR_AEC_MODE_MODERATE) ? 2 : 1;
    residual_suppressor_set_level(aec->res_suppressor, res_level);
    
    return aec;
    
error:
    aec_core_destroy(aec);
    return NULL;
}

void aec_core_destroy(aec_core_t *aec) {
    if (aec == NULL) return;
    
    if (aec->delay_est) delay_estimator_destroy(aec->delay_est);
    if (aec->adaptive_filter) pbfdaf_destroy(aec->adaptive_filter);
    if (aec->dtd) dtd_destroy(aec->dtd);
    if (aec->res_suppressor) residual_suppressor_destroy(aec->res_suppressor);
    if (aec->far_end_delay_buffer) ecnr_delay_buffer_destroy(aec->far_end_delay_buffer);
    
    if (aec->near_end_filtered) ecnr_aligned_free(aec->near_end_filtered);
    if (aec->far_end_filtered) ecnr_aligned_free(aec->far_end_filtered);
    if (aec->far_end_delayed) ecnr_aligned_free(aec->far_end_delayed);
    if (aec->linear_output) ecnr_aligned_free(aec->linear_output);
    if (aec->echo_estimate) ecnr_aligned_free(aec->echo_estimate);
    
    ecnr_free(aec);
}

void aec_core_reset(aec_core_t *aec) {
    if (aec == NULL) return;
    
    if (aec->delay_est) delay_estimator_reset(aec->delay_est);
    if (aec->adaptive_filter) pbfdaf_reset(aec->adaptive_filter);
    if (aec->dtd) dtd_reset(aec->dtd);
    if (aec->res_suppressor) residual_suppressor_reset(aec->res_suppressor);
    
    ecnr_biquad_reset(&aec->hp_filter_near);
    ecnr_biquad_reset(&aec->hp_filter_far);
    
    aec->erle = 0.0f;
    aec->convergence_count = 0;
    aec->frame_count = 0;
    aec->state = ECNR_STATE_IDLE;
}

void aec_core_process(aec_core_t *aec,
                      const float *near_end,
                      const float *far_end,
                      float *output,
                      int samples) {
    if (aec == NULL || near_end == NULL || output == NULL) {
        return;
    }
    
    /* 如果AEC关闭或无远端信号，直接复制 */
    if (!aec->enabled || aec->mode == ECNR_AEC_MODE_OFF || far_end == NULL) {
        memcpy(output, near_end, sizeof(float) * samples);
        return;
    }
    
    aec->frame_count++;
    aec->state = ECNR_STATE_PROCESSING;
    
    /* 1. 高通滤波 (去除DC和低频干扰) */
    ecnr_biquad_process(&aec->hp_filter_near, near_end, aec->near_end_filtered, samples);
    ecnr_biquad_process(&aec->hp_filter_far, far_end, aec->far_end_filtered, samples);
    
    /* 2. 延迟估计和对齐 */
    if (aec->delay_est) {
        delay_estimator_process(aec->delay_est, 
                                aec->near_end_filtered, 
                                aec->far_end_filtered, 
                                samples);
        
        int delay = delay_estimator_get_delay(aec->delay_est);
        ecnr_delay_buffer_set_delay(aec->far_end_delay_buffer, delay);
    }
    
    /* 应用延迟 */
    ecnr_delay_buffer_process(aec->far_end_delay_buffer,
                              aec->far_end_filtered,
                              aec->far_end_delayed,
                              samples);
    
    /* 3. 双讲检测 */
    bool double_talk = dtd_detect(aec->dtd,
                                   aec->near_end_filtered,
                                   aec->far_end_delayed,
                                   NULL,
                                   samples);
    
    /* 4. 线性自适应滤波 */
    bool adapt_enable = !double_talk;
    
    /* 根据模式调整步长 */
    float mu = (aec->mode == ECNR_AEC_MODE_HIGH) ? 0.7f :
               (aec->mode == ECNR_AEC_MODE_MODERATE) ? 0.5f : 0.3f;
    pbfdaf_set_mu(aec->adaptive_filter, mu);
    
    pbfdaf_process(aec->adaptive_filter,
                   aec->near_end_filtered,
                   aec->far_end_delayed,
                   aec->linear_output,
                   adapt_enable);
    
    /* 获取回声估计 */
    pbfdaf_get_echo_estimate(aec->adaptive_filter, aec->echo_estimate);
    
    /* 更新ERLE */
    aec->erle = pbfdaf_get_erle(aec->adaptive_filter);
    
    /* 5. 非线性处理 (残余回声抑制) */
    if (aec->nlp_enabled) {
        residual_suppressor_process(aec->res_suppressor,
                                     aec->linear_output,
                                     aec->echo_estimate,
                                     aec->far_end_delayed,
                                     output,
                                     samples,
                                     aec->erle);
    } else {
        memcpy(output, aec->linear_output, sizeof(float) * samples);
    }
    
    /* 更新状态 */
    update_state(aec);
}

void aec_core_set_mode(aec_core_t *aec, ecnr_aec_mode_t mode) {
    if (aec == NULL) return;
    
    aec->mode = mode;
    aec->enabled = (mode != ECNR_AEC_MODE_OFF);
    
    int res_level = (mode == ECNR_AEC_MODE_HIGH) ? 3 :
                    (mode == ECNR_AEC_MODE_MODERATE) ? 2 : 1;
    residual_suppressor_set_level(aec->res_suppressor, res_level);
}

void aec_core_set_nlp_enable(aec_core_t *aec, bool enable) {
    if (aec) {
        aec->nlp_enabled = enable;
    }
}

void aec_core_set_delay(aec_core_t *aec, int delay_samples) {
    if (aec == NULL) return;
    
    if (aec->delay_est) {
        delay_estimator_set_delay(aec->delay_est, delay_samples);
    }
    ecnr_delay_buffer_set_delay(aec->far_end_delay_buffer, delay_samples);
}

int aec_core_get_delay(const aec_core_t *aec) {
    if (aec == NULL || aec->delay_est == NULL) return 0;
    return delay_estimator_get_delay(aec->delay_est);
}

float aec_core_get_erle(const aec_core_t *aec) {
    return aec ? aec->erle : 0.0f;
}

bool aec_core_is_double_talk(const aec_core_t *aec) {
    return aec ? dtd_is_double_talk(aec->dtd) : false;
}

ecnr_state_t aec_core_get_state(const aec_core_t *aec) {
    return aec ? aec->state : ECNR_STATE_IDLE;
}
