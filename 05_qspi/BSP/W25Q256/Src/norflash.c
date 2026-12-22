#include "norflash.h"

/* ============================================================
 * norflash.c —— W25Q 系列 SPI NOR Flash 器件层实现
 *
 * 整体思路：
 *   本文件是"器件层"，只认识 W25Q 的指令表和时序规则，
 *   所有总线动作都通过 qspi.c 的三个函数完成：
 *     qspi_send_cmd()   发命令阶段（指令/地址/Dummy）
 *     qspi_receive()    数据阶段：收
 *     qspi_transmit()   数据阶段：发
 *   换一颗兼容指令集的 Flash 芯片时，只需要改本文件的
 *   ID 判断和指令宏，qspi.c 不用动。
 *
 * Flash 物理特性决定的三条硬规则（写代码时时刻记住）：
 *   1. 写之前必须先擦：Flash 只能把 1 改成 0，只有擦除能变回 0xFF
 *   2. 擦除按扇区：最小擦除单位 4KB（Sector），不能只擦几个字节
 *   3. 编程按页：一次最多 256 字节（Page），且地址不能跨页边界
 *
 * 初始化流程（norflash_init）：
 *   ① 0x9F 读 JEDEC     —— 单线就能读，不依赖 QE，最可靠的探活手段
 *   ② 打开 QE 位         —— QE=1 后 IO2/IO3 才能当数据线，四线操作的前提
 *   ③ 0x90 读 Device ID —— 第二重确认芯片型号
 *   ④ W25Q256(32MB)     —— 24 位地址最大只能寻址 16MB，必须切 4 字节地址模式
 * ============================================================ */
#include "qspi.h"
#include <stdio.h>

/* 当前识别到的芯片型号（norflash.h 里的宏值），0 = 未识别 */
uint16_t g_norflash_type = 0U;

/*
 * 地址字段长度：2 = 24 位地址，3 = 32 位地址。
 * W25Q128 及以下容量 <= 16MB，24 位地址够用；
 * W25Q256 是 32MB，超出 24 位寻址范围，必须用 32 位。
 * norflash_init() 里按芯片型号赋值，之后所有带地址的命令
 * 都用 QSPI_MAKE_MODE(..., s_norflash_addrw, ...) 拼进 mode。
 * volatile：它只在 init 里被写、在所有读写函数里被读，
 * 加上是为防编译器优化做出错误的缓存假设（单任务下实际无影响）。
 */
static volatile uint8_t s_norflash_addrw = 2U;

/*
 * 扇区缓存：norflash_write() 做"读-改-写"时暂存整个 4KB 扇区。
 * 静态分配在 .bss，占 4KB RAM——H7 内存大，直接给。
 * 注意：该缓存只在 norflash_write() 内部使用，没有重入保护，
 * 多任务环境里要加互斥锁（本实验裸机调用，先不加）。
 */
static uint8_t s_norflash_sector_buf[NORFLASH_SECTOR_SIZE];

/* 前置声明：norflash_write_page 和 wait_busy 只在文件内部用 */
static void norflash_wait_busy(uint32_t timeout_ms);
static void norflash_write_page(uint8_t *pbuf, uint32_t addr, uint16_t datalen);

/*
 * norflash_wait_busy —— 等待 Flash 内部操作结束
 *
 * 原理：Flash 收到擦除/编程/写SR命令后会自己忙一段时间，
 *       期间 SR1 的 bit0(BUSY)=1，期间除"读状态"以外的命令都被忽略。
 *       所以每个耗时命令之后必须等 BUSY 清零才能进行下一步。
 *
 * 参数：timeout_ms 超时毫秒数，按操作类型给：
 *       页编程几 ms / 扇区擦几百 ms / 整片擦几十秒
 *
 * 边界：必须给超时。文档版这里是 while(1) 死等，芯片没焊好、
 *       接触不良或 QE 没开导致命令失败时，程序会永远卡死在这里。
 *       超时后直接返回，上层通过后续读回数据的对错去发现异常。
 */
