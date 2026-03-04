/**
 * @file wav_process.c
 * @brief WAV文件处理测试工具
 * 
 * 用于测试ECNR算法效果
 * 
 * 用法:
 *   wav_process -i near.wav -r ref.wav -o output.wav [options]
 *   wav_process -i mic0.wav -j mic1.wav -r ref.wav -o output.wav --dual-mic
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../include/ecnr_api.h"

/*============================================================================
 * WAV文件头结构
 *===========================================================================*/
#pragma pack(push, 1)
typedef struct {
    char riff[4];           /* "RIFF" */
    uint32_t file_size;     /* 文件大小 - 8 */
    char wave[4];           /* "WAVE" */
    char fmt[4];            /* "fmt " */
    uint32_t fmt_size;      /* 16 for PCM */
    uint16_t audio_format;  /* 1 for PCM */
    uint16_t num_channels;  /* 1 or 2 */
    uint32_t sample_rate;   /* 采样率 */
    uint32_t byte_rate;     /* sample_rate * num_channels * bits/8 */
    uint16_t block_align;   /* num_channels * bits/8 */
    uint16_t bits_per_sample; /* 16 */
    char data[4];           /* "data" */
    uint32_t data_size;     /* 数据大小 */
} wav_header_t;
#pragma pack(pop)

/*============================================================================
 * 命令行参数
 *===========================================================================*/
typedef struct {
    const char *input_file;
    const char *input_file2;    /* 双MIC的第二个输入 */
    const char *ref_file;
    const char *output_file;
    int sample_rate;
    int frame_ms;
    int ns_level;
    int aec_mode;
    bool dual_mic;
    bool verbose;
} cmd_args_t;

/*============================================================================
 * 辅助函数
 *===========================================================================*/

static void print_usage(const char *prog_name) {
    printf("ECNR WAV Processing Tool v%s\n\n", ecnr_get_version_string());
    printf("Usage:\n");
    printf("  Single MIC mode:\n");
    printf("    %s -i <near.wav> -r <ref.wav> -o <output.wav> [options]\n\n", prog_name);
    printf("  Dual MIC mode:\n");
    printf("    %s -i <mic0.wav> -j <mic1.wav> -r <ref.wav> -o <output.wav> --dual-mic\n\n", prog_name);
    printf("Options:\n");
    printf("  -i, --input <file>     Near-end/MIC0 input WAV file\n");
    printf("  -j, --input2 <file>    MIC1 input WAV file (dual MIC mode)\n");
    printf("  -r, --ref <file>       Far-end reference WAV file\n");
    printf("  -o, --output <file>    Output WAV file\n");
    printf("  -s, --sample-rate <hz> Sample rate (default: from input file)\n");
    printf("  -f, --frame-ms <ms>    Frame length in ms (10 or 20, default: 10)\n");
    printf("  -n, --ns-level <0-4>   Noise suppression level (default: 2)\n");
    printf("  -a, --aec-mode <0-3>   AEC mode (default: 2)\n");
    printf("  --dual-mic             Enable dual MIC mode\n");
    printf("  -v, --verbose          Verbose output\n");
    printf("  -h, --help             Show this help\n");
}

