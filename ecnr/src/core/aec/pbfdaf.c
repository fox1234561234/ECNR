/**
 * @file pbfdaf.c
 * @brief 分块频域自适应滤波器实现
 * 
 * 采用overlap-save方法和NLMS算法
 */

#include "pbfdaf.h"
#include "../common/filter.h"
#include <string.h>
#include <math.h>

/*============================================================================
 * PBFDAF内部结构
 *===========================================================================*/
struct pbfdaf {
    int frame_size;         /* 帧大小 */
    int fft_size;           /* FFT大小 (2*frame_size) */
    int num_bins;           /* 频点数 */
    int num_partitions;     /* 分区数 */
    int filter_length;      /* 滤波器总长度 */
    
    /* FFT */
    ecnr_fft_state_t *fft;
    
    /* 滤波器系数 (频域, 每个分区一组) */
    ecnr_complex_t **H;     /* H[partition][bin] */
    
    /* 参考信号频域历史 */
    ecnr_complex_t **X_history; /* X_history[partition][bin] */
    int history_index;      /* 当前历史索引 */
    
    /* 工作缓冲区 */
    float *input_buffer;        /* 输入缓冲 (overlap-save) */
    float *output_buffer;       /* 输出缓冲 */
    float *echo_estimate;       /* 回声估计 (时域) */
    ecnr_complex_t *X;          /* 当前参考信号频域 */
    ecnr_complex_t *Y;          /* 回声估计频域 */
    ecnr_complex_t *E;          /* 误差信号频域 */
    ecnr_complex_t *phi;        /* 用于更新的临时变量 */
    float *x_power;             /* 参考信号功率 */
    
    /* 参数 */
    float mu;               /* 步长因子 */
    
    /* 统计 */
    float capture_energy;
    float error_energy;
    float erle;
};

/*============================================================================
 * 内部函数
 *===========================================================================*/

/**
 * @brief 计算频域卷积并累加
 */
static void freq_domain_filter(pbfdaf_t *pf, ecnr_complex_t *output) {
    /* 清零输出 */
    ecnr_memzero(output, sizeof(ecnr_complex_t) * pf->num_bins);
    
    /* 对每个分区进行频域卷积累加 */
    for (int p = 0; p < pf->num_partitions; p++) {
        int hist_idx = (pf->history_index - p + pf->num_partitions) % pf->num_partitions;
        
        for (int k = 0; k < pf->num_bins; k++) {
            /* Y[k] += H[p][k] * X_history[hist_idx][k] */
            ecnr_complex_t prod = ecnr_complex_mul(pf->H[p][k], pf->X_history[hist_idx][k]);
            output[k].re += prod.re;
            output[k].im += prod.im;
        }
    }
}

/**
 * @brief 计算参考信号功率谱 (用于NLMS归一化)
 */
static void compute_power_spectrum(pbfdaf_t *pf) {
    ecnr_memzero(pf->x_power, sizeof(float) * pf->num_bins);
    
    /* 累加所有分区的功率 */
    for (int p = 0; p < pf->num_partitions; p++) {
        for (int k = 0; k < pf->num_bins; k++) {
            pf->x_power[k] += ecnr_complex_mag_sq(pf->X_history[p][k]);
        }
    }
}

/**
 * @brief NLMS系数更新
 */
static void update_coefficients(pbfdaf_t *pf) {
    float mu = pf->mu;
    
    /* 对每个分区更新系数 */
    for (int p = 0; p < pf->num_partitions; p++) {
        int hist_idx = (pf->history_index - p + pf->num_partitions) % pf->num_partitions;
        
        for (int k = 0; k < pf->num_bins; k++) {
            /* 计算更新步长: mu * E[k] * conj(X[k]) / (power + reg) */
            float norm = pf->x_power[k] + PBFDAF_REG_FACTOR;
            float scale = mu / norm;
            
            /* conj(X) * E */
            ecnr_complex_t x_conj = ecnr_complex_conj(pf->X_history[hist_idx][k]);
            ecnr_complex_t grad = ecnr_complex_mul(x_conj, pf->E[k]);
            
            /* 更新: H = H + scale * grad */
            pf->H[p][k].re += scale * grad.re;
            pf->H[p][k].im += scale * grad.im;
        }
    }
}

/**
 * @brief 应用约束 (保持滤波器因果性)
 */
static void apply_constraint(pbfdaf_t *pf) {
    /* 对每个分区的滤波器系数进行约束 */
    for (int p = 0; p < pf->num_partitions; p++) {
        /* 转换到时域 */
        ecnr_fft_inverse(pf->fft, pf->H[p], pf->output_buffer);
        
        /* 保留前半部分，后半部分置零 (因果约束) */
        ecnr_memzero(pf->output_buffer + pf->frame_size, 
                     sizeof(float) * pf->frame_size);
        
        /* 转回频域 */
        ecnr_fft_forward(pf->fft, pf->output_buffer, pf->H[p]);
    }
}

