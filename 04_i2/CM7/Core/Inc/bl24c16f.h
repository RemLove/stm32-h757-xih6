#ifndef __BL24C16F_H
#define __BL24C16F_H

#include "i2c.h"

typedef struct
{
    I2C_HandleTypeDef *hi2c;
    uint32_t timeout;
} BL24C16F_HandleTypeDef;

void BL24C16F_Init(BL24C16F_HandleTypeDef *hdev, I2C_HandleTypeDef *hi2c);
// 检查设备是否在线
HAL_StatusTypeDef BL24C16F_IsReady(BL24C16F_HandleTypeDef *hdev);

// 读多个字节 读哪的 读几个 放在哪
HAL_StatusTypeDef BL24C16F_Read(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data, uint16_t len);
// 读一个字节 读哪的 放在哪
HAL_StatusTypeDef BL24C16F_ReadByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data);

// 写多个字节 写在哪 写几个 写啥
HAL_StatusTypeDef BL24C16F_Write(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data, uint16_t len);
// 写一个字节 写在哪 写啥
HAL_StatusTypeDef BL24C16F_WriteByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data);

#endif