static bool parse_args(int argc, char **argv, cmd_args_t *args) {
    memset(args, 0, sizeof(cmd_args_t));
    args->frame_ms = 10;
    args->ns_level = 2;
    args->aec_mode = 2;
    
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            exit(0);
        } else if (strcmp(argv[i], "-i") == 0 || strcmp(argv[i], "--input") == 0) {
            if (++i < argc) args->input_file = argv[i];
        } else if (strcmp(argv[i], "-j") == 0 || strcmp(argv[i], "--input2") == 0) {
            if (++i < argc) args->input_file2 = argv[i];
        } else if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--ref") == 0) {
            if (++i < argc) args->ref_file = argv[i];
        } else if (strcmp(argv[i], "-o") == 0 || strcmp(argv[i], "--output") == 0) {
            if (++i < argc) args->output_file = argv[i];
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--sample-rate") == 0) {
            if (++i < argc) args->sample_rate = atoi(argv[i]);
        } else if (strcmp(argv[i], "-f") == 0 || strcmp(argv[i], "--frame-ms") == 0) {
            if (++i < argc) args->frame_ms = atoi(argv[i]);
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--ns-level") == 0) {
            if (++i < argc) args->ns_level = atoi(argv[i]);
        } else if (strcmp(argv[i], "-a") == 0 || strcmp(argv[i], "--aec-mode") == 0) {
            if (++i < argc) args->aec_mode = atoi(argv[i]);
        } else if (strcmp(argv[i], "--dual-mic") == 0) {
            args->dual_mic = true;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            args->verbose = true;
        }
    }
    
    if (!args->input_file || !args->output_file) {
        fprintf(stderr, "Error: Input and output files are required\n");
        return false;
    }
    
    if (args->dual_mic && !args->input_file2) {
        fprintf(stderr, "Error: Dual MIC mode requires two input files (-i and -j)\n");
        return false;
    }
    
    return true;
}

static FILE* open_wav_read(const char *filename, wav_header_t *header) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        fprintf(stderr, "Error: Cannot open file: %s\n", filename);
        return NULL;
    }
    
    if (fread(header, sizeof(wav_header_t), 1, fp) != 1) {
        fprintf(stderr, "Error: Cannot read WAV header: %s\n", filename);
        fclose(fp);
        return NULL;
    }
    
    if (memcmp(header->riff, "RIFF", 4) != 0 || memcmp(header->wave, "WAVE", 4) != 0) {
        fprintf(stderr, "Error: Invalid WAV file: %s\n", filename);
        fclose(fp);
        return NULL;
    }
    
    return fp;
}

static FILE* open_wav_write(const char *filename, const wav_header_t *header) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        fprintf(stderr, "Error: Cannot create file: %s\n", filename);
        return NULL;
    }
    
    if (fwrite(header, sizeof(wav_header_t), 1, fp) != 1) {
        fprintf(stderr, "Error: Cannot write WAV header: %s\n", filename);
        fclose(fp);
        return NULL;
    }
    
    return fp;
}

/*============================================================================
 * 主函数
 *===========================================================================*/

