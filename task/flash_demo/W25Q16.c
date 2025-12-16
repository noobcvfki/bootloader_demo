//
// Created by redmiX on 2025/12/16.
//

#include "W25Q16.h"

#include <string.h>

#include "sfud.h"
#include "sfud_def.h"
#include "sfud_cfg.h"
#include "stm32f4xx_hal.h"

void sfud_log_debug(const char *file, const long line, const char *format, ...);
void sfud_log_info(const char *format, ...);

void W25Q16_demo()
{
    sfud_err ret = SFUD_SUCCESS;
    sfud_flash *W25Q16DV_Handler = NULL;
    uint8_t demo_data[] = {"fuck this world"};
    // 定义读取缓冲区，大小与写入数据一致（包含字符串结束符'\0'）
    uint8_t read_buf[sizeof(demo_data)] = {0};
    uint32_t data_len = sizeof(demo_data); // 数据长度

    // 初始化SFUD库
    ret = sfud_init();
    if (ret != SFUD_SUCCESS)
    {
        SFUD_DEBUG("Error: SFUD init failed!");
        while (1);
    }

    // 获取Flash设备对象（补充：处理设备获取失败）
    W25Q16DV_Handler = sfud_get_device(0);
    if (W25Q16DV_Handler == NULL)
    {
        SFUD_DEBUG("Error: Get W25Q16DV device failed!");
        while (1);
    }

    // 擦除+写入数据
    ret = sfud_erase_write(W25Q16DV_Handler, 0x000000, data_len, demo_data);
    if (ret == SFUD_SUCCESS)
    {
        // 写入成功后，读取数据到缓冲区
        memset(read_buf, 0, data_len); // 清空缓冲区，避免旧数据干扰
        ret = sfud_read(W25Q16DV_Handler, 0x000000, data_len, read_buf);
        if (ret != SFUD_SUCCESS)
        {
            SFUD_DEBUG("Error: Read flash data failed!");
        }
    }

    for(;;)
    {
        if(SFUD_SUCCESS == ret)
        {
            SFUD_DEBUG("write success");
            SFUD_DEBUG("Read flash data: %s ", read_buf);
            SFUD_DEBUG("hex:");
            // 可选：同时打印16进制数据，便于调试
            for (uint32_t i = 0; i < data_len; i++)
            {
                SFUD_DEBUG("%02X ", read_buf[i]);
            }
        }
        else
        {
            SFUD_DEBUG("Error: write or read failed");
        }
        HAL_Delay(1000);
    }
}