static void norflash_wait_busy(uint32_t timeout_ms)
{
    uint32_t start = HAL_GetTick(); /* 记录进入时刻（SysTick 毫秒计数） */

    while ((norflash_read_sr(1) & 0x01U) != 0U) /* SR1 bit0：1=忙 */
    {
        if ((HAL_GetTick() - start) > timeout_ms) /* 无符号减法，跨 tick 溢出也安全 */
        {
            break; /* 超时放弃等待 */
        }
    }
}

/*
 * norflash_type_from_jedec —— 用 JEDEC 容量字节推芯片型号
 *
 * JEDEC(0x9F) 返回 3 字节：[厂商][类型][容量码]
 *   厂商字节：0xEF = Winbond（博雅 0x68、诺存 0x52 这里不处理）
 *   容量码：  0x16=W25Q32  0x17=W25Q64  0x18=W25Q128  0x19=W25Q256
 *
 * 重要：容量码和 norflash.h 里那套 0x90 Device ID 宏数值差一档！
 *   （W25Q128 的 JEDEC 容量码是 0x18，0x90 Device ID 是 0xEF17）
 *   文档版把 0x18 映射成 W25Q256 是错的，这里已修正：
 *   0x18 应该是 W25Q128，0x19 才是 W25Q256。
 *
 * 返回：型号宏值；0 = 厂商不是 0xEF，没认出来。
 */
static uint16_t norflash_type_from_jedec(uint32_t jedec)
{
    if (((jedec >> 16) & 0xFFU) != 0xEFU) /* 高字节：厂商 ID */
    {
        return 0;
    }

    switch (jedec & 0xFFU) /* 低字节：容量码 */
    {
    case 0x19U:
        return W25Q256;
    case 0x18U:
        return W25Q128;
    case 0x17U:
        return W25Q64;
    case 0x16U:
        return W25Q32;
    default:
        return 0;
    }
}

/*
 * norflash_resolve_chip_id —— 综合两种 ID 定型号
 *
 * 判断顺序：
 *   1. 先看 0x90 的 Device ID：能直接命中 W25Q/BY25Q 的 128/256
 *      （板子焊兼容片时走这条路）
 *   2. 不中再用 JEDEC 容量码兜底（只认 Winbond 0xEF）
 */
static uint16_t norflash_resolve_chip_id(uint32_t jedec, uint16_t id90)
{
    if (id90 == W25Q128 || id90 == W25Q256 ||
        id90 == BY25Q128 || id90 == BY25Q256)
    {
        return id90;
    }

    return norflash_type_from_jedec(jedec);
}

/*
 * norflash_init —— 初始化外部 NOR Flash（上电后调用一次）
 *
 * 返回：0 成功；1 未识别到支持的芯片
 * 前提：MX_QUADSPI_Init() 已被 main 调用（CubeMX 生成的那次）
 *
 * 边界：init 内部没有喂狗逻辑；本实验工程已去掉 IWDG。
 *       如果你的工程开着看门狗，擦除/等待期间记得处理喂狗。
 */