int main(int argc, char **argv) {
    cmd_args_t args;
    if (!parse_args(argc, argv, &args)) {
        print_usage(argv[0]);
        return 1;
    }
    
    /* 打开输入文件 */
    wav_header_t header_in, header_in2, header_ref;
    FILE *fp_in = open_wav_read(args.input_file, &header_in);
    if (!fp_in) return 1;
    
    FILE *fp_in2 = NULL;
    if (args.dual_mic) {
        fp_in2 = open_wav_read(args.input_file2, &header_in2);
        if (!fp_in2) {
            fclose(fp_in);
            return 1;
        }
    }
    
    FILE *fp_ref = NULL;
    if (args.ref_file) {
        fp_ref = open_wav_read(args.ref_file, &header_ref);
        if (!fp_ref) {
            fclose(fp_in);
            if (fp_in2) fclose(fp_in2);
            return 1;
        }
    }
    
    /* 使用输入文件的采样率（如果未指定） */
    int sample_rate = args.sample_rate ? args.sample_rate : header_in.sample_rate;
    
    if (args.verbose) {
        printf("Input: %s (%d Hz, %d ch)\n", args.input_file, 
               header_in.sample_rate, header_in.num_channels);
        if (args.ref_file) {
            printf("Reference: %s\n", args.ref_file);
        }
        printf("Output: %s\n", args.output_file);
        printf("Mode: %s MIC\n", args.dual_mic ? "Dual" : "Single");
    }
    
    /* 创建ECNR实例 */
    ecnr_config_t config;
    ecnr_config_init_default(&config);
    config.sample_rate = sample_rate;
    config.frame_ms = args.frame_ms;
    config.mic_mode = args.dual_mic ? ECNR_MIC_DUAL : ECNR_MIC_SINGLE;
    config.ns.level = args.ns_level;
    config.aec.mode = args.aec_mode;
    
    ecnr_handle_t ecnr = ecnr_create(&config);
    if (!ecnr) {
        fprintf(stderr, "Error: Failed to create ECNR instance\n");
        fclose(fp_in);
        if (fp_in2) fclose(fp_in2);
        if (fp_ref) fclose(fp_ref);
        return 1;
    }
    
    /* 创建输出文件 */
    wav_header_t header_out = header_in;
    header_out.num_channels = 1;  /* 输出单声道 */
    header_out.sample_rate = sample_rate;
    header_out.byte_rate = sample_rate * 2;
    header_out.block_align = 2;
    
    FILE *fp_out = open_wav_write(args.output_file, &header_out);
    if (!fp_out) {
        ecnr_destroy(ecnr);
        fclose(fp_in);
        if (fp_in2) fclose(fp_in2);
        if (fp_ref) fclose(fp_ref);
        return 1;
    }
    
    /* 处理音频 */
    size_t frame_size = ecnr_get_frame_size(ecnr);
    int16_t *buf_in = (int16_t*)malloc(sizeof(int16_t) * frame_size);
    int16_t *buf_in2 = args.dual_mic ? (int16_t*)malloc(sizeof(int16_t) * frame_size) : NULL;
    int16_t *buf_ref = fp_ref ? (int16_t*)malloc(sizeof(int16_t) * frame_size) : NULL;
    int16_t *buf_out = (int16_t*)malloc(sizeof(int16_t) * frame_size);
    
    uint32_t total_samples = 0;
    uint32_t frame_count = 0;
    
    while (1) {
        /* 读取输入 */
        size_t read_in = fread(buf_in, sizeof(int16_t), frame_size, fp_in);
        if (read_in < frame_size) break;
        
        if (args.dual_mic && fp_in2) {
            fread(buf_in2, sizeof(int16_t), frame_size, fp_in2);
        }
        
        if (fp_ref) {
            fread(buf_ref, sizeof(int16_t), frame_size, fp_ref);
        }
        
        /* 处理 */
        ecnr_error_t err;
        if (args.dual_mic) {
            err = ecnr_process_dual_mic(ecnr, buf_in, buf_in2, buf_ref, buf_out, frame_size);
        } else {
            err = ecnr_process_single_mic(ecnr, buf_in, buf_ref, buf_out, frame_size);
        }
        
        if (err != ECNR_OK) {
            fprintf(stderr, "Error: Processing failed: %d\n", err);
            break;
        }
        
        /* 写入输出 */
        fwrite(buf_out, sizeof(int16_t), frame_size, fp_out);
        
        total_samples += frame_size;
        frame_count++;
        
        if (args.verbose && (frame_count % 100 == 0)) {
            ecnr_stats_t stats;
            ecnr_get_stats(ecnr, &stats);
            printf("\rProcessed: %.1f sec, ERLE: %.1f dB, NS: %.1f dB", 
                   (float)total_samples / sample_rate,
                   stats.echo_return_loss_enh,
                   stats.noise_suppression);
            fflush(stdout);
        }
    }
    
    if (args.verbose) {
        printf("\nDone. Processed %u samples (%.1f sec)\n", 
               total_samples, (float)total_samples / sample_rate);
    }
    
    /* 更新输出文件头 */
    uint32_t data_size = total_samples * sizeof(int16_t);
    fseek(fp_out, 40, SEEK_SET);
    fwrite(&data_size, sizeof(uint32_t), 1, fp_out);
    uint32_t file_size = data_size + sizeof(wav_header_t) - 8;
    fseek(fp_out, 4, SEEK_SET);
    fwrite(&file_size, sizeof(uint32_t), 1, fp_out);
    
    /* 清理 */
    free(buf_in);
    if (buf_in2) free(buf_in2);
    if (buf_ref) free(buf_ref);
    free(buf_out);
    
    fclose(fp_in);
    if (fp_in2) fclose(fp_in2);
    if (fp_ref) fclose(fp_ref);
    fclose(fp_out);
    
    ecnr_destroy(ecnr);
    
    return 0;
}
