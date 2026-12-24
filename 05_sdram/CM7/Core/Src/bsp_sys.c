#include "bsp_sys.h"

void bsp_cache_enable(void)
{
    SCB_EnableICache(); /* 指令缓存：加速取指 */
    SCB_EnableDCache(); /* 数据缓存：加速数据访问（SDRAM 尤其明显） */
    /* CACR bit2 = FORCEWT：强制 D-Cache 写穿——
     * CPU 每次写同时落到内存，DMA 从 SDRAM 读不易拿到旧值。
     * 代价：写性能略降（每次写都要真写内存）。
     * 边界：只解决"CPU 写、DMA 读"；"DMA 写、CPU 读"
     * 仍要在读前 Invalidate D-Cache，别以为开了它就万事大吉。 */
    SCB->CACR |= 1U << 2;
}