uint8_t norflash_init(void)
{
    uint8_t temp;   /* 暂存状态寄存器值 */
    uint32_t jedec; /* 24 位 JEDEC ID */
    uint16_t id90;  /* 16 位 0x90 Device ID */

    /* ① 读 JEDEC：单线指令+单线收 3 字节，无地址，不需要 QE */
    jedec = norflash_read_jedec_id();

    /* ② 打开 QE 位：QE=1 后 IO2/IO3 才是数据线，四线命令的前提 */
    norflash_qe_enable();

    /* ③ 读 0x90 Device ID：第二重确认（W25Q256 板预期 0xEF18） */
    id90 = norflash_read_id();

    /* 综合两种 ID 定型号 */
    g_norflash_type = norflash_resolve_chip_id(jedec, id90);

    if (g_norflash_type == W25Q256 || g_norflash_type == BY25Q256)
    {
        /* ---- 32MB 芯片：切到 4 字节地址模式 ---- */
        s_norflash_addrw = 3U;

        /*
         * SR3 的 ADS 位(bit1)=1 表示 4 字节地址模式。
         * 先读 SR3，ADS 还是 0 就置 1 写回去。
         * 注意：写 SR3 前必须 WREN；非易失位写入需要一点时间。
         */
        temp = norflash_read_sr(3);
        if ((temp & (1U << 1)) == 0U)
        {
            norflash_write_enable();
            temp |= (uint8_t)(1U << 1);
            norflash_write_sr(3, temp);
            HAL_Delay(20);
        }

        /*
         * 再发 EN4B(0xB7) 双保险：硬件直接切到 4 字节地址模式。
         * 就算上面写 SR3 因位定义差异没生效，这一条也能切过去。
         * 代价：每次上电都要重新切（断电不保存就再切一次，无所谓）。
         */
        norflash_write_enable();
        qspi_send_cmd(FLASH_Enable4ByteAddr, 0,
                      QSPI_MAKE_MODE(1, 0, 0, 0), 0);
    }
    else if (g_norflash_type != 0U)
    {
        /* 16MB 及以下：24 位地址够用 */
        s_norflash_addrw = 2U;
    }
    /* g_norflash_type == 0：什么都不切，靠打印去排查 */

    /* 打印识别结果，上板后核对：JEDEC 预期 0xEF4019，0x90 预期 0xEF18 */
    printf("NOR Flash JEDEC: 0x%06lX, ID(0x90): 0x%04X, type: 0x%04X, addr: %u-bit\r\n",
           (unsigned long)jedec, id90, g_norflash_type,
           (unsigned int)(s_norflash_addrw * 8U + 8U));

    return (g_norflash_type != 0U) ? 0U : 1U;
}

/*
 * norflash_qe_enable —— 打开 QE 位（SR2 bit1）
 *
 * QE=1 后 IO2/IO3 从 /WP、/HOLD 复用脚变成纯数据线，
 * 这是所有四线命令（0xEB 读 / 0x32 写）能工作的前提。
 * 边界：QE 已经是 1 就不要再写，重复写状态寄存器没有必要。
 */
void norflash_qe_enable(void)
{
    uint8_t sr2 = norflash_read_sr(2);

    if ((sr2 & 0x02U) == 0U) /* 检查 bit1（QE） */
    {
        norflash_write_enable();   /* 写 SR 前必须 WREN，硬件规则 */
        sr2 |= (uint8_t)(1U << 1); /* 置 QE 位 */
        norflash_write_sr(2, sr2); /* 走 0x31 写 SR2 */
    }
}

/*
 * norflash_qspi_disable —— 关闭 QE 位
 * 一般不用。留作调试：想把芯片当普通单线 SPI 访问时切回去
 * （QE=0 时 IO2/IO3 恢复 /WP、/HOLD 功能）。
 */
void norflash_qspi_disable(void)
{
    uint8_t sr2 = norflash_read_sr(2);

    if ((sr2 & 0x02U) != 0U)
    {
        norflash_write_enable();
        sr2 &= (uint8_t)~(1U << 1);
        norflash_write_sr(2, sr2);
    }
}

/*
 * norflash_write_enable —— 发写使能 0x06
 * 擦除、页编程、写状态寄存器前都必须先发这一条，
 * 否则命令会被 Flash 硬件静默忽略（不报错，就是没效果）。
 * 时序：单线指令，无地址无数据无 Dummy。
 */
void norflash_write_enable(void)
{
    qspi_send_cmd(FLASH_WriteEnable, 0, QSPI_MAKE_MODE(1, 0, 0, 0), 0);
}

/* 写禁用 0x04，一般不用 */
void norflash_write_disable(void)
{
    qspi_send_cmd(FLASH_WriteDisable, 0, QSPI_MAKE_MODE(1, 0, 0, 0), 0);
}

/*
 * norflash_read_sr —— 读状态寄存器
 * 参数：regno 1=SR1(BUSY) 2=SR2(QE) 3=SR3(ADS)，其他值按 SR1 处理
 * 时序：单线指令 + 单线收 1 字节，无地址无 Dummy
 * 返回：寄存器当前值
 */
