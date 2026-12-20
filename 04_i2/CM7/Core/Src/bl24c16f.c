#include "bl24c16f.h"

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

// 得到设备地址
static uint16_t BL24C16F_GetDevAddr(uint16_t addr)
{
    return (BL24C16F_BASE_ADDRESS | ((addr >> 8 & (0x07)) << 1));
}
// 等待写时间
static HAL_StatusTypeDef BL24C16F_WiteWriteCycle(BL24C16F_HandleTypeDef *hdev, uint16_t addr)
{
    uint32_t start_time = HAL_GetTick();
    uint16_t dev_addr = BL24C16F_GetDevAddr(addr);
    while (HAL_I2C_IsDeviceReady(hdev->hi2c, dev_addr, 1, BL24C16F_DEFAUAL_TIMEOUT) != HAL_OK) // 如果设备不在线
    {
        if (HAL_GetTick() - start_time >= hdev->timeout)
        {
            return HAL_TIMEOUT;
        }
    }
    // 设备在线
    return HAL_OK;
}
// 检查要写的参数
static HAL_StatusTypeDef BL24C16F_CheckParams(uint16_t addr, uint16_t len)
{
    if ((len == 0U) || ((uint32_t)addr + len) > BL24C16F_TOTOLE_SIZE)
    {
        return HAL_ERROR;
    }
    return HAL_OK;
}

/*                     对外接口                            */
// 初始化 绑定句柄
void BL24C16F_Init(BL24C16F_HandleTypeDef *hdev, I2C_HandleTypeDef *hi2c)
{
    hdev->hi2c = hi2c;
    hdev->timeout = BL24C16F_DEFAUAL_TIMEOUT;
}
// 检查设备是否在线
HAL_StatusTypeDef BL24C16F_IsReady(BL24C16F_HandleTypeDef *hdev)
{
    if (hdev == NULL || hdev->hi2c == NULL)
    {
        return HAL_ERROR;
    }
    return HAL_I2C_IsDeviceReady(hdev->hi2c, BL24C16F_BASE_ADDRESS, 3, hdev->timeout);
}

// 读多个字节 读哪的 读几个 放在哪 返回运行结果 读的数据放在data缓冲区
HAL_StatusTypeDef BL24C16F_Read(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data, uint16_t len)
{
    HAL_StatusTypeDef status;
    /* 检查边界 */
    if ((hdev == NULL) || (hdev->hi2c == NULL) || (data == NULL))
    {
        return HAL_ERROR;
    }

    while (len)
    {
        /* 计算当前addr光标在block的位置和要读的len是否能一次读完 */
        uint16_t block_remain = BL24C16F_BLOCK_SIZE - (addr & (BL24C16F_BLOCK_SIZE - 1));
        uint16_t chuck = (len < block_remain) ? len : block_remain;
        uint16_t dev_addr = BL24C16F_GetDevAddr(addr);
        status = HAL_I2C_Mem_Read(hdev->hi2c, dev_addr,
                                  (uint16_t)(addr & (0xFF)),
                                  I2C_MEMADD_SIZE_8BIT,
                                  data, chuck,
                                  hdev->timeout);
        if (status != HAL_OK)
        {
            return status;
        }
        // 偏移
        len -= chuck;
        data += chuck;
        addr += chuck;
    }
    return HAL_OK;
}

// 读一个字节 读哪的 放在哪
HAL_StatusTypeDef BL24C16F_ReadByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data)
{
    return BL24C16F_Read(hdev, addr, data, 1);
}

// 写多个字节 写在哪 写几个 写啥
HAL_StatusTypeDef BL24C16F_Write(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data, uint16_t len)
{
    HAL_StatusTypeDef status;
    /* 检查边界 */
    if ((hdev == NULL) || (hdev->hi2c == NULL) || (data == NULL))
    {
        return HAL_ERROR;
    }
    /* 检查参数 */
    status = BL24C16F_CheckParams(addr, len);
    if (status != HAL_OK)
    {
        return status;
    }
    while (len)
    {
        /* 计算当前addr光标在block的位置和要读的len是否能一次写完 放在跨页(16字节) */
        uint16_t page_remain = BL24C16F_PAGE_SIZE - (addr & (BL24C16F_PAGE_SIZE - 1));
        uint16_t chuck = (len < page_remain) ? len : page_remain;
        uint16_t dev_addr = BL24C16F_GetDevAddr(addr);
        status = HAL_I2C_Mem_Write(hdev->hi2c, dev_addr,
                                   (uint16_t)(addr & (0xFF)),
                                   I2C_MEMADD_SIZE_8BIT,
                                   data, chuck,
                                   hdev->timeout);

        if (status != HAL_OK)
        {
            return status;
        }
        /* 等待写完 */
        status = BL24C16F_WiteWriteCycle(hdev, addr);
        if (status != HAL_OK)
        {
            return status;
        }
        // 偏移
        len -= chuck;
        data += chuck;
        addr += chuck;
    }
    return status;
}
// 写一个字节 写在哪 写啥
HAL_StatusTypeDef BL24C16F_WriteByte(BL24C16F_HandleTypeDef *hdev, uint16_t addr, uint8_t *data)
{
    return BL24C16F_Write(hdev, addr, data, 1);
}
