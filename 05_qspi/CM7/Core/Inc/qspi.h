#ifndef __QSPI_H
#define __QSPI_H

#include "main.h"
#include "quadspi.h"

/* mode 编码：[7:6] 数据线数  [5:4] 地址位宽  [3:2] 地址线数  [1:0] 指令线数
 * 每个字段：0=无 1=单线 2=双线 3=四线；地址位宽：0=8bit 1=16 2=24 3=32
 */
/* mode 字段移位定义 */
#define QSPI_MODE_INSTR_SHIFT 0U    /* [1:0] 指令线数 */
#define QSPI_MODE_ADDR_SHIFT 2U     /* [3:2] 地址线数 */
#define QSPI_MODE_ADDRSIZE_SHIFT 4U /* [5:4] 地址位宽：0=8 1=16 2=24 3=32 */
#define QSPI_MODE_DATA_SHIFT 6U     /* [7:6] 数据线数 */

/* 拼一个 mode 值 */
#define QSPI_MAKE_MODE(instr, addr, addrsize, data)      \
    (uint8_t)(((data) << QSPI_MODE_DATA_SHIFT) |         \
              ((addrsize) << QSPI_MODE_ADDRSIZE_SHIFT) | \
              ((addr) << QSPI_MODE_ADDR_SHIFT) |         \
              ((instr) << QSPI_MODE_INSTR_SHIFT))

uint8_t qspi_wait_flag(uint32_t flag, uint8_t sta, uint32_t wtime);
void qspi_send_cmd(uint8_t cmd, uint32_t addr, uint8_t mode, uint8_t dmcycle);
uint8_t qspi_receive(uint8_t *buf, uint32_t datalen);
uint8_t qspi_transmit(uint8_t *buf, uint32_t datalen);

#endif