uint8_t norflash_read_sr(uint8_t regno)
{
    uint8_t cmd;
    uint8_t byte = 0; /* 收到的寄存器值 */

    switch (regno)
    {
    case 2:
        cmd = FLASH_ReadStatusReg2;
        break; /* 0x35 */
    case 3:
        cmd = FLASH_ReadStatusReg3;
        break; /* 0x15 */
    default:
        cmd = FLASH_ReadStatusReg1;
        break; /* 0x05 */
    }

    qspi_send_cmd(cmd, 0, QSPI_MAKE_MODE(1, 0, 0, 1), 0);
    qspi_receive(&byte, 1);
    return byte;
}

/*
 * norflash_write_sr —— 写状态寄存器
 * 参数：regno 同上；sr 要写入的完整寄存器值（先读后改，别盲写 0）
 * 注意：SR2/SR3 要用专用指令 0x31/0x11，
 *       不能像老 SPI Flash 那样用 0x01 连发两个字节。
 */
void norflash_write_sr(uint8_t regno, uint8_t sr)
{
    uint8_t cmd;

    switch (regno)
    {
    case 2:
        cmd = FLASH_WriteStatusReg2;
        break; /* 0x31 */
    case 3:
        cmd = FLASH_WriteStatusReg3;
        break; /* 0x11 */
    default:
        cmd = FLASH_WriteStatusReg1;
        break; /* 0x01 */
    }

    qspi_send_cmd(cmd, 0, QSPI_MAKE_MODE(1, 0, 0, 1), 0);
    qspi_transmit(&sr, 1);
}

/*
 * norflash_read_jedec_id —— 读 JEDEC ID（0x9F）
 * 返回 24 位拼好的 ID：[23:16]厂商 [15:8]类型 [7:0]容量码
 * W25Q256 板预期 0xEF4019。
 * 边界：Flash 没接好/时序不对时典型返回 0x000000 或 0xFFFFFF，
 *       这是排查硬件问题的第一现场。
 */
uint32_t norflash_read_jedec_id(void)
{
    uint8_t buf[3] = {0};

    qspi_send_cmd(FLASH_JedecDeviceID, 0, QSPI_MAKE_MODE(1, 0, 0, 1), 0);
    (void)qspi_receive(buf, 3);

    return ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2];
}

/*
 * norflash_read_id —— 读 0x90 Manufacturer/Device ID（诊断用）
 * 时序：单线指令 + 24 位地址 0x000000（单线）+ 单线收 2 字节
 * W25Q256 板预期返回 0xEF18。
 * 注意：这里的 Device ID 和 JEDEC 容量码不是同一套编号，
 *       W25Q256 的 0x90 ID 是 0x18，JEDEC 容量码是 0x19。
 */
uint16_t norflash_read_id(void)
{
    uint8_t temp[2] = {0};
    uint16_t deviceid;

    /* mode = 数据1线 | 地址24位 | 地址1线 | 指令1线 */
    qspi_send_cmd(FLASH_ManufactDeviceID, 0,
                  QSPI_MAKE_MODE(1, 1, 2, 1), 0);
    (void)qspi_receive(temp, 2);
    deviceid = (uint16_t)(((uint16_t)temp[0] << 8) | temp[1]);

    return deviceid;
}

/*
 * norflash_read —— 四线快读（0xEB），对外的主读接口
 * 参数：pbuf    数据缓冲区（轮询模式无对齐要求）
 *       addr    起始字节地址（W25Q256 下是 32 位）
 *       datalen 读取字节数
 * 时序：单线指令 → 四线地址(6时钟) → Dummy 6 → 四线数据
 *
 * Dummy=6 的来历：
 *   0xEB 的固定格式是"地址后跟 2 个模式位时钟 + 4 个 Dummy 时钟"。
 *   我们没发模式字节（qspi 层 AlternateByteMode 关闭），
 *   所以 DummyCycles 填 6，把这 6 个时钟全部空出来。
 *   给少了数据错位（读回来的字节按半字节错开），给多了只是稍慢。
 */
void norflash_read(uint8_t *pbuf, uint32_t addr, uint32_t datalen)
{
    qspi_send_cmd(FLASH_FastReadQuad, addr,
                  QSPI_MAKE_MODE(1, 3, s_norflash_addrw, 3), 6);
    qspi_receive(pbuf, datalen);
}

