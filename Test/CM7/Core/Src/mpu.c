#include "mpu.h"

/* 定义一个数组 4byte* 8=32byte 的数组 往里面写数据 然后mpu配置为只读 再写一次 */
static uint32_t g_mpuBuffer[8] __attribute__((aligned(32)));

// 发送字符
static void MPU_PrintChar(char c)
{
    // 1.等发送寄存器为空
    while (huart1.Instance->ISR & USART_ISR_TXE_TXFNF == 0) // 等待发送数据寄存器为空
    {
    }
    // 2.填入发送寄存器
    huart1.Instance->TDR = (uint8_t)c;
}
// 发送字符串
static void MPU_PrintString(const char *str)
{
    while (*str != '\0')
    {
        str++;
        MPU_PrintChar(*str);
    }
    // 等待发送完成
    while (huart1.Instance->ISR & USART_ISR_TC)
    {
    }
}
// 发送字符串并换行
static void MPU_PrintLine(const char *str)
{
    MPU_PrintString(str);
    MPU_PrintString("\r\n");
}
// 把一个32位的数转化为8进制
static void MPU_PrintHex32(uint32_t value)
{
    const static char hex_table[] = "0123456789ABCDEF";
    MPU_PrintString("0x");
    uint8_t shift=32-4;
    while (1)
    {
        MPU_PrintString(hex_table[value>>shift]&0x0F);
        if(shift==0){break;}
        shift-=4;
    }
    
}

void MPU_Config(void)
{
    MPU_Region_InitTypeDef MPU_InitStruct = {0};

    /* Disables the MPU */
    HAL_MPU_Disable();

    /** Initializes and configures the Region and the memory to be protected
     */
    MPU_InitStruct.Enable = MPU_REGION_ENABLE;
    MPU_InitStruct.Number = MPU_REGION_NUMBER15; // 第15区域
    MPU_InitStruct.BaseAddress = 0x0;
    MPU_InitStruct.Size = MPU_REGION_SIZE_1KB; // 大小1k
    MPU_InitStruct.SubRegionDisable = 0x00;
    MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
    MPU_InitStruct.AccessPermission = MPU_REGION_PRIV_RO; // 只读
    MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
    MPU_InitStruct.IsShareable = MPU_ACCESS_NOT_SHAREABLE;
    MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
    MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

    HAL_MPU_ConfigRegion(&MPU_InitStruct);
    /* Enables the MPU */
    HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);
}
