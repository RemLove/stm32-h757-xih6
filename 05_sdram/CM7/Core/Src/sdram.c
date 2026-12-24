#include "sdram.h"
#include "usart.h"
/* 初始化总入口：命令序列 + 刷新计数
 * sdram_init —— 初始化总入口
 * 调用时机：必须在 MX_FMC_Init() 之后（FMC 是发命令的司机，
 * 司机没上岗命令发不出去）、第一次访问 SDRAM 之前。
 * 做两件事：
 *   ① 发初始化命令序列，让芯片从上电未知状态进入可用状态；
 *   ② 设置自动刷新计数——之后 FMC 会硬件自动周期刷新，CPU 零负担。
 */
void sdram_init(void)
{
    /* 1.命令序列 */
    sdram_initialization_sequence();
    /* 2.刷新计数 */
    HAL_SDRAM_ProgramRefreshRate(&hsdram1, SDRAM_REFRESH_COUNT);
}

/*
 * 初始化命令序列（顺序硬约束，跳步或颠倒芯片不理你）：
 *
 * ① CLK 使能 + 延时 1ms
 *    上电后电源和时钟需要约 100µs 稳定期，HAL_Delay(1) 兜住。
 *
 * ② PALL（全部预充电）
 *    上电时不知道哪些 Bank 的哪些行处于打开状态，
 *    全部关一遍，扫清未知状态。
 *
 * ③ 自动刷新 ×8
 *    上电后电容状态不明，连续充 8 次（规格允许 1~15 次），
 *    把所有行的电荷补足。
 *
 * ④ LOAD_MODE（加载模式寄存器）
 *    立规矩：之后所有访问都按这套参数执行——
 *    突发长度 1、顺序突发、CAS 延迟 3、标准模式、写单次。
 *    坑：CAS 必须用 3（对齐 CubeMX 的 FMC_SDRAM_CAS_LATENCY_3）。
 */
void sdram_initialization_sequence(void)
{
    uint32_t temp = 0;

    sdram_send_cmd(1, FMC_SDRAM_CMD_CLK_ENABLE, 1, 0);
    HAL_Delay(1);

    sdram_send_cmd(1, FMC_SDRAM_CMD_PALL, 1, 0);
    sdram_send_cmd(1, FMC_SDRAM_CMD_AUTOREFRESH_MODE, 8, 0);

    temp = (uint32_t)SDRAM_MODEREG_BURST_LENGTH_1 |
           SDRAM_MODEREG_BURST_TYPE_SEQUENTIAL |
           SDRAM_MODEREG_CAS_LATENCY_3 |
           SDRAM_MODEREG_OPERATING_MODE_STANDARD |
           SDRAM_MODEREG_WRITEBURST_MODE_SINGLE;

    sdram_send_cmd(1, FMC_SDRAM_CMD_LOAD_MODE, 1, (uint16_t)temp); // 最后一个参数只有十三位，不会丢数据
}

/*
 * sdram_send_cmd —— 命令信使
 *
 * 参数：
 *   bankx   1 = SDRAM2 通道（SDNE1 片选，映射 0xD0000000）。
 *           ST 命名坑：引脚编号 SDNE1 与 HAL 目标编号差一位——
 *           "SDRAM 2"（SDNE1）对应 FMC_SDRAM_CMD_TARGET_BANK2，
 *           所以这里传 1。
 *   cmd     FMC_SDRAM_CMD_CLK_ENABLE / PALL / AUTOREFRESH_MODE /
 *           LOAD_MODE 四种（已核对 ll_fmc.h 第 795 行起存在）
 *   refresh AUTOREFRESH 命令时 = 连刷次数（规格允许 1~15）；
 *           其他命令下该字段无效
 *   regval  LOAD_MODE 命令时 = 模式寄存器值；其他命令下无效
 *
 * 返回：0 成功；1 失败（HAL 超时 0x1000ms）
 */
uint8_t sdram_send_cmd(uint8_t bankx, uint8_t cmd, uint8_t refresh, uint16_t regval)
{
    uint32_t target_bank;
    FMC_SDRAM_CommandTypeDef command;

    if (bankx == 0)
    {
        target_bank = FMC_SDRAM_CMD_TARGET_BANK1;
    }
    else
    {
        target_bank = FMC_SDRAM_CMD_TARGET_BANK2;
    }

    command.CommandMode = cmd;               /* 命令类型 */
    command.CommandTarget = target_bank;     /* 发给哪个 SDRAM 通道 */
    command.AutoRefreshNumber = refresh;     /* 连续自刷新次数 */
    command.ModeRegisterDefinition = regval; /* 模式寄存器值 */

    if (HAL_SDRAM_SendCommand(&hsdram1, &command, 0x1000U) == HAL_OK)
    {
        return 0;
    }
    return 1;
}

/*
 * sdram_test —— 容量探测：写指纹 → 对指纹
 *
 * 原理：
 *   把 32MB 按 16KB 一块切分（共 2048 块），
 *   第一遍往每块写一个递增编号（块 0 写 0、块 1 写 1……）；
 *   第二遍按同样步长读回，编号必须连续递增。
 *   第一次不递增的位置 = 实际可靠容量的边界。
 *
 * 用途：验证地址映射正确、全容量可达、无坏区；
 *       同时把估算容量一路打印出来。
 *
 * 边界与局限：
 *   ① 16KB 步长只测到"每块第一个字"，不是逐 bit 内存测试；
 *   ② volatile 必须加——否则编译器优化掉指针读写，测试形同虚设；
 *   ③ i==0 特判记录起始值 sval，后续块用"大于 sval"判断递增链。
 */
void sdram_test(void)
{
    uint32_t i;        /* 字节偏移，步长 16KB */
    uint32_t temp = 0; /* 写阶段：编号；读阶段：读回值 */
    uint32_t idx = 0;  /* 期望读回的编号；失败时 = 连续正确的块数 */

    /* 第一遍：块 0 写 0，块 1 写 1 …… 块 2047 写 2047 */
    for (i = 0; i < 32U * 1024U * 1024U; i += 16U * 1024U)
    {
        *(volatile uint32_t *)(BANK6_SDRAM_ADDR + i) = temp;
        temp++;
    }

    /* 第二遍：逐块比对，必须与期望编号完全相等 */
    for (i = 0; i < 32U * 1024U * 1024U; i += 16U * 1024U)
    {
        temp = *(volatile uint32_t *)(BANK6_SDRAM_ADDR + i);
        if (temp != idx)
        {
            printf("SDRAM mismatch @0x%08lX: expect %lu, read %lu\r\n",
                   (unsigned long)(BANK6_SDRAM_ADDR + i),
                   (unsigned long)idx, (unsigned long)temp);
            break;
        }
        idx++;
    }

    printf("SDRAM Capacity: %lu KB (%lu MB)\r\n",
           (unsigned long)(idx * 16U), (unsigned long)(idx / 64U));
}
