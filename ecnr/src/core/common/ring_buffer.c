/**
 * @file ring_buffer.c
 * @brief 环形缓冲区实现
 */

#include "ring_buffer.h"
#include <string.h>

/*============================================================================
 * 环形缓冲区实现
 *===========================================================================*/

ecnr_ring_buffer_t* ecnr_ring_buffer_create(size_t capacity) {
    if (capacity == 0) {
        return NULL;
    }
    
    ecnr_ring_buffer_t *rb = (ecnr_ring_buffer_t*)ecnr_calloc(1, sizeof(ecnr_ring_buffer_t));
    if (rb == NULL) {
        return NULL;
    }
    
    rb->buffer = (float*)ecnr_aligned_malloc(sizeof(float) * capacity, ECNR_ALIGN_SIZE);
    if (rb->buffer == NULL) {
        ecnr_free(rb);
        return NULL;
    }
    
    rb->capacity = capacity;
    rb->read_pos = 0;
    rb->write_pos = 0;
    rb->count = 0;
    
    ecnr_memzero(rb->buffer, sizeof(float) * capacity);
    
    return rb;
}

void ecnr_ring_buffer_destroy(ecnr_ring_buffer_t *rb) {
    if (rb == NULL) {
        return;
    }
    
    if (rb->buffer) {
        ecnr_aligned_free(rb->buffer);
    }
    ecnr_free(rb);
}

void ecnr_ring_buffer_reset(ecnr_ring_buffer_t *rb) {
    if (rb == NULL) {
        return;
    }
    
    rb->read_pos = 0;
    rb->write_pos = 0;
    rb->count = 0;
    ecnr_memzero(rb->buffer, sizeof(float) * rb->capacity);
}

size_t ecnr_ring_buffer_write(ecnr_ring_buffer_t *rb,
                              const float *data,
                              size_t samples) {
    if (rb == NULL || data == NULL || samples == 0) {
        return 0;
    }
    
    /* 限制写入量 */
    size_t space = rb->capacity - rb->count;
    size_t to_write = (samples < space) ? samples : space;
    
    if (to_write == 0) {
        return 0;
    }
    
    /* 计算到末尾的空间 */
    size_t end_space = rb->capacity - rb->write_pos;
    
    if (to_write <= end_space) {
        /* 不需要绕回 */
        memcpy(rb->buffer + rb->write_pos, data, sizeof(float) * to_write);
        rb->write_pos += to_write;
        if (rb->write_pos >= rb->capacity) {
            rb->write_pos = 0;
        }
    } else {
        /* 需要绕回 */
        memcpy(rb->buffer + rb->write_pos, data, sizeof(float) * end_space);
        memcpy(rb->buffer, data + end_space, sizeof(float) * (to_write - end_space));
        rb->write_pos = to_write - end_space;
    }
    
    rb->count += to_write;
    return to_write;
}

size_t ecnr_ring_buffer_read(ecnr_ring_buffer_t *rb,
                             float *data,
                             size_t samples) {
    if (rb == NULL || data == NULL || samples == 0) {
        return 0;
    }
    
    /* 限制读取量 */
    size_t to_read = (samples < rb->count) ? samples : rb->count;
    
    if (to_read == 0) {
        return 0;
    }
    
    /* 计算到末尾的数据量 */
    size_t end_data = rb->capacity - rb->read_pos;
    
    if (to_read <= end_data) {
        /* 不需要绕回 */
        memcpy(data, rb->buffer + rb->read_pos, sizeof(float) * to_read);
        rb->read_pos += to_read;
        if (rb->read_pos >= rb->capacity) {
            rb->read_pos = 0;
        }
    } else {
        /* 需要绕回 */
        memcpy(data, rb->buffer + rb->read_pos, sizeof(float) * end_data);
        memcpy(data + end_data, rb->buffer, sizeof(float) * (to_read - end_data));
        rb->read_pos = to_read - end_data;
    }
    
    rb->count -= to_read;
    return to_read;
}