/*============================================================================
 * 公共接口实现
 *===========================================================================*/

pbfdaf_t* pbfdaf_create(int frame_size, int num_partitions) {
    if (frame_size <= 0 || num_partitions <= 0) {
        return NULL;
    }
    
    pbfdaf_t *pf = (pbfdaf_t*)ecnr_calloc(1, sizeof(pbfdaf_t));
    if (pf == NULL) return NULL;
    
    pf->frame_size = frame_size;
    pf->fft_size = frame_size * 2;
    pf->num_bins = pf->fft_size / 2 + 1;
    pf->num_partitions = num_partitions;
    pf->filter_length = frame_size * num_partitions;
    pf->mu = PBFDAF_DEFAULT_MU;
    
    /* 创建FFT */
    pf->fft = ecnr_fft_create(pf->fft_size);
    if (pf->fft == NULL) goto error;
    
    /* 分配滤波器系数数组 */
    pf->H = (ecnr_complex_t**)ecnr_calloc(num_partitions, sizeof(ecnr_complex_t*));
    pf->X_history = (ecnr_complex_t**)ecnr_calloc(num_partitions, sizeof(ecnr_complex_t*));
    if (!pf->H || !pf->X_history) goto error;
    
    for (int p = 0; p < num_partitions; p++) {
        pf->H[p] = (ecnr_complex_t*)ecnr_aligned_malloc(
            sizeof(ecnr_complex_t) * pf->num_bins, ECNR_ALIGN_SIZE);
        pf->X_history[p] = (ecnr_complex_t*)ecnr_aligned_malloc(
            sizeof(ecnr_complex_t) * pf->num_bins, ECNR_ALIGN_SIZE);
        if (!pf->H[p] || !pf->X_history[p]) goto error;
    }
    
    /* 分配工作缓冲区 */
    pf->input_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * pf->fft_size, ECNR_ALIGN_SIZE);
    pf->output_buffer = (float*)ecnr_aligned_malloc(
        sizeof(float) * pf->fft_size, ECNR_ALIGN_SIZE);
    pf->echo_estimate = (float*)ecnr_aligned_malloc(
        sizeof(float) * frame_size, ECNR_ALIGN_SIZE);
    pf->X = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * pf->num_bins, ECNR_ALIGN_SIZE);
    pf->Y = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * pf->num_bins, ECNR_ALIGN_SIZE);
    pf->E = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * pf->num_bins, ECNR_ALIGN_SIZE);
    pf->phi = (ecnr_complex_t*)ecnr_aligned_malloc(
        sizeof(ecnr_complex_t) * pf->num_bins, ECNR_ALIGN_SIZE);
    pf->x_power = (float*)ecnr_aligned_malloc(
        sizeof(float) * pf->num_bins, ECNR_ALIGN_SIZE);
    
    if (!pf->input_buffer || !pf->output_buffer || !pf->echo_estimate ||
        !pf->X || !pf->Y || !pf->E || !pf->phi || !pf->x_power) {
        goto error;
    }
    
    pbfdaf_reset(pf);
    return pf;
    
error:
    pbfdaf_destroy(pf);
    return NULL;
}

void pbfdaf_destroy(pbfdaf_t *pf) {
    if (pf == NULL) return;
    
    if (pf->fft) ecnr_fft_destroy(pf->fft);
    
    if (pf->H) {
        for (int p = 0; p < pf->num_partitions; p++) {
            if (pf->H[p]) ecnr_aligned_free(pf->H[p]);
        }
        ecnr_free(pf->H);
    }
    
    if (pf->X_history) {
        for (int p = 0; p < pf->num_partitions; p++) {
            if (pf->X_history[p]) ecnr_aligned_free(pf->X_history[p]);
        }
        ecnr_free(pf->X_history);
    }
    
    if (pf->input_buffer) ecnr_aligned_free(pf->input_buffer);
    if (pf->output_buffer) ecnr_aligned_free(pf->output_buffer);
    if (pf->echo_estimate) ecnr_aligned_free(pf->echo_estimate);
    if (pf->X) ecnr_aligned_free(pf->X);
    if (pf->Y) ecnr_aligned_free(pf->Y);
    if (pf->E) ecnr_aligned_free(pf->E);
    if (pf->phi) ecnr_aligned_free(pf->phi);
    if (pf->x_power) ecnr_aligned_free(pf->x_power);
    
    ecnr_free(pf);
}