/*
 * norflash_write_page —— 页编程（文件内部函数，对外用 write 系列）
 *
 * 硬性规则（违反会数据错乱，硬件不报错）：
 *   datalen <= 256，且 addr 到 addr+datalen 不得跨 256 页边界。
 *   跨页时超出部分会回卷到本页开头，覆盖刚写的数据。
 *
 * 流程：WREN → 0x32（单线地址 + 四线数据，无 Dummy）→ 等 busy
 * 上层 norflash_write_nocheck 负责保证不跨页，本函数不管切页。
 */
static void norflash_write_page(uint8_t *pbuf, uint32_t addr, uint16_t datalen)
{
    norflash_write_enable(); /* 编程前必须 WREN */
    qspi_send_cmd(FLASH_PageProgramQuad, addr,
                  QSPI_MAKE_MODE(1, 1, s_norflash_addrw, 3), 0);
    qspi_transmit(pbuf, datalen); /* 数据阶段：4 线发出去 */
    norflash_wait_busy(10U);      /* 页编程典型 0.4ms，10ms 超时足够 */
}

/*
 * norflash_write_nocheck —— 无擦除检查写入
 *
 * 职责：只负责把任意长度、任意起始地址的数据按页切开逐页写，
 *       假定目标区域已经擦好（全 0xFF）。擦除由调用方负责。
 *
 * 切页算法：
 *   pageremain = 256 - (addr % 256)，即本页还能写多少字节；
 *   每写完一页，指针/地址/剩余长度一起前移，
 *   下一页可以写满 256（除非剩余长度不足）。
 *
 * 边界：datalen >= 1；datalen 为 0 时 while 里会先写 0 字节页，
 *       虽然不出错但没有意义，调用方应避免。
 */
void norflash_write_nocheck(uint8_t *pbuf, uint32_t addr, uint32_t datalen)
{
    /* 本页剩余可写字节数：页大小 - 页内偏移 */
    uint16_t pageremain = (uint16_t)(NORFLASH_PAGE_SIZE - (addr % NORFLASH_PAGE_SIZE));

    if (datalen <= pageremain)
    {
        pageremain = (uint16_t)datalen; /* 一页就能写完 */
    }

    while (1)
    {
        norflash_write_page(pbuf, addr, pageremain);

        if (datalen == pageremain) /* 最后一段写完，退出 */
        {
            break;
        }

        pbuf += pageremain;    /* 数据指针前移已写完的字节数 */
        addr += pageremain;    /* 地址同步前移 */
        datalen -= pageremain; /* 剩余待写字节数减少 */
        pageremain = (datalen > NORFLASH_PAGE_SIZE) ? NORFLASH_PAGE_SIZE : (uint16_t)datalen;
    }
}

/*
 * norflash_write —— 带擦除检查的写入（对外推荐的主写接口）
 *
 * 为什么需要"读-改-写"：
 *   Flash 只能把 1 写成 0，不能把 0 写成 1；恢复全 0xFF 只能擦，
 *   而擦除最小单位是 4KB 扇区，一擦就把整个扇区的旧数据清掉。
 *   所以要往"可能已经有数据"的位置写时，必须：
 *   把整个扇区先读到 RAM → 合并新数据 → 擦扇区 → 整扇区写回。
 *
 * 每轮处理一个扇区：
 *   ① 读当前扇区全部 4KB 到缓存
 *   ② 检查目标区域是否本来就是 0xFF
 *      ├─ 是：跳过擦除，直接按页写（省一次擦除时间）
 *      └─ 否：擦扇区 → 新数据合并进缓存 → 整扇区写回
 *   ③ 还有剩余数据就推进到下一个扇区开头继续
 *
 * 边界：整扇区写回时，目标范围之外的旧数据会被原样保留——
 *       这正是读-改-写的价值。跨多个扇区时逐扇区重复上述流程。
 */