size_t ecnr_ring_buffer_peek(ecnr_ring_buffer_t *rb,
                             float *data,
                             size_t samples,
                             size_t offset) {
    if (rb == NULL || data == NULL || samples == 0) {
        return 0;
    }
    
    /* 检查偏移是否有效 */
    if (offset >= rb->count) {
        return 0;
    }
    
    /* 限制读取量 */
    size_t available = rb->count - offset;
    size_t to_read = (samples < available) ? samples : available;
    
    /* 计算实际读取位置 */
    size_t read_pos = (rb->read_pos + offset) % rb->capacity;
    
    /* 计算到末尾的数据量 */
    size_t end_data = rb->capacity - read_pos;
    
    if (to_read <= end_data) {
        memcpy(data, rb->buffer + read_pos, sizeof(float) * to_read);
    } else {
        memcpy(data, rb->buffer + read_pos, sizeof(float) * end_data);
        memcpy(data + end_data, rb->buffer, sizeof(float) * (to_read - end_data));
    }
    
    return to_read;
}

size_t ecnr_ring_buffer_skip(ecnr_ring_buffer_t *rb, size_t samples) {
    if (rb == NULL || samples == 0) {
        return 0;
    }
    
    size_t to_skip = (samples < rb->count) ? samples : rb->count;
    
    rb->read_pos = (rb->read_pos + to_skip) % rb->capacity;
    rb->count -= to_skip;
    
    return to_skip;
}

/*============================================================================
 * 带延迟的缓冲区实现
 *===========================================================================*/

ecnr_delay_buffer_t* ecnr_delay_buffer_create(size_t max_delay_samples,
                                               size_t delay_samples) {
    ecnr_delay_buffer_t *db = (ecnr_delay_buffer_t*)ecnr_calloc(1, sizeof(ecnr_delay_buffer_t));
    if (db == NULL) {
        return NULL;
    }
    
    /* 创建底层环形缓冲区，容量为最大延迟 + 一帧余量 */
    db->buffer = ecnr_ring_buffer_create(max_delay_samples + 1024);
    if (db->buffer == NULL) {
        ecnr_free(db);
        return NULL;
    }
    
    db->delay_samples = delay_samples;
    
    /* 预填充延迟 */
    if (delay_samples > 0) {
        float *zeros = (float*)ecnr_calloc(delay_samples, sizeof(float));
        if (zeros) {
            ecnr_ring_buffer_write(db->buffer, zeros, delay_samples);
            ecnr_free(zeros);
        }
    }
    
    return db;
}

void ecnr_delay_buffer_destroy(ecnr_delay_buffer_t *db) {
    if (db == NULL) {
        return;
    }
    
    if (db->buffer) {
        ecnr_ring_buffer_destroy(db->buffer);
    }
    ecnr_free(db);
}

void ecnr_delay_buffer_process(ecnr_delay_buffer_t *db,
                               const float *input,
                               float *output,
                               size_t samples) {
    if (db == NULL || input == NULL || output == NULL || samples == 0) {
        return;
    }
    
    /* 写入新数据 */
    ecnr_ring_buffer_write(db->buffer, input, samples);
    
    /* 读出延迟后的数据 */
    ecnr_ring_buffer_read(db->buffer, output, samples);
}

void ecnr_delay_buffer_set_delay(ecnr_delay_buffer_t *db, size_t delay_samples) {
    if (db == NULL) {
        return;
    }
    
    size_t current_delay = db->delay_samples;
    
    if (delay_samples > current_delay) {
        /* 增加延迟 - 填充零 */
        size_t diff = delay_samples - current_delay;
        float *zeros = (float*)ecnr_calloc(diff, sizeof(float));
        if (zeros) {
            /* 在读取位置前插入零 */
            ecnr_ring_buffer_write(db->buffer, zeros, diff);
            ecnr_free(zeros);
        }
    } else if (delay_samples < current_delay) {
        /* 减少延迟 - 跳过数据 */
        size_t diff = current_delay - delay_samples;
        ecnr_ring_buffer_skip(db->buffer, diff);
    }
    
    db->delay_samples = delay_samples;
}
