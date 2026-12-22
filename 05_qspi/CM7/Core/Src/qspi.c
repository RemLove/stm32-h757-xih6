#include "qspi.h"

/* ===================== qspi.c ===================== */
#include "qspi.h"

#define QSPI_HANDLE (&hqspi) /* CubeMX 生成的句柄 */

/* 中止上一次传输，防止状态残留 */
static void qspi_abort(void)
{
    (void)HAL_QSPI_Abort(QSPI_HANDLE);
}

/* 轮询 SR 里某个标志位，sta=期望电平，wtime=最大轮询次数；0 成功 1 超时 */
uint8_t qspi_wait_flag(uint32_t flag, uint8_t sta, uint32_t wtime)
{
    while (wtime--)
    {
        uint8_t flagsta = (QUADSPI->SR & flag) ? 1U : 0U;
        if (flagsta == sta)
        {
            return 0;
        }
    }
    return 1;
}

/* 发命令阶段（指令/地址/Dummy），数据阶段交给 receive/transmit */
void qspi_send_cmd(uint8_t cmd, uint32_t addr, uint8_t mode, uint8_t dmcycle)
{
    QSPI_CommandTypeDef cmdcfg = {0};

    qspi_abort();

    cmdcfg.Instruction = cmd;                             /* 指令字节，如 0x9F */
    cmdcfg.Address = addr;                                /* 地址字段，位宽由 AddressSize 决定 */
    cmdcfg.DummyCycles = dmcycle;                         /* 空周期数 */
    cmdcfg.SIOOMode = QSPI_SIOO_INST_EVERY_CMD;           /* 每条命令都发指令 */
    cmdcfg.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE; /* 不发交替字节 */
    cmdcfg.DdrMode = QSPI_DDR_MODE_DISABLE;               /* 不用双倍速率 */
    cmdcfg.DdrHoldHalfCycle = QSPI_DDR_HHC_ANALOG_DELAY;

    /* [1:0] 指令线数 */
    switch ((mode >> QSPI_MODE_INSTR_SHIFT) & 0x03U)
    {
    case 0:
        cmdcfg.InstructionMode = QSPI_INSTRUCTION_NONE;
        break;
    case 1:
        cmdcfg.InstructionMode = QSPI_INSTRUCTION_1_LINE;
        break;
    case 2:
        cmdcfg.InstructionMode = QSPI_INSTRUCTION_2_LINES;
        break;
    default:
        cmdcfg.InstructionMode = QSPI_INSTRUCTION_4_LINES;
        break;
    }
    /* [3:2] 地址线数 */
    switch ((mode >> QSPI_MODE_ADDR_SHIFT) & 0x03U)
    {
    case 0:
        cmdcfg.AddressMode = QSPI_ADDRESS_NONE;
        break;
    case 1:
        cmdcfg.AddressMode = QSPI_ADDRESS_1_LINE;
        break;
    case 2:
        cmdcfg.AddressMode = QSPI_ADDRESS_2_LINES;
        break;
    default:
        cmdcfg.AddressMode = QSPI_ADDRESS_4_LINES;
        break;
    }
    /* [5:4] 地址位宽 */
    switch ((mode >> QSPI_MODE_ADDRSIZE_SHIFT) & 0x03U)
    {
    case 0:
        cmdcfg.AddressSize = QSPI_ADDRESS_8_BITS;
        break;
    case 1:
        cmdcfg.AddressSize = QSPI_ADDRESS_16_BITS;
        break;
    case 2:
        cmdcfg.AddressSize = QSPI_ADDRESS_24_BITS;
        break;
    default:
        cmdcfg.AddressSize = QSPI_ADDRESS_32_BITS;
        break;
    }
    /* [7:6] 数据线数 */
    switch ((mode >> QSPI_MODE_DATA_SHIFT) & 0x03U)
    {
    case 0:
        cmdcfg.DataMode = QSPI_DATA_NONE;
        break;
    case 1:
        cmdcfg.DataMode = QSPI_DATA_1_LINE;
        break;
    case 2:
        cmdcfg.DataMode = QSPI_DATA_2_LINES;
        break;
    default:
        cmdcfg.DataMode = QSPI_DATA_4_LINES;
        break;
    }

    (void)HAL_QSPI_Command(QSPI_HANDLE, &cmdcfg, 5000);
}

/* 收数据：先写 DLR（长度-1），HAL 按 DataMode 采样 */
uint8_t qspi_receive(uint8_t *buf, uint32_t datalen)
{
    QSPI_HANDLE->Instance->DLR = datalen - 1U;
    return (HAL_QSPI_Receive(QSPI_HANDLE, buf, 5000) == HAL_OK) ? 0U : 1U;
}

/* 发数据 */
uint8_t qspi_transmit(uint8_t *buf, uint32_t datalen)
{
    QSPI_HANDLE->Instance->DLR = datalen - 1U;
    return (HAL_QSPI_Transmit(QSPI_HANDLE, buf, 5000) == HAL_OK) ? 0U : 1U;
}
