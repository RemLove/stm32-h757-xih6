#ifndef __SDRAM_H
#define __SDRAM_H

#include "main.h"
#include "fmc.h"

/*
 * FMC SDRAM2 通道映射区起点。
 * 宏名 BANK6 来自 FMC 内部子 Bank 编号：SDRAM 控制器寄存器区
 * 在手册里叫 Bank5/6（FMC_Bank5_6_R_BASE），SDRAM2 对应 Bank6，
 * 所以工程里习惯把这块内存的地址宏命名为 BANK6_SDRAM_ADDR。
 */
#define BANK6_SDRAM_ADDR 0xD0000000UL

/* 刷新数
 *计算方法: 手册规定64ms每一行必须全部刷新一遍  现在有4bank 12行 2^12=4096       ->不用*bank，一次命令、四个 Bank 同时刷
 *刷新一行需要的时间: 64ms/4096=15.625us
 * 时钟频率是120Mhz，可以刷新120m*15.625us=1875次
 * 留20余量 取1855
 */
#define SDRAM_REFRESH_COUNT 1855U

/*  SDRAM 模式寄存器位段（JEDEC SDR SDRAM 标准布局） */
#define SDRAM_MODEREG_BURST_LENGTH_1 0x0000U
#define SDRAM_MODEREG_BURST_LENGTH_2 0x0001U
#define SDRAM_MODEREG_BURST_LENGTH_4 0x0002U
#define SDRAM_MODEREG_BURST_LENGTH_8 0x0003U
#define SDRAM_MODEREG_BURST_TYPE_SEQUENTIAL 0x0000U
#define SDRAM_MODEREG_BURST_TYPE_INTERLEAVED 0x0008U
#define SDRAM_MODEREG_CAS_LATENCY_2 0x0020U
#define SDRAM_MODEREG_CAS_LATENCY_3 0x0030U
#define SDRAM_MODEREG_OPERATING_MODE_STANDARD 0x0000U
#define SDRAM_MODEREG_WRITEBURST_MODE_PROGRAMMED 0x0000U
#define SDRAM_MODEREG_WRITEBURST_MODE_SINGLE 0x0200U

/* ---------- 对外函数 ---------- */
void sdram_init(void); /* 初始化总入口：命令序列 + 刷新计数 */

void sdram_initialization_sequence(void); /* 五步命令序列 */

uint8_t sdram_send_cmd(uint8_t bankx, uint8_t cmd, uint8_t refresh, uint16_t regval);

void sdram_test(void); /* 容量探测：写指纹 → 对指纹 */

#endif
