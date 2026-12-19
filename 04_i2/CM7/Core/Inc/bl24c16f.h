#ifndef __BL24C16F_H
#define __BL24C16F_H

#include "i2c.h"

// 总大小 页大小 块大小 写时间 超时时间 从机地址 最大有效地址
// 块：高三位 代表8个块
#define BL24C16F_TOTOLE_SIZE (2048U)
#define BL24C16F_PAGE_SIZE (16U)
#define BL24C16F_BLOCK_SIZE (256U)
#define BL24C16F_WRITE_TIME_MS (3U)
#define BL24C16F_DEFAUAL_TIMEOUT (100U)
// 从机地址 十一位 前四位固定 1010 0000
#define BL24C16F_BASE_ADDRESS (0xA0)
#define BL24C16F_MAX_ADDRESS (BL24C16F_TOTOLE_SIZE - 1)

typedef struct
{
    I2C_HandleTypeDef *hi2c;
} BL24C16F_HandleTypeDef;

void BL24C16F_Init(BL24C16F_HandleTypeDef *hdev);
void BL24C16F_IsRead(BL24C16F_HandleTypeDef *hdev, uint32_t timeout);
// 读一个字节 读哪的 放在哪
void BL24C16F_ReadByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data);
// 写一个字节 写在哪 写啥
void BL24C16F_WriteByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data);

// 读多个字节 读哪的 读几个 放在哪
void BL24C16F_ReadByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data, uint16_t len);
// 写多个字节 写在哪 写几个 写啥
void BL24C16F_WriteByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data, uint16_t len);
#endif