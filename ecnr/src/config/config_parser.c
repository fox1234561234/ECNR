/**
 * @file config_parser.c
 * @brief ECNR配置文件解析器实现
 * 
 * 轻量级XML解析器，无外部依赖
 */

#include "config_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/*============================================================================
 * 内部工具函数
 *===========================================================================*/

/* 去除字符串两端空白 */
static char* trim(char *str) {
    if (!str) return NULL;
    
    /* 去除前导空白 */
    while (isspace((unsigned char)*str)) str++;
    
    if (*str == 0) return str;
    
    /* 去除尾部空白 */
    char *end = str + strlen(str) - 1;
    while (end > str && isspace((unsigned char)*end)) end--;
    *(end + 1) = '\0';
    
    return str;
}

/* 查找XML标签值 */
static int xml_find_tag_value(const char *xml, const char *tag, char *value, size_t max_len) {
    char open_tag[64], close_tag[64];
    snprintf(open_tag, sizeof(open_tag), "<%s>", tag);
    snprintf(close_tag, sizeof(close_tag), "</%s>", tag);
    
    const char *start = strstr(xml, open_tag);
    if (!start) return -1;
    
    start += strlen(open_tag);
    const char *end = strstr(start, close_tag);
    if (!end) return -1;
    
    size_t len = end - start;
    if (len >= max_len) len = max_len - 1;
    
    strncpy(value, start, len);
    value[len] = '\0';
    trim(value);
    
    return 0;
}

/* 解析布尔值 */
static bool parse_bool(const char *str) {
    if (!str) return false;
    return (strcmp(str, "true") == 0 || strcmp(str, "1") == 0 || strcmp(str, "yes") == 0);
}

/* 解析整数 */
static int parse_int(const char *str, int default_val) {
    if (!str || *str == '\0') return default_val;
    return atoi(str);
}

/* 解析浮点数 */
static float parse_float(const char *str, float default_val) {
    if (!str || *str == '\0') return default_val;
    return (float)atof(str);
}

/* 查找XML段落 */
static const char* xml_find_section(const char *xml, const char *section, const char **section_end) {
    char open_tag[64], close_tag[64];
    snprintf(open_tag, sizeof(open_tag), "<%s>", section);
    snprintf(close_tag, sizeof(close_tag), "</%s>", section);
    
    const char *start = strstr(xml, open_tag);
    if (!start) return NULL;
    
    start += strlen(open_tag);
    const char *end = strstr(start, close_tag);
    if (section_end) *section_end = end;
    
    return start;
}

/*============================================================================
 * 辅助函数实现
 *===========================================================================*/

ecnr_scene_t config_parse_scene(const char *str) {
    if (!str) return ECNR_SCENE_CUSTOM;
    
    if (strcmp(str, "bt_phone") == 0) return ECNR_SCENE_BT_PHONE;
    if (strcmp(str, "carplay_phone") == 0) return ECNR_SCENE_CARPLAY_PHONE;
    if (strcmp(str, "voice_recognition") == 0) return ECNR_SCENE_VOICE_RECOGNITION;
    
    return ECNR_SCENE_CUSTOM;
}

ecnr_mic_mode_t config_parse_mic_mode(const char *str) {
    if (!str) return ECNR_MIC_SINGLE;
    
    if (strcmp(str, "dual") == 0) return ECNR_MIC_DUAL;
    
    return ECNR_MIC_SINGLE;
}

const char* config_scene_to_string(ecnr_scene_t scene) {
    switch (scene) {
        case ECNR_SCENE_BT_PHONE: return "bt_phone";
        case ECNR_SCENE_CARPLAY_PHONE: return "carplay_phone";
        case ECNR_SCENE_VOICE_RECOGNITION: return "voice_recognition";
        default: return "custom";
    }
}

const char* config_mic_mode_to_string(ecnr_mic_mode_t mode) {
    return (mode == ECNR_MIC_DUAL) ? "dual" : "single";
}

const char* config_error_string(config_error_t err) {
    switch (err) {
        case CONFIG_OK: return "Success";
        case CONFIG_ERR_FILE_NOT_FOUND: return "File not found";
        case CONFIG_ERR_INVALID_FORMAT: return "Invalid file format";
        case CONFIG_ERR_PARSE_ERROR: return "Parse error";
        case CONFIG_ERR_INVALID_VALUE: return "Invalid parameter value";
        case CONFIG_ERR_WRITE_ERROR: return "Write error";
        case CONFIG_ERR_MEMORY: return "Memory allocation failed";
        default: return "Unknown error";
    }
}

/*============================================================================
 * 初始化默认调音配置
 *===========================================================================*/

