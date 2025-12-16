//
// Created by redmiX on 2025/12/16.
//
//******************************** Includes *********************************//
#include "W25Q16DV.h"

#include <string.h>

#include "sfud.h"
#include "sfud_def.h"
#include "stm32f4xx_hal.h"
//******************************** Includes *********************************//
//---------------------------------------------------------------------------//
//---------------------------------------------------------------------------//
//******************************** Defines **********************************//
//******************************** Defines **********************************//
//---------------------------------------------------------------------------//
//******************************** Macros ***********************************//
//******************************** Macros ***********************************//
//---------------------------------------------------------------------------//
//******************************** 函数声明   *********************************//
void sfud_log_debug(const char *file, const long line, const char *format, ...);
void sfud_log_info(const char *format, ...);
//******************************** 函数声明   *********************************//
//---------------------------------------------------------------------------//
//******************************** Variables ********************************//
sfud_flash W25Q16DV_flash = {
    .name = "W25Q16DV",
    .spi.name = "SPI1",
    .chip = {
        /* 1. flash芯片名称，自定义即可（如W25Q16JV/W25Q16FV） */
        .name = "W25Q16",

        /* 2. 厂商ID：华邦（Winbond）的厂商ID固定为0xEF */
        .mf_id = 0xEF,

        /* 3. 类型ID：W25Q16的类型ID，主流为0x40（若读取ID为0x20可替换） */
        .type_id = 0x40,

        /* 4. 容量ID：W25Q16的容量ID对应0x14（16Mbit） */
        .capacity_id = 0x14,

        /* 5. 容量：字节数，2MB = 2097152（0x200000） */
        .capacity = 2 * 1024 * 1024,  // 或直接写0x200000

        /* 6. 写入模式：W25Q16仅支持256字节页编程（SFUD_WM_PAGE_256B） */
        .write_mode = SFUD_WM_PAGE_256B,

        /* 7. 擦除粒度：推荐选4KB（4096字节，最小擦除粒度，灵活性最高）
           若追求擦除速度，可改为64KB（65536字节，即0x10000） */
        .erase_gran = 4096,  // 4KB（扇区），或65536（64KB，块）

        /* 8. 擦除粒度对应的命令：与erase_gran一一对应
           - 4KB扇区擦除：0x20
           - 32KB块擦除：0x52
           - 64KB块擦除：0xD8 */
        .erase_gran_cmd = 0x20 }// 对应4KB扇区擦除，若erase_gran为65536则改为0xD8
    };
//******************************** Variables ********************************//
//---------------------------------------------------------------------------//
//******************************** Functions ********************************//
void W25Q16DV_demo()
{
    sfud_err ret = SFUD_SUCCESS;
    uint8_t demo_data[] = {"Fuck you!Asshole!"};
    // 定义读取缓冲区，大小与写入数据一致（包含字符串结束符'\0'）
    uint8_t read_buf[sizeof(demo_data)] = {0};
    uint32_t data_len = sizeof(demo_data); // 数据长度

    // 擦除+写入数据
    ret = sfud_erase_write(&W25Q16DV_flash, 0x000000, data_len, demo_data);
    if (ret == SFUD_SUCCESS)
    {
        // 写入成功后，读取数据到缓冲区
        memset(read_buf, 0, data_len); // 清空缓冲区，避免旧数据干扰
        ret = sfud_read(&W25Q16DV_flash, 0x000000, data_len, read_buf);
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



