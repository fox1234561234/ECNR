/**
 * @file config_parser.h
 * @brief ECNR配置文件解析器接口
 * 
 * 支持XML格式的配置文件解析和保存
 */

#ifndef ECNR_CONFIG_PARSER_H
#define ECNR_CONFIG_PARSER_H

#include "ecnr_types.h"
#include "ecnr_tuning.h"

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * 配置解析器错误码
 *===========================================================================*/
typedef enum {
    CONFIG_OK = 0,
    CONFIG_ERR_FILE_NOT_FOUND,
    CONFIG_ERR_INVALID_FORMAT,
    CONFIG_ERR_PARSE_ERROR,
    CONFIG_ERR_INVALID_VALUE,
    CONFIG_ERR_WRITE_ERROR,
    CONFIG_ERR_MEMORY
} config_error_t;

/*============================================================================
 * XML配置解析器API
 *===========================================================================*/

/**
 * @brief 从XML文件加载调音配置
 * @param config    配置结构指针 (输出)
 * @param filepath  配置文件路径
 * @return CONFIG_OK 成功, 其他为错误码
 */
config_error_t config_load_xml(ecnr_tuning_config_t *config, const char *filepath);

/**
 * @brief 将调音配置保存到XML文件
 * @param config    配置结构指针
 * @param filepath  配置文件路径
 * @return CONFIG_OK 成功, 其他为错误码
 */
config_error_t config_save_xml(const ecnr_tuning_config_t *config, const char *filepath);

/*============================================================================
 * INI/CONF格式配置解析器API (备选方案)
 *===========================================================================*/

/**
 * @brief 从INI/CONF文件加载调音配置
 * @param config    配置结构指针 (输出)
 * @param filepath  配置文件路径
 * @return CONFIG_OK 成功, 其他为错误码
 */
config_error_t config_load_ini(ecnr_tuning_config_t *config, const char *filepath);

/**
 * @brief 将调音配置保存到INI/CONF文件
 * @param config    配置结构指针
 * @param filepath  配置文件路径
 * @return CONFIG_OK 成功, 其他为错误码
 */
config_error_t config_save_ini(const ecnr_tuning_config_t *config, const char *filepath);

/*============================================================================
 * 配置辅助函数
 *===========================================================================*/

/**
 * @brief 从字符串解析场景类型
 */
ecnr_scene_t config_parse_scene(const char *str);

/**
 * @brief 从字符串解析MIC模式
 */
ecnr_mic_mode_t config_parse_mic_mode(const char *str);

/**
 * @brief 将场景类型转换为字符串
 */
const char* config_scene_to_string(ecnr_scene_t scene);

/**
 * @brief 将MIC模式转换为字符串
 */
const char* config_mic_mode_to_string(ecnr_mic_mode_t mode);

/**
 * @brief 获取配置解析错误描述
 */
const char* config_error_string(config_error_t err);

#ifdef __cplusplus
}
#endif

#endif /* ECNR_CONFIG_PARSER_H */