void ecnr_tuning_config_init_default(ecnr_tuning_config_t *config) {
    if (!config) return;
    
    memset(config, 0, sizeof(ecnr_tuning_config_t));
    
    /* 版本信息 */
    strncpy(config->version, "1.0.0", sizeof(config->version) - 1);
    strncpy(config->description, "Default configuration", sizeof(config->description) - 1);
    
    /* 场景和基础参数 */
    config->scene = ECNR_SCENE_BT_PHONE;
    config->sample_rate = 16000;
    config->frame_ms = 10;
    config->mic_mode = ECNR_MIC_SINGLE;
    
    /* 模块使能 */
    config->enable_aec = true;
    config->enable_ns = true;
    config->enable_agc = false;
    config->enable_bf = true;
    config->enable_preprocess = true;
    
    /* AEC调音参数 */
    config->aec.filter_step_size = 0.5f;
    config->aec.filter_regularization = 1e-6f;
    config->aec.filter_num_partitions = 8;
    config->aec.delay_search_min_ms = 0;
    config->aec.delay_search_max_ms = 200;
    config->aec.delay_correlation_threshold = 0.5f;
    config->aec.delay_update_interval_frames = 50;
    config->aec.dtd_threshold = 0.85f;
    config->aec.dtd_hangover_frames = 10;
    config->aec.dtd_near_energy_min_db = -50.0f;
    config->aec.dtd_coherence_threshold = 0.6f;
    config->aec.res_suppression_min_db = -6.0f;
    config->aec.res_suppression_max_db = -40.0f;
    config->aec.res_echo_return_loss_db = 15.0f;
    config->aec.res_smoothing_factor = 0.9f;
    config->aec.res_enable_comfort_noise = true;
    config->aec.res_comfort_noise_level_db = -60.0f;
    
    /* NS调音参数 */
    config->ns.noise_est_alpha_s = 0.95f;
    config->ns.noise_est_alpha_d = 0.85f;
    config->ns.noise_est_delta = 2.0f;
    config->ns.noise_est_min_track_len = 96;
    config->ns.speech_prob_threshold = 0.5f;
    config->ns.speech_prob_alpha = 0.9f;
    config->ns.gain_floor_db = -25.0f;
    config->ns.gain_max_db = 0.0f;
    config->ns.over_subtraction = 1.5f;
    config->ns.spectral_floor = 0.03f;
    config->ns.time_smoothing = 0.8f;
    config->ns.freq_smoothing = 0.5f;
    config->ns.enable_music_noise_reduction = true;
    
    /* 波束成形调音参数 */
    config->bf.mic_distance_mm = 60.0f;
    config->bf.target_angle_deg = 0.0f;
    config->bf.beam_width_deg = 60.0f;
    config->bf.dsb_weight_main = 0.7f;
    config->bf.dsb_weight_ref = 0.3f;
    config->bf.adaptive_step_size = 0.1f;
    config->bf.adaptive_constraint = 0.5f;
    config->bf.adaptive_update_interval = 10;
    config->bf.enable_postfilter = true;
    config->bf.postfilter_alpha = 0.95f;
    config->bf.postfilter_beta = 1.0f;
    
    /* AGC调音参数 */
    config->agc.target_level_dbfs = -3.0f;
    config->agc.max_gain_db = 20.0f;
    config->agc.min_gain_db = -10.0f;
    config->agc.attack_time_ms = 5.0f;
    config->agc.release_time_ms = 50.0f;
    config->agc.hold_time_ms = 20.0f;
    config->agc.compression_threshold_db = -20.0f;
    config->agc.compression_ratio = 2.0f;
    config->agc.expansion_threshold_db = -60.0f;
    config->agc.expansion_ratio = 0.5f;
    config->agc.limiter_threshold_dbfs = -1.0f;
    config->agc.limiter_attack_ms = 0.5f;
    config->agc.limiter_release_ms = 50.0f;
    
    /* 预处理参数 */
    config->preprocess.enable_highpass = true;
    config->preprocess.highpass_freq_hz = 80.0f;
    config->preprocess.highpass_order = 2;
    config->preprocess.enable_dc_removal = true;
    config->preprocess.dc_removal_alpha = 0.995f;
    config->preprocess.enable_preemphasis = false;
    config->preprocess.preemphasis_coeff = 0.97f;
    
    /* 调试选项 */
    config->enable_debug_output = false;
    config->debug_output_path[0] = '\0';
}

/*============================================================================
 * XML配置解析
 *===========================================================================*/

