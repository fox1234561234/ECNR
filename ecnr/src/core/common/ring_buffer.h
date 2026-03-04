/**
 * @file ring_buffer.h
 * @brief 环形缓冲区接口定义
 * 
 * 用于音频数据的缓存和延迟管理
 */

#ifndef ECNR_RING_BUFFER_H
#define ECNR_RING_BUFFER_H

#include "../platform/platform.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 环形缓冲区结构
 *===========================================================================*/
typedef struct {
    float *buffer;          /* 缓冲区数据 */
    size_t capacity;        /* 容量 (采样点数) */
    size_t read_pos;        /* 读指针 */
    size_t write_pos;       /* 写指针 */
    size_t count;           /* 当前数据量 */
} ecnr_ring_buffer_t;

/*============================================================================
 * 接口函数
 *===========================================================================*/

/**
 * @brief 创建环形缓冲区
 * @param capacity 容量 (采样点数)
 * @return 缓冲区指针, 失败返回NULL
 */
ecnr_ring_buffer_t* ecnr_ring_buffer_create(size_t capacity);

/**
 * @brief 销毁环形缓冲区
 */
void ecnr_ring_buffer_destroy(ecnr_ring_buffer_t *rb);

/**
 * @brief 重置缓冲区
 */
void ecnr_ring_buffer_reset(ecnr_ring_buffer_t *rb);

/**
 * @brief 写入数据
 * @param rb        缓冲区指针
 * @param data      输入数据
 * @param samples   采样点数
 * @return 实际写入的采样点数
 */
size_t ecnr_ring_buffer_write(ecnr_ring_buffer_t *rb, 
                              const float *data, 
                              size_t samples);

/**
 * @brief 读取数据
 * @param rb        缓冲区指针
 * @param data      输出数据
 * @param samples   采样点数
 * @return 实际读取的采样点数
 */
size_t ecnr_ring_buffer_read(ecnr_ring_buffer_t *rb,
                             float *data,
                             size_t samples);

/**
 * @brief 读取数据但不移动读指针
 * @param rb        缓冲区指针
 * @param data      输出数据
 * @param samples   采样点数
 * @param offset    偏移量 (从读指针开始)
 * @return 实际读取的采样点数
 */
size_t ecnr_ring_buffer_peek(ecnr_ring_buffer_t *rb,
                             float *data,
                             size_t samples,
                             size_t offset);

/**
 * @brief 跳过数据 (移动读指针)
 * @param rb        缓冲区指针
 * @param samples   跳过的采样点数
 * @return 实际跳过的采样点数
 */
size_t ecnr_ring_buffer_skip(ecnr_ring_buffer_t *rb, size_t samples);

/**
 * @brief 获取可读数据量
 */
static inline size_t ecnr_ring_buffer_available(const ecnr_ring_buffer_t *rb) {
    return rb ? rb->count : 0;
}

/**
 * @brief 获取可写空间
 */
static inline size_t ecnr_ring_buffer_space(const ecnr_ring_buffer_t *rb) {
    return rb ? rb->capacity - rb->count : 0;
}

/**
 * @brief 检查缓冲区是否为空
 */
static inline bool ecnr_ring_buffer_is_empty(const ecnr_ring_buffer_t *rb) {
    return rb ? rb->count == 0 : true;
}

/**
 * @brief 检查缓冲区是否已满
 */
static inline bool ecnr_ring_buffer_is_full(const ecnr_ring_buffer_t *rb) {
    return rb ? rb->count == rb->capacity : true;
}

/*============================================================================
 * 带延迟的环形缓冲区 (用于AEC参考信号对齐)
 *===========================================================================*/
typedef struct {
    ecnr_ring_buffer_t *buffer;
    size_t delay_samples;   /* 固定延迟 */
} ecnr_delay_buffer_t;

/**
 * @brief 创建带延迟的缓冲区
 * @param max_delay_samples 最大延迟 (采样点数)
 * @param delay_samples     初始延迟 (采样点数)
 * @return 缓冲区指针
 */
ecnr_delay_buffer_t* ecnr_delay_buffer_create(size_t max_delay_samples,
                                               size_t delay_samples);

/**
 * @brief 销毁带延迟的缓冲区
 */
void ecnr_delay_buffer_destroy(ecnr_delay_buffer_t *db);

/**
 * @brief 处理带延迟的数据
 * @param db        缓冲区指针
 * @param input     输入数据
 * @param output    输出数据 (延迟后)
 * @param samples   采样点数
 */
void ecnr_delay_buffer_process(ecnr_delay_buffer_t *db,
                               const float *input,
                               float *output,
                               size_t samples);

/**
 * @brief 设置延迟
 * @param db            缓冲区指针
 * @param delay_samples 新的延迟 (采样点数)
 */
void ecnr_delay_buffer_set_delay(ecnr_delay_buffer_t *db, size_t delay_samples);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_RING_BUFFER_H */