void norflash_write(uint8_t *pbuf, uint32_t addr, uint32_t datalen)
{
    uint32_t secpos;    /* 当前扇区号 = addr / 4096 */
    uint16_t secoff;    /* 扇区内偏移 = addr % 4096 */
    uint16_t secremain; /* 本扇区从偏移处到结尾还剩多少字节 */
    uint16_t i;         /* 循环变量，兼作"是否需要擦除"的判断结果 */

    secpos = addr / NORFLASH_SECTOR_SIZE;
    secoff = (uint16_t)(addr % NORFLASH_SECTOR_SIZE);
    secremain = (uint16_t)(NORFLASH_SECTOR_SIZE - secoff);

    if (datalen <= secremain) /* 数据没有跨出本扇区 */
    {
        secremain = (uint16_t)datalen;
    }

    while (1)
    {
        /* ① 当前整个扇区读进缓存（无论后面擦不擦都需要） */
        norflash_read(s_norflash_sector_buf, secpos * NORFLASH_SECTOR_SIZE,
                      NORFLASH_SECTOR_SIZE);

        /* ② 扫描目标区域是否全 0xFF */
        for (i = 0; i < secremain; i++)
        {
            if (s_norflash_sector_buf[secoff + i] != 0xFFU)
            {
                break; /* 发现有旧数据，必须擦 */
            }
        }

        if (i < secremain) /* 循环没走完 = 有非 0xFF */
        {
            norflash_erase_sector(secpos); /* ③a 擦扇区 */

            /* 新数据合并进缓存（其余部分保留旧数据） */
            for (i = 0; i < secremain; i++)
            {
                s_norflash_sector_buf[secoff + i] = pbuf[i];
            }

            /* 从扇区首地址整 4KB 写回 */
            norflash_write_nocheck(s_norflash_sector_buf,
                                   secpos * NORFLASH_SECTOR_SIZE,
                                   NORFLASH_SECTOR_SIZE);
        }
        else
        {
            /* 目标区全是 0xFF：直接写，扇区里其他数据不受影响 */
            norflash_write_nocheck(pbuf, addr, secremain);
        }

        if (datalen == secremain) /* 最后一段处理完 */
        {
            break;
        }

        /* ③b 跨扇区：推进到下一个扇区开头，继续处理剩余数据 */
        secpos++;
        secoff = 0;
        pbuf += secremain;
        addr += secremain;
        datalen -= secremain;
        secremain = (datalen > NORFLASH_SECTOR_SIZE) ? NORFLASH_SECTOR_SIZE : (uint16_t)datalen;
    }
}

/*
 * norflash_erase_chip —— 整片擦除（0xC7）
 * 警告：W25Q256 整片擦除是几十秒量级，期间不能被复位，
 *       而且会把 32MB 全部清空。实验里尽量用扇区擦除。
 */
void norflash_erase_chip(void)
{
    norflash_write_enable();
    norflash_wait_busy(100U); /* WREN 之后理论上不忙，例行检查 */
    qspi_send_cmd(FLASH_ChipErase, 0, QSPI_MAKE_MODE(1, 0, 0, 0), 0);
    norflash_wait_busy(300000U); /* 超时给到 5 分钟量级 */
}

/*
 * norflash_erase_sector —— 擦除一个 4KB 扇区（0x20）
 * 参数：saddr 是扇区号（0、1、2...），不是字节地址，
 *       函数内部换算成扇区首地址 = saddr * 4096。
 * 时序：WREN → 0x20 + 扇区首地址（单线，24/32 位看 addrw）→ 等 busy
 * 边界：擦除没有"恢复"操作，数据擦了就是没了，确认目标扇区里
 *       没有要保留的数据再调。
 */
void norflash_erase_sector(uint32_t saddr)
{
    uint32_t addr = saddr * NORFLASH_SECTOR_SIZE; /* 扇区首字节地址 */

    norflash_write_enable();
    norflash_wait_busy(100U);
    qspi_send_cmd(FLASH_SectorErase, addr,
                  QSPI_MAKE_MODE(1, 1, s_norflash_addrw, 0), 0);
    norflash_wait_busy(1000U); /* 扇区擦除几百 ms 量级，1s 超时 */
}