void pbfdaf_reset(pbfdaf_t *pf) {
    if (pf == NULL) return;
    
    /* 清零滤波器系数 */
    for (int p = 0; p < pf->num_partitions; p++) {
        ecnr_memzero(pf->H[p], sizeof(ecnr_complex_t) * pf->num_bins);
        ecnr_memzero(pf->X_history[p], sizeof(ecnr_complex_t) * pf->num_bins);
    }
    
    pf->history_index = 0;
    
    ecnr_memzero(pf->input_buffer, sizeof(float) * pf->fft_size);
    ecnr_memzero(pf->output_buffer, sizeof(float) * pf->fft_size);
    ecnr_memzero(pf->echo_estimate, sizeof(float) * pf->frame_size);
    
    pf->capture_energy = 0.0f;
    pf->error_energy = 0.0f;
    pf->erle = 0.0f;
}

void pbfdaf_process(pbfdaf_t *pf,
                    const float *capture,
                    const float *render,
                    float *output,
                    bool adapt_enable) {
    if (pf == NULL || capture == NULL || render == NULL || output == NULL) {
        return;
    }
    
    int N = pf->frame_size;
    
    /* 1. 准备输入缓冲 (overlap-save) */
    /* 前半部分保留上一帧的后半部分，后半部分是新数据 */
    memmove(pf->input_buffer, pf->input_buffer + N, sizeof(float) * N);
    memcpy(pf->input_buffer + N, render, sizeof(float) * N);
    
    /* 2. 对参考信号进行FFT */
    ecnr_fft_forward(pf->fft, pf->input_buffer, pf->X);
    
    /* 3. 存储到历史缓冲区 */
    pf->history_index = (pf->history_index + 1) % pf->num_partitions;
    memcpy(pf->X_history[pf->history_index], pf->X, 
           sizeof(ecnr_complex_t) * pf->num_bins);
    
    /* 4. 频域滤波 */
    freq_domain_filter(pf, pf->Y);
    
    /* 5. IFFT得到回声估计 */
    ecnr_fft_inverse(pf->fft, pf->Y, pf->output_buffer);
    
    /* 6. 提取后半部分作为回声估计 (overlap-save) */
    memcpy(pf->echo_estimate, pf->output_buffer + N, sizeof(float) * N);
    
    /* 7. 计算误差信号: e = d - y */
    pf->capture_energy = 0.0f;
    pf->error_energy = 0.0f;
    
    for (int i = 0; i < N; i++) {
        output[i] = capture[i] - pf->echo_estimate[i];
        pf->capture_energy += capture[i] * capture[i];
        pf->error_energy += output[i] * output[i];
    }
    
    /* 8. 计算ERLE */
    if (pf->error_energy > 1e-10f) {
        pf->erle = 10.0f * log10f(pf->capture_energy / pf->error_energy + 1e-10f);
    }
    
    /* 9. 如果允许自适应，更新系数 */
    if (adapt_enable) {
        /* 准备误差信号的FFT缓冲 */
        ecnr_memzero(pf->output_buffer, sizeof(float) * N);
        memcpy(pf->output_buffer + N, output, sizeof(float) * N);
        
        /* FFT得到误差频谱 */
        ecnr_fft_forward(pf->fft, pf->output_buffer, pf->E);
        
        /* 计算功率谱 */
        compute_power_spectrum(pf);
        
        /* NLMS更新 */
        update_coefficients(pf);
        
        /* 每隔一段时间应用约束 */
        static int constraint_counter = 0;
        if (++constraint_counter >= 10) {
            apply_constraint(pf);
            constraint_counter = 0;
        }
    }
}

void pbfdaf_filter_only(pbfdaf_t *pf,
                        const float *capture,
                        const float *render,
                        float *output) {
    pbfdaf_process(pf, capture, render, output, false);
}

void pbfdaf_get_echo_estimate(pbfdaf_t *pf, float *echo_est) {
    if (pf == NULL || echo_est == NULL) return;
    memcpy(echo_est, pf->echo_estimate, sizeof(float) * pf->frame_size);
}

void pbfdaf_set_mu(pbfdaf_t *pf, float mu) {
    if (pf == NULL) return;
    pf->mu = ecnr_clampf(mu, PBFDAF_MIN_MU, PBFDAF_MAX_MU);
}

float pbfdaf_get_mu(const pbfdaf_t *pf) {
    return pf ? pf->mu : 0.0f;
}

int pbfdaf_get_filter_length(const pbfdaf_t *pf) {
    return pf ? pf->filter_length : 0;
}

float pbfdaf_get_erle(const pbfdaf_t *pf) {
    return pf ? pf->erle : 0.0f;
}

float pbfdaf_get_filter_energy(const pbfdaf_t *pf) {
    if (pf == NULL) return 0.0f;
    
    float energy = 0.0f;
    for (int p = 0; p < pf->num_partitions; p++) {
        for (int k = 0; k < pf->num_bins; k++) {
            energy += ecnr_complex_mag_sq(pf->H[p][k]);
        }
    }
    return energy;
}