config_error_t config_load_xml(ecnr_tuning_config_t *config, const char *filepath) {
    if (!config || !filepath) {
        return CONFIG_ERR_INVALID_VALUE;
    }
    
    /* 打开文件 */
    FILE *fp = fopen(filepath, "r");
    if (!fp) {
        return CONFIG_ERR_FILE_NOT_FOUND;
    }
    
    /* 获取文件大小 */
    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    
    if (file_size <= 0 || file_size > 1024 * 1024) { /* 最大1MB */
        fclose(fp);
        return CONFIG_ERR_INVALID_FORMAT;
    }
    
    /* 读取文件内容 */
    char *xml_content = (char*)malloc(file_size + 1);
    if (!xml_content) {
        fclose(fp);
        return CONFIG_ERR_MEMORY;
    }
    
    size_t read_size = fread(xml_content, 1, file_size, fp);
    fclose(fp);
    xml_content[read_size] = '\0';
    
    /* 初始化默认配置 */
    ecnr_tuning_config_init_default(config);
    
    char value[256];
    const char *section, *section_end;
    
    /* 解析基础配置 */
    section = xml_find_section(xml_content, "basic", &section_end);
    if (section) {
        if (xml_find_tag_value(section, "sample_rate", value, sizeof(value)) == 0) {
            config->sample_rate = parse_int(value, 16000);
        }
        if (xml_find_tag_value(section, "frame_ms", value, sizeof(value)) == 0) {
            config->frame_ms = parse_int(value, 10);
        }
        if (xml_find_tag_value(section, "mic_mode", value, sizeof(value)) == 0) {
            config->mic_mode = config_parse_mic_mode(value);
        }
        if (xml_find_tag_value(section, "scene", value, sizeof(value)) == 0) {
            config->scene = config_parse_scene(value);
        }
    }
    
    /* 解析模块使能 */
    section = xml_find_section(xml_content, "modules", &section_end);
    if (section) {
        if (xml_find_tag_value(section, "enable_aec", value, sizeof(value)) == 0) {
            config->enable_aec = parse_bool(value);
        }
        if (xml_find_tag_value(section, "enable_ns", value, sizeof(value)) == 0) {
            config->enable_ns = parse_bool(value);
        }
        if (xml_find_tag_value(section, "enable_agc", value, sizeof(value)) == 0) {
            config->enable_agc = parse_bool(value);
        }
        if (xml_find_tag_value(section, "enable_bf", value, sizeof(value)) == 0) {
            config->enable_bf = parse_bool(value);
        }
        if (xml_find_tag_value(section, "enable_preprocess", value, sizeof(value)) == 0) {
            config->enable_preprocess = parse_bool(value);
        }
    }
    
    /* 解析AEC配置 */
    section = xml_find_section(xml_content, "aec", &section_end);
    if (section) {
        /* 滤波器参数 */
        if (xml_find_tag_value(section, "step_size", value, sizeof(value)) == 0) {
            config->aec.filter_step_size = parse_float(value, 0.5f);
        }
        if (xml_find_tag_value(section, "regularization", value, sizeof(value)) == 0) {
            config->aec.filter_regularization = parse_float(value, 1e-6f);
        }
        if (xml_find_tag_value(section, "num_partitions", value, sizeof(value)) == 0) {
            config->aec.filter_num_partitions = parse_int(value, 8);
        }
        
        /* 延迟估计 */
        if (xml_find_tag_value(section, "search_min_ms", value, sizeof(value)) == 0) {
            config->aec.delay_search_min_ms = parse_int(value, 0);
        }
        if (xml_find_tag_value(section, "search_max_ms", value, sizeof(value)) == 0) {
            config->aec.delay_search_max_ms = parse_int(value, 200);
        }
        if (xml_find_tag_value(section, "correlation_threshold", value, sizeof(value)) == 0) {
            config->aec.delay_correlation_threshold = parse_float(value, 0.5f);
        }
        if (xml_find_tag_value(section, "update_interval_frames", value, sizeof(value)) == 0) {
            config->aec.delay_update_interval_frames = parse_int(value, 50);
        }
        
        /* 双讲检测 */
        if (xml_find_tag_value(section, "threshold", value, sizeof(value)) == 0) {
            config->aec.dtd_threshold = parse_float(value, 0.85f);
        }
        if (xml_find_tag_value(section, "hangover_frames", value, sizeof(value)) == 0) {
            config->aec.dtd_hangover_frames = parse_float(value, 10);
        }
        if (xml_find_tag_value(section, "near_energy_min_db", value, sizeof(value)) == 0) {
            config->aec.dtd_near_energy_min_db = parse_float(value, -50.0f);
        }
        if (xml_find_tag_value(section, "coherence_threshold", value, sizeof(value)) == 0) {
            config->aec.dtd_coherence_threshold = parse_float(value, 0.6f);
        }
        
        /* 残余抑制 */
        if (xml_find_tag_value(section, "suppression_min_db", value, sizeof(value)) == 0) {
            config->aec.res_suppression_min_db = parse_float(value, -6.0f);
        }
        if (xml_find_tag_value(section, "suppression_max_db", value, sizeof(value)) == 0) {
            config->aec.res_suppression_max_db = parse_float(value, -40.0f);
        }
        if (xml_find_tag_value(section, "echo_return_loss_db", value, sizeof(value)) == 0) {
            config->aec.res_echo_return_loss_db = parse_float(value, 15.0f);
        }
        if (xml_find_tag_value(section, "smoothing_factor", value, sizeof(value)) == 0) {
            config->aec.res_smoothing_factor = parse_float(value, 0.9f);
        }
        if (xml_find_tag_value(section, "enable_comfort_noise", value, sizeof(value)) == 0) {
            config->aec.res_enable_comfort_noise = parse_bool(value);
        }
        if (xml_find_tag_value(section, "comfort_noise_level_db", value, sizeof(value)) == 0) {
            config->aec.res_comfort_noise_level_db = parse_float(value, -60.0f);
        }
    }
    
    /* 解析NS配置 */
    section = xml_find_section(xml_content, "ns", &section_end);
    if (section) {
        /* 噪声估计 */
        if (xml_find_tag_value(section, "alpha_s", value, sizeof(value)) == 0) {
            config->ns.noise_est_alpha_s = parse_float(value, 0.95f);
        }
        if (xml_find_tag_value(section, "alpha_d", value, sizeof(value)) == 0) {
            config->ns.noise_est_alpha_d = parse_float(value, 0.85f);
        }
        if (xml_find_tag_value(section, "delta", value, sizeof(value)) == 0) {
            config->ns.noise_est_delta = parse_float(value, 2.0f);
        }
        if (xml_find_tag_value(section, "min_track_len", value, sizeof(value)) == 0) {
            config->ns.noise_est_min_track_len = parse_int(value, 96);
        }
        
        /* 增益参数 */
        if (xml_find_tag_value(section, "floor_db", value, sizeof(value)) == 0) {
            config->ns.gain_floor_db = parse_float(value, -25.0f);
        }
        if (xml_find_tag_value(section, "max_db", value, sizeof(value)) == 0) {
            config->ns.gain_max_db = parse_float(value, 0.0f);
        }
        if (xml_find_tag_value(section, "over_subtraction", value, sizeof(value)) == 0) {
            config->ns.over_subtraction = parse_float(value, 1.5f);
        }
        if (xml_find_tag_value(section, "spectral_floor", value, sizeof(value)) == 0) {
            config->ns.spectral_floor = parse_float(value, 0.03f);
        }
        
        /* 平滑参数 */
        if (xml_find_tag_value(section, "time", value, sizeof(value)) == 0) {
            config->ns.time_smoothing = parse_float(value, 0.8f);
        }
        if (xml_find_tag_value(section, "freq", value, sizeof(value)) == 0) {
            config->ns.freq_smoothing = parse_float(value, 0.5f);
        }
        if (xml_find_tag_value(section, "enable_music_noise_reduction", value, sizeof(value)) == 0) {
            config->ns.enable_music_noise_reduction = parse_bool(value);
        }
    }
    
    /* 解析波束成形配置 */
    section = xml_find_section(xml_content, "beamformer", &section_end);
    if (section) {
        if (xml_find_tag_value(section, "mic_distance_mm", value, sizeof(value)) == 0) {
            config->bf.mic_distance_mm = parse_float(value, 60.0f);
        }
        if (xml_find_tag_value(section, "target_angle_deg", value, sizeof(value)) == 0) {
            config->bf.target_angle_deg = parse_float(value, 0.0f);
        }
        if (xml_find_tag_value(section, "beam_width_deg", value, sizeof(value)) == 0) {
            config->bf.beam_width_deg = parse_float(value, 60.0f);
        }
        if (xml_find_tag_value(section, "weight_main", value, sizeof(value)) == 0) {
            config->bf.dsb_weight_main = parse_float(value, 0.7f);
        }
        if (xml_find_tag_value(section, "weight_ref", value, sizeof(value)) == 0) {
            config->bf.dsb_weight_ref = parse_float(value, 0.3f);
        }
    }
    
    /* 解析AGC配置 */
    section = xml_find_section(xml_content, "agc", &section_end);
    if (section) {
        if (xml_find_tag_value(section, "target_level_dbfs", value, sizeof(value)) == 0) {
            config->agc.target_level_dbfs = parse_float(value, -3.0f);
        }
        if (xml_find_tag_value(section, "max_gain_db", value, sizeof(value)) == 0) {
            config->agc.max_gain_db = parse_float(value, 20.0f);
        }
        if (xml_find_tag_value(section, "min_gain_db", value, sizeof(value)) == 0) {
            config->agc.min_gain_db = parse_float(value, -10.0f);
        }
        if (xml_find_tag_value(section, "attack_time_ms", value, sizeof(value)) == 0) {
            config->agc.attack_time_ms = parse_float(value, 5.0f);
        }
        if (xml_find_tag_value(section, "release_time_ms", value, sizeof(value)) == 0) {
            config->agc.release_time_ms = parse_float(value, 50.0f);
        }
        if (xml_find_tag_value(section, "ratio", value, sizeof(value)) == 0) {
            config->agc.compression_ratio = parse_float(value, 2.0f);
        }
    }
    
    /* 解析预处理配置 */
    section = xml_find_section(xml_content, "preprocess", &section_end);
    if (section) {
        if (xml_find_tag_value(section, "enable", value, sizeof(value)) == 0) {
            config->preprocess.enable_highpass = parse_bool(value);
        }
        if (xml_find_tag_value(section, "freq_hz", value, sizeof(value)) == 0) {
            config->preprocess.highpass_freq_hz = parse_float(value, 80.0f);
        }
    }
    
    /* 解析调试配置 */
    section = xml_find_section(xml_content, "debug", &section_end);
    if (section) {
        if (xml_find_tag_value(section, "enable_output", value, sizeof(value)) == 0) {
            config->enable_debug_output = parse_bool(value);
        }
        if (xml_find_tag_value(section, "output_path", value, sizeof(value)) == 0) {
            strncpy(config->debug_output_path, value, sizeof(config->debug_output_path) - 1);
        }
    }
    
    free(xml_content);
    return CONFIG_OK;
}

