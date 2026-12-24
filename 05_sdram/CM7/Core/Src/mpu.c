#include "mpu.h"

/*
 * 通用"设一个 MPU 区域"封装。
 * 流程固定三步：Disable → ConfigRegion → Enable。
 * 原因：MPU 处于使能状态时修改区域配置行为未定义，
 * 所以每次配置前先关、配完再开。
 */
uint8_t mpu_set_protection(uint32_t baseaddr, uint32_t size, uint32_t rnum,
                           uint8_t de, uint8_t ap, uint8_t sen, uint8_t cen, uint8_t ben)
{
    MPU_Region_InitTypeDef mpu_region_init_handle;

    HAL_MPU_Disable(); /* 配置期间必须关 MPU */

    mpu_region_init_handle.Enable = MPU_REGION_ENABLE;
    mpu_region_init_handle.Number = rnum;                 /* 区域编号 */
    mpu_region_init_handle.BaseAddress = baseaddr;        /* 基地址 */
    mpu_region_init_handle.Size = size;                   /* 区域大小 */
    mpu_region_init_handle.SubRegionDisable = 0x00U;      /* 8 个子区域全启用 */
    mpu_region_init_handle.TypeExtField = MPU_TEX_LEVEL0; /* 普通内存类型 */
    mpu_region_init_handle.AccessPermission = ap;         /* 访问权限 */
    mpu_region_init_handle.DisableExec = de;              /* 0=可执行 1=禁止执行 */
    mpu_region_init_handle.IsShareable = sen;             /* 可共享（多主设备） */
    mpu_region_init_handle.IsCacheable = cen;             /* 可缓存 */
    mpu_region_init_handle.IsBufferable = ben;            /* 可缓冲（写合并） */

    HAL_MPU_ConfigRegion(&mpu_region_init_handle);
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT); /* 特权模式 + 默认背景映射 */

    return 0;
}

/*
 * 一次性定义整片内存地图的属性。
 * 关键两条：
 *   0xD0000000（SDRAM 32MB）可缓存可缓冲 → CPU 访问走 Cache 提速；
 *   0x80000000 禁止执行 → 程序跑飞跳进该区域会确定性异常，
 *   而不是执行垃圾数据。
 * 注意：区域基地址必须按区域大小对齐（32MB 的 0xD0000000、
 * 256MB 的 0x80000000 都满足），否则 MPU 配置无效。
 */
void mpu_memory_protection(void)
{
    mpu_set_protection(0x20000000U, MPU_REGION_SIZE_128KB, MPU_REGION_NUMBER1, 0,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_CACHEABLE, MPU_ACCESS_BUFFERABLE); /* DTCM */

    mpu_set_protection(0x24000000U, MPU_REGION_SIZE_512KB, MPU_REGION_NUMBER2, 0,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_CACHEABLE, MPU_ACCESS_BUFFERABLE); /* AXI SRAM */

    mpu_set_protection(0x30000000U, MPU_REGION_SIZE_512KB, MPU_REGION_NUMBER3, 0,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_CACHEABLE, MPU_ACCESS_BUFFERABLE); /* SRAM1~3 */

    mpu_set_protection(0x38000000U, MPU_REGION_SIZE_64KB, MPU_REGION_NUMBER4, 0,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_CACHEABLE, MPU_ACCESS_BUFFERABLE); /* SRAM4 */

    mpu_set_protection(0x60000000U, MPU_REGION_SIZE_64MB, MPU_REGION_NUMBER5, 0,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_NOT_BUFFERABLE); /* FMC 外设区 */

    mpu_set_protection(0xD0000000U, MPU_REGION_SIZE_32MB, MPU_REGION_NUMBER6, 0,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_CACHEABLE, MPU_ACCESS_BUFFERABLE); /* SDRAM 32MB */

    mpu_set_protection(0x80000000U, MPU_REGION_SIZE_256MB, MPU_REGION_NUMBER7, 1,
                       MPU_REGION_FULL_ACCESS, MPU_ACCESS_NOT_SHAREABLE,
                       MPU_ACCESS_NOT_CACHEABLE, MPU_ACCESS_NOT_BUFFERABLE); /* NAND 区，XN */
}
