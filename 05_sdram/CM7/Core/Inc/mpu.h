#ifndef __MPU_H
#define __MPU_H

#include "main.h"

/*
 * mpu_set_protection 参数说明：
 * baseaddr 区域基地址（必须按 size 对齐，否则配置无效）
 * size     区域大小（2 的幂，用 MPU_REGION_SIZE_xxx 宏）
 * rnum     区域编号 0~7（每个编号只能用一次）
 * de       0=允许执行 1=禁止执行(XN)
 * ap       访问权限（MPU_REGION_FULL_ACCESS 等）
 * sen/cen/ben  可共享 / 可缓存 / 可缓冲，各传 0 或 1
 */
uint8_t mpu_set_protection(uint32_t baseaddr, uint32_t size, uint32_t rnum,
                           uint8_t de, uint8_t ap, uint8_t sen, uint8_t cen, uint8_t ben);
void mpu_memory_protection(void);

#endif /* BSP_MPU_H */