/*============================================================================
 * XML配置保存
 *===========================================================================*/

config_error_t config_save_xml(const ecnr_tuning_config_t *config, const char *filepath) {
    if (!config || !filepath) {
        return CONFIG_ERR_INVALID_VALUE;
    }
    
    FILE *fp = fopen(filepath, "w");
    if (!fp) {
        return CONFIG_ERR_WRITE_ERROR;
    }
    
    fprintf(fp, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
    fprintf(fp, "<ecnr_config version=\"%s\" description=\"%s\">\n\n", 
            config->version, config->description);
    
    /* 基础配置 */
    fprintf(fp, "    <basic>\n");
    fprintf(fp, "        <sample_rate>%u</sample_rate>\n", config->sample_rate);
    fprintf(fp, "        <frame_ms>%u</frame_ms>\n", config->frame_ms);
    fprintf(fp, "        <mic_mode>%s</mic_mode>\n", config_mic_mode_to_string(config->mic_mode));
    fprintf(fp, "        <scene>%s</scene>\n", config_scene_to_string(config->scene));
    fprintf(fp, "    </basic>\n\n");
    
    /* 模块使能 */
    fprintf(fp, "    <modules>\n");
    fprintf(fp, "        <enable_aec>%s</enable_aec>\n", config->enable_aec ? "true" : "false");
    fprintf(fp, "        <enable_ns>%s</enable_ns>\n", config->enable_ns ? "true" : "false");
    fprintf(fp, "        <enable_agc>%s</enable_agc>\n", config->enable_agc ? "true" : "false");
    fprintf(fp, "        <enable_bf>%s</enable_bf>\n", config->enable_bf ? "true" : "false");
    fprintf(fp, "        <enable_preprocess>%s</enable_preprocess>\n", config->enable_preprocess ? "true" : "false");
    fprintf(fp, "    </modules>\n\n");
    
    /* AEC配置 */
    fprintf(fp, "    <aec>\n");
    fprintf(fp, "        <filter>\n");
    fprintf(fp, "            <step_size>%.4f</step_size>\n", config->aec.filter_step_size);
    fprintf(fp, "            <regularization>%.2e</regularization>\n", config->aec.filter_regularization);
    fprintf(fp, "            <num_partitions>%d</num_partitions>\n", config->aec.filter_num_partitions);
    fprintf(fp, "        </filter>\n");
    fprintf(fp, "        <delay>\n");
    fprintf(fp, "            <search_min_ms>%d</search_min_ms>\n", config->aec.delay_search_min_ms);
    fprintf(fp, "            <search_max_ms>%d</search_max_ms>\n", config->aec.delay_search_max_ms);
    fprintf(fp, "            <correlation_threshold>%.2f</correlation_threshold>\n", config->aec.delay_correlation_threshold);
    fprintf(fp, "        </delay>\n");
    fprintf(fp, "        <dtd>\n");
    fprintf(fp, "            <threshold>%.2f</threshold>\n", config->aec.dtd_threshold);
    fprintf(fp, "            <hangover_frames>%.0f</hangover_frames>\n", config->aec.dtd_hangover_frames);
    fprintf(fp, "            <coherence_threshold>%.2f</coherence_threshold>\n", config->aec.dtd_coherence_threshold);
    fprintf(fp, "        </dtd>\n");
    fprintf(fp, "        <residual>\n");
    fprintf(fp, "            <suppression_min_db>%.1f</suppression_min_db>\n", config->aec.res_suppression_min_db);
    fprintf(fp, "            <suppression_max_db>%.1f</suppression_max_db>\n", config->aec.res_suppression_max_db);
    fprintf(fp, "            <smoothing_factor>%.2f</smoothing_factor>\n", config->aec.res_smoothing_factor);
    fprintf(fp, "            <enable_comfort_noise>%s</enable_comfort_noise>\n", config->aec.res_enable_comfort_noise ? "true" : "false");
    fprintf(fp, "        </residual>\n");
    fprintf(fp, "    </aec>\n\n");
    
    /* NS配置 */
    fprintf(fp, "    <ns>\n");
    fprintf(fp, "        <noise_estimation>\n");
    fprintf(fp, "            <alpha_s>%.2f</alpha_s>\n", config->ns.noise_est_alpha_s);
    fprintf(fp, "            <alpha_d>%.2f</alpha_d>\n", config->ns.noise_est_alpha_d);
    fprintf(fp, "            <delta>%.1f</delta>\n", config->ns.noise_est_delta);
    fprintf(fp, "        </noise_estimation>\n");
    fprintf(fp, "        <gain>\n");
    fprintf(fp, "            <floor_db>%.1f</floor_db>\n", config->ns.gain_floor_db);
    fprintf(fp, "            <over_subtraction>%.2f</over_subtraction>\n", config->ns.over_subtraction);
    fprintf(fp, "            <spectral_floor>%.3f</spectral_floor>\n", config->ns.spectral_floor);
    fprintf(fp, "        </gain>\n");
    fprintf(fp, "        <smoothing>\n");
    fprintf(fp, "            <time>%.2f</time>\n", config->ns.time_smoothing);
    fprintf(fp, "            <freq>%.2f</freq>\n", config->ns.freq_smoothing);
    fprintf(fp, "        </smoothing>\n");
    fprintf(fp, "    </ns>\n\n");
    
    /* 波束成形配置 */
    fprintf(fp, "    <beamformer>\n");
    fprintf(fp, "        <geometry>\n");
    fprintf(fp, "            <mic_distance_mm>%.1f</mic_distance_mm>\n", config->bf.mic_distance_mm);
    fprintf(fp, "            <target_angle_deg>%.1f</target_angle_deg>\n", config->bf.target_angle_deg);
    fprintf(fp, "            <beam_width_deg>%.1f</beam_width_deg>\n", config->bf.beam_width_deg);
    fprintf(fp, "        </geometry>\n");
    fprintf(fp, "        <dsb>\n");
    fprintf(fp, "            <weight_main>%.2f</weight_main>\n", config->bf.dsb_weight_main);
    fprintf(fp, "            <weight_ref>%.2f</weight_ref>\n", config->bf.dsb_weight_ref);
    fprintf(fp, "        </dsb>\n");
    fprintf(fp, "    </beamformer>\n\n");
    
    /* AGC配置 */
    fprintf(fp, "    <agc>\n");
    fprintf(fp, "        <basic>\n");
    fprintf(fp, "            <target_level_dbfs>%.1f</target_level_dbfs>\n", config->agc.target_level_dbfs);
    fprintf(fp, "            <max_gain_db>%.1f</max_gain_db>\n", config->agc.max_gain_db);
    fprintf(fp, "            <min_gain_db>%.1f</min_gain_db>\n", config->agc.min_gain_db);
    fprintf(fp, "        </basic>\n");
    fprintf(fp, "        <dynamics>\n");
    fprintf(fp, "            <attack_time_ms>%.1f</attack_time_ms>\n", config->agc.attack_time_ms);
    fprintf(fp, "            <release_time_ms>%.1f</release_time_ms>\n", config->agc.release_time_ms);
    fprintf(fp, "        </dynamics>\n");
    fprintf(fp, "        <compression>\n");
    fprintf(fp, "            <threshold_db>%.1f</threshold_db>\n", config->agc.compression_threshold_db);
    fprintf(fp, "            <ratio>%.1f</ratio>\n", config->agc.compression_ratio);
    fprintf(fp, "        </compression>\n");
    fprintf(fp, "    </agc>\n\n");
    
    /* 调试配置 */
    fprintf(fp, "    <debug>\n");
    fprintf(fp, "        <enable_output>%s</enable_output>\n", config->enable_debug_output ? "true" : "false");
    fprintf(fp, "        <output_path>%s</output_path>\n", config->debug_output_path);
    fprintf(fp, "    </debug>\n\n");
    
    fprintf(fp, "</ecnr_config>\n");
    
    fclose(fp);
    return CONFIG_OK;
}

/*============================================================================
 * INI配置解析 (简化实现)
 *===========================================================================*/

config_error_t config_load_ini(ecnr_tuning_config_t *config, const char *filepath) {
    if (!config || !filepath) {
        return CONFIG_ERR_INVALID_VALUE;
    }
    
    FILE *fp = fopen(filepath, "r");
    if (!fp) {
        return CONFIG_ERR_FILE_NOT_FOUND;
    }
    
    ecnr_tuning_config_init_default(config);
    
    char line[512];
    char current_section[64] = "";
    
    while (fgets(line, sizeof(line), fp)) {
        char *p = trim(line);
        
        /* 跳过空行和注释 */
        if (*p == '\0' || *p == '#' || *p == ';') continue;
        
        /* 解析段落 [section] */
        if (*p == '[') {
            char *end = strchr(p, ']');
            if (end) {
                *end = '\0';
                strncpy(current_section, p + 1, sizeof(current_section) - 1);
            }
            continue;
        }
        
        /* 解析键值对 key = value */
        char *eq = strchr(p, '=');
        if (!eq) continue;
        
        *eq = '\0';
        char *key = trim(p);
        char *value = trim(eq + 1);
        
        /* 根据段落和键名设置参数 */
        if (strcmp(current_section, "basic") == 0) {
            if (strcmp(key, "sample_rate") == 0) {
                config->sample_rate = parse_int(value, 16000);
            } else if (strcmp(key, "frame_ms") == 0) {
                config->frame_ms = parse_int(value, 10);
            } else if (strcmp(key, "mic_mode") == 0) {
                config->mic_mode = config_parse_mic_mode(value);
            }
        } else if (strcmp(current_section, "aec") == 0) {
            if (strcmp(key, "step_size") == 0) {
                config->aec.filter_step_size = parse_float(value, 0.5f);
            } else if (strcmp(key, "dtd_threshold") == 0) {
                config->aec.dtd_threshold = parse_float(value, 0.85f);
            }
            /* ... 更多参数 */
        } else if (strcmp(current_section, "ns") == 0) {
            if (strcmp(key, "over_subtraction") == 0) {
                config->ns.over_subtraction = parse_float(value, 1.5f);
            } else if (strcmp(key, "spectral_floor") == 0) {
                config->ns.spectral_floor = parse_float(value, 0.03f);
            }
            /* ... 更多参数 */
        }
    }
    
    fclose(fp);
    return CONFIG_OK;
}

config_error_t config_save_ini(const ecnr_tuning_config_t *config, const char *filepath) {
    if (!config || !filepath) {
        return CONFIG_ERR_INVALID_VALUE;
    }
    
    FILE *fp = fopen(filepath, "w");
    if (!fp) {
        return CONFIG_ERR_WRITE_ERROR;
    }
    
    fprintf(fp, "# ECNR Configuration File\n");
    fprintf(fp, "# Version: %s\n\n", config->version);
    
    fprintf(fp, "[basic]\n");
    fprintf(fp, "sample_rate = %u\n", config->sample_rate);
    fprintf(fp, "frame_ms = %u\n", config->frame_ms);
    fprintf(fp, "mic_mode = %s\n\n", config_mic_mode_to_string(config->mic_mode));
    
    fprintf(fp, "[modules]\n");
    fprintf(fp, "enable_aec = %s\n", config->enable_aec ? "true" : "false");
    fprintf(fp, "enable_ns = %s\n", config->enable_ns ? "true" : "false");
    fprintf(fp, "enable_agc = %s\n", config->enable_agc ? "true" : "false");
    fprintf(fp, "enable_bf = %s\n\n", config->enable_bf ? "true" : "false");
    
    fprintf(fp, "[aec]\n");
    fprintf(fp, "step_size = %.4f\n", config->aec.filter_step_size);
    fprintf(fp, "dtd_threshold = %.2f\n", config->aec.dtd_threshold);
    fprintf(fp, "suppression_max_db = %.1f\n\n", config->aec.res_suppression_max_db);
    
    fprintf(fp, "[ns]\n");
    fprintf(fp, "over_subtraction = %.2f\n", config->ns.over_subtraction);
    fprintf(fp, "spectral_floor = %.3f\n", config->ns.spectral_floor);
    fprintf(fp, "gain_floor_db = %.1f\n\n", config->ns.gain_floor_db);
    
    fprintf(fp, "[beamformer]\n");
    fprintf(fp, "mic_distance_mm = %.1f\n", config->bf.mic_distance_mm);
    fprintf(fp, "target_angle_deg = %.1f\n\n", config->bf.target_angle_deg);
    
    fprintf(fp, "[agc]\n");
    fprintf(fp, "target_level_dbfs = %.1f\n", config->agc.target_level_dbfs);
    fprintf(fp, "compression_ratio = %.1f\n", config->agc.compression_ratio);
    
    fclose(fp);
    return CONFIG_OK;
}

/*============================================================================
 * 场景预设配置
 *===========================================================================*/

void ecnr_tuning_apply_scene(ecnr_tuning_config_t *config, ecnr_scene_t scene) {
    if (!config) return;
    
    config->scene = scene;
    
    switch (scene) {
        case ECNR_SCENE_BT_PHONE:
            /* 蓝牙电话：平衡回声消除和语音质量 */
            config->aec.filter_step_size = 0.5f;
            config->aec.dtd_threshold = 0.85f;
            config->aec.res_suppression_max_db = -40.0f;
            config->ns.over_subtraction = 1.5f;
            config->ns.gain_floor_db = -25.0f;
            config->enable_agc = false;
            break;
            
        case ECNR_SCENE_CARPLAY_PHONE:
            /* CarPlay：更强的回声消除 */
            config->aec.filter_step_size = 0.6f;
            config->aec.dtd_threshold = 0.8f;
            config->aec.res_suppression_max_db = -45.0f;
            config->ns.over_subtraction = 1.8f;
            config->ns.gain_floor_db = -28.0f;
            config->enable_agc = false;
            break;
            
        case ECNR_SCENE_VOICE_RECOGNITION:
            /* 语音识别：更强的噪声抑制，保护语音清晰度 */
            config->aec.filter_step_size = 0.4f;
            config->aec.dtd_threshold = 0.9f;
            config->aec.res_suppression_max_db = -35.0f;
            config->ns.over_subtraction = 2.0f;
            config->ns.gain_floor_db = -30.0f;
            config->ns.spectral_floor = 0.02f;
            config->enable_agc = true;
            config->agc.target_level_dbfs = -6.0f;
            break;
            
        default:
            /* 自定义：使用当前配置 */
            break;
    }
}

/*============================================================================
 * 配置验证
 *===========================================================================*/

ecnr_error_t ecnr_tuning_validate(const ecnr_tuning_config_t *config) {
    if (!config) {
        return ECNR_ERR_NULL_POINTER;
    }
    
    /* 验证采样率 */
    if (config->sample_rate != 8000 && config->sample_rate != 16000 &&
        config->sample_rate != 32000 && config->sample_rate != 48000) {
        return ECNR_ERR_SAMPLE_RATE;
    }
    
    /* 验证帧长 */
    if (config->frame_ms != 10 && config->frame_ms != 20) {
        return ECNR_ERR_FRAME_SIZE;
    }
    
    /* 验证AEC参数范围 */
    if (config->aec.filter_step_size < 0.01f || config->aec.filter_step_size > 1.0f) {
        return ECNR_ERR_INVALID_PARAM;
    }
    if (config->aec.dtd_threshold < 0.1f || config->aec.dtd_threshold > 3.0f) {
        return ECNR_ERR_INVALID_PARAM;
    }
    
    /* 验证NS参数范围 */
    if (config->ns.over_subtraction < 0.5f || config->ns.over_subtraction > 5.0f) {
        return ECNR_ERR_INVALID_PARAM;
    }
    if (config->ns.spectral_floor < 0.001f || config->ns.spectral_floor > 0.5f) {
        return ECNR_ERR_INVALID_PARAM;
    }
    
    return ECNR_OK;
}

/*============================================================================
 * 调试打印
 *===========================================================================*/

void ecnr_tuning_print(const ecnr_tuning_config_t *config) {
    if (!config) return;
    
    printf("=== ECNR Tuning Configuration ===\n");
    printf("Version: %s\n", config->version);
    printf("Scene: %s\n", config_scene_to_string(config->scene));
    printf("Sample Rate: %u Hz\n", config->sample_rate);
    printf("Frame Length: %u ms\n", config->frame_ms);
    printf("MIC Mode: %s\n\n", config_mic_mode_to_string(config->mic_mode));
    
    printf("[Modules]\n");
    printf("  AEC: %s\n", config->enable_aec ? "ON" : "OFF");
    printf("  NS: %s\n", config->enable_ns ? "ON" : "OFF");
    printf("  AGC: %s\n", config->enable_agc ? "ON" : "OFF");
    printf("  BF: %s\n\n", config->enable_bf ? "ON" : "OFF");
    
    printf("[AEC]\n");
    printf("  Step Size: %.4f\n", config->aec.filter_step_size);
    printf("  DTD Threshold: %.2f\n", config->aec.dtd_threshold);
    printf("  Residual Suppression: %.1f dB\n\n", config->aec.res_suppression_max_db);
    
    printf("[NS]\n");
    printf("  Over Subtraction: %.2f\n", config->ns.over_subtraction);
    printf("  Spectral Floor: %.3f\n", config->ns.spectral_floor);
    printf("  Gain Floor: %.1f dB\n\n", config->ns.gain_floor_db);
    
    printf("[Beamformer]\n");
    printf("  MIC Distance: %.1f mm\n", config->bf.mic_distance_mm);
    printf("  Target Angle: %.1f deg\n", config->bf.target_angle_deg);
    printf("================================\n");
}
