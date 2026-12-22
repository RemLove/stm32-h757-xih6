#ifndef __NORFLASH_H
#define __NORFLASH_H

/* ============================================================
 * norflash.h —— W25Q 系列 SPI NOR Flash 器件层（对外接口）
 *
 * 整体思路：
 *   器件层只认识"指令表"和"时序规则"，不碰 QSPI 寄存器。
 *   所有总线动作都通过 qspi.c 的三个函数完成：
 *     qspi_send_cmd / qspi_receive / qspi_transmit
 *
 * Flash 的物理特性决定了三个必须遵守的规则：
 *   1. 写之前必须先擦：Flash 只能把 1 改成 0，擦除才能变回全 0xFF
 *   2. 擦除按扇区：最小擦除单位 4KB，不能只擦几个字节
 *   3. 编程按页：一次最多写 256 字节，且地址不能跨页
 * ============================================================ */

#include "main.h"

/*
 * 芯片 ID 宏（0x90 指令返回的 Manufacturer+Device ID）。
 * 注意：这是 0x90 的 Device ID 体系；JEDEC(0x9F) 的第三字节
 * 是容量码，数值差一档：W25Q128 的 JEDEC 容量码是 0x18，
 * W25Q256 是 0x19（别拿这套宏去比 JEDEC 的字节）。
 * 板子也可能焊博雅(BY)/诺存(NM)的兼容片，所以列出多个厂商。
 */
#define W25Q80 0xEF13U
#define W25Q16 0xEF14U
#define W25Q32 0xEF15U
#define W25Q64 0xEF16U
#define W25Q128 0xEF17U
#define W25Q256 0xEF18U
#define BY25Q64 0x6816U
#define BY25Q128 0x6817U
#define BY25Q256 0x6818U
#define NM25Q64 0x5216U
#define NM25Q128 0x5217U

/* 几何参数（W25Q 全系一致） */
#define NORFLASH_SECTOR_SIZE 4096U                  /* 扇区 4KB，擦除最小单位 */
#define NORFLASH_PAGE_SIZE 256U                     /* 页 256B，编程最大单位 */
#define NORFLASH_SIZE_W25Q256 (32U * 1024U * 1024U) /* W25Q256 总容量 32MB */

/* 当前识别到的芯片型号（norflash_init 里赋值，0 表示没认出来） */
extern uint16_t g_norflash_type;

/* ---------- W25Q 指令集（与 Winbond 手册对应） ---------- */
#define FLASH_WriteEnable 0x06U      /* 写使能：每次擦/编程/写SR前必须先发 */
#define FLASH_WriteDisable 0x04U     /* 写禁用 */
#define FLASH_ReadStatusReg1 0x05U   /* 读 SR1：bit0 是 BUSY */
#define FLASH_ReadStatusReg2 0x35U   /* 读 SR2：bit1 是 QE */
#define FLASH_ReadStatusReg3 0x15U   /* 读 SR3：bit1 是 ADS(4字节地址模式) */
#define FLASH_WriteStatusReg1 0x01U  /* 写 SR1 */
#define FLASH_WriteStatusReg2 0x31U  /* 写 SR2（W25Q 专用指令，不是 0x01 连发） */
#define FLASH_WriteStatusReg3 0x11U  /* 写 SR3 */
#define FLASH_FastReadQuad 0xEBU     /* 四线快读：4线地址+Dummy+4线数据 */
#define FLASH_PageProgramQuad 0x32U  /* 四线页编程：1线地址+4线数据 */
#define FLASH_SectorErase 0x20U      /* 4KB 扇区擦除 */
#define FLASH_ChipErase 0xC7U        /* 整片擦除（很慢，慎用） */
#define FLASH_ManufactDeviceID 0x90U /* 读厂商+设备 ID（带 24 位地址） */
#define FLASH_JedecDeviceID 0x9FU    /* 读 JEDEC ID（3 字节，无地址） */
#define FLASH_Enable4ByteAddr 0xB7U  /* 进入 4 字节地址模式（W25Q256 用） */

/* ---------- 对外函数 ---------- */
uint8_t norflash_init(void);                       /* 0 成功，1 未识别 */
uint32_t norflash_read_jedec_id(void);             /* 返回 24 位 JEDEC */
uint16_t norflash_read_id(void);                   /* 返回 16 位 0x90 ID */
void norflash_qe_enable(void);                     /* 打开 QE 位 */
void norflash_qspi_disable(void);                  /* 关闭 QE 位（调试用） */
void norflash_write_enable(void);                  /* 发 0x06 */
void norflash_write_disable(void);                 /* 发 0x04 */
uint8_t norflash_read_sr(uint8_t regno);           /* 读状态寄存器 1~3 */
void norflash_write_sr(uint8_t regno, uint8_t sr); /* 写状态寄存器 1~3 */
void norflash_erase_chip(void);                    /* 整片擦除，很慢 */
void norflash_erase_sector(uint32_t saddr);        /* 擦扇区，saddr 是扇区号 */
void norflash_read(uint8_t *pbuf, uint32_t addr, uint32_t datalen);
void norflash_write_nocheck(uint8_t *pbuf, uint32_t addr, uint32_t datalen);
void norflash_write(uint8_t *pbuf, uint32_t addr, uint32_t datalen);

#endif
