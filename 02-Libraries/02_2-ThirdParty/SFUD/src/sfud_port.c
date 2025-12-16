/*
 * This file is part of the Serial Flash Universal Driver Library.
 *
 * Copyright (c) 2016-2018, Armink, <armink.ztl@gmail.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * 'Software'), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED 'AS IS', WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 * Function: Portable interface for each platform.
 * Created on: 2016-04-23
 */
//******************************** Includes *********************************//
#include <sfud.h>
#include <stdarg.h>
// 必需的LL库头文件（补充ll_bus.h，修复时钟/总线函数问题）
#include "stm32f4xx_ll_spi.h"
#include "stm32f4xx_ll_gpio.h"
#include "stm32f4xx_ll_rcc.h"
#include "stm32f4xx_ll_bus.h"  // 关键：包含AHB1/APB2时钟使能宏和函数
#include "stm32f4xx_ll_utils.h"
//******************************** Includes *********************************//
//---------------------------------------------------------------------------//
//---------------------------------------------------------------------------//
//******************************** Defines **********************************//
// 系统时钟频率
#define SYS_CLOCK_FREQ    168000000U
// SPI1 CS引脚定义（GPIOB PIN0）
#define SPI1_CS_PORT      GPIOB
#define SPI1_CS_PIN       LL_GPIO_PIN_0
// SysTick时钟 = HCLK/8 = 168MHz/8 = 21MHz
#define SYSTICK_CLOCK     (SYS_CLOCK_FREQ / 8U)
//******************************** Defines **********************************//
//---------------------------------------------------------------------------//
//******************************** Macros ***********************************//
// CS引脚快速控制
#define SPI1_CS_LOW()     LL_GPIO_ResetOutputPin(SPI1_CS_PORT, SPI1_CS_PIN)
#define SPI1_CS_HIGH()    LL_GPIO_SetOutputPin(SPI1_CS_PORT, SPI1_CS_PIN)
//******************************** Macros ***********************************//
//---------------------------------------------------------------------------//
//******************************** Typedefs *********************************//
//******************************** Typedefs *********************************//
//---------------------------------------------------------------------------//
//******************************** 函数声明   *********************************//
void sfud_log_debug(const char *file, const long line, const char *format, ...);
void sfud_log_info(const char *format, ...);
__STATIC_INLINE void delay_us_myown(void);
__STATIC_INLINE void spi1_ll_init(void);
//******************************** 函数声明   *********************************//
//---------------------------------------------------------------------------//
//******************************** Variables ********************************//
static char log_buf[256];
//******************************** Variables ********************************//
//---------------------------------------------------------------------------//
//******************************** Functions ********************************//

__STATIC_INLINE void delay_us_myown(void)
{
    const uint32_t ticks = SYSTICK_CLOCK / 1000000U;
    uint32_t start = SysTick->VAL;
    while ((start - SysTick->VAL) % SysTick->LOAD < ticks);
}

__STATIC_INLINE void spi1_ll_init(void)
{
    // 1. 使能时钟：SPI1、GPIOB（SPI引脚+CS引脚）
    LL_AHB1_GRP1_EnableClock(LL_AHB1_GRP1_PERIPH_GPIOB);
    LL_APB2_GRP1_EnableClock(LL_APB2_GRP1_PERIPH_SPI1);

    // 2. 配置SPI1引脚：PB3(SCK)、PB4(MISO)、PB5(MOSI) → AF5
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_3, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_4, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetPinMode(GPIOB, LL_GPIO_PIN_5, LL_GPIO_MODE_ALTERNATE);
    LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_3, LL_GPIO_AF_5);
    LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_4, LL_GPIO_AF_5);
    LL_GPIO_SetAFPin_0_7(GPIOB, LL_GPIO_PIN_5, LL_GPIO_AF_5);
    // 高速、无上下拉（匹配原HAL配置）
    LL_GPIO_SetPinSpeed(GPIOB, LL_GPIO_PIN_3|LL_GPIO_PIN_4|LL_GPIO_PIN_5, LL_GPIO_SPEED_FREQ_VERY_HIGH);
    LL_GPIO_SetPinPull(GPIOB, LL_GPIO_PIN_3|LL_GPIO_PIN_4|LL_GPIO_PIN_5, LL_GPIO_PULL_NO);

    // 3. 配置CS引脚：PB0（推挽输出、上拉、高速）
    LL_GPIO_SetPinMode(SPI1_CS_PORT, SPI1_CS_PIN, LL_GPIO_MODE_OUTPUT);
    LL_GPIO_SetPinOutputType(SPI1_CS_PORT, SPI1_CS_PIN, LL_GPIO_OUTPUT_PUSHPULL);
    LL_GPIO_SetPinPull(SPI1_CS_PORT, SPI1_CS_PIN, LL_GPIO_PULL_UP);
    LL_GPIO_SetPinSpeed(SPI1_CS_PORT, SPI1_CS_PIN, LL_GPIO_SPEED_FREQ_VERY_HIGH);
    SPI1_CS_HIGH();  // 初始状态：取消选中Flash

    // 4. 配置SPI1（严格匹配原HAL参数）
    LL_SPI_Disable(SPI1);  // 配置前先禁用SPI
    LL_SPI_SetTransferDirection(SPI1, LL_SPI_FULL_DUPLEX);  // 2线全双工
    LL_SPI_SetMode(SPI1, LL_SPI_MODE_MASTER);               // 主模式
    LL_SPI_SetDataWidth(SPI1, LL_SPI_DATAWIDTH_8BIT);       // 8位数据
    LL_SPI_SetClockPolarity(SPI1, LL_SPI_POLARITY_LOW);     // CPOL=0
    LL_SPI_SetClockPhase(SPI1, LL_SPI_PHASE_1EDGE);         // CPHA=1（原HAL配置）
    LL_SPI_SetNSSMode(SPI1, LL_SPI_NSS_SOFT);               // 软件NSS
    LL_SPI_SetBaudRatePrescaler(SPI1, LL_SPI_BAUDRATEPRESCALER_DIV2);  // 预分频2 → 84MHz
    SPI1->CR1 |= SPI_CR1_LSBFIRST;  // MSB先行（等效于原需求）
    LL_SPI_Enable(SPI1);  // 配置完成后启用SPI
}


/**
 * SPI write data then read data
 */
static sfud_err spi_write_read(const sfud_spi *spi, const uint8_t *write_buf, size_t write_size, uint8_t *read_buf,
        size_t read_size) {
    sfud_err result = SFUD_SUCCESS;

    SPI1_CS_LOW();

    if (write_size > 0 && write_buf != NULL) {
        for (size_t i = 0; i < write_size; i++) {
            while (!LL_SPI_IsActiveFlag_TXE(SPI1));
            LL_SPI_TransmitData8(SPI1, write_buf[i]);
            while (!LL_SPI_IsActiveFlag_RXNE(SPI1));
            LL_SPI_ReceiveData8(SPI1);
        }
    }

    if (read_size > 0 && read_buf != NULL) {
        for (size_t i = 0; i < read_size; i++) {
            while (!LL_SPI_IsActiveFlag_TXE(SPI1));
            LL_SPI_TransmitData8(SPI1, 0xFF);
            while (!LL_SPI_IsActiveFlag_RXNE(SPI1));
            read_buf[i] = LL_SPI_ReceiveData8(SPI1);
        }
    }

    while (LL_SPI_IsActiveFlag_BSY(SPI1));
    SPI1_CS_HIGH();

    return result;
}

#ifdef SFUD_USING_QSPI
/**
 * read flash data by QSPI
 */
static sfud_err qspi_read(const struct __sfud_spi *spi, uint32_t addr, sfud_qspi_read_cmd_format *qspi_read_cmd_format,
        uint8_t *read_buf, size_t read_size) {
    sfud_err result = SFUD_SUCCESS;

    /**
     * add your qspi read flash data code
     */

    return result;
}
#endif /* SFUD_USING_QSPI */

sfud_err sfud_spi_port_init(sfud_flash *flash) {
    sfud_err result = SFUD_SUCCESS;

    spi1_ll_init();
    flash->spi.wr = spi_write_read;

    flash->retry.delay = delay_us_myown;
    flash->retry.times = 60 * 10000;

    flash->spi.lock = NULL;
    flash->spi.unlock = NULL;

    return result;
}

/**
 * This function is print debug info.
 *
 * @param file the file which has call this function
 * @param line the line number which has call this function
 * @param format output format
 * @param ... args
 */
void sfud_log_debug(const char *file, const long line, const char *format, ...) {
    va_list args;

    /* args point to the first variable parameter */
    va_start(args, format);
    printf("[SFUD](%s:%ld) ", file, line);
    /* must use vprintf to print */
    vsnprintf(log_buf, sizeof(log_buf), format, args);
    printf("%s\n", log_buf);
    va_end(args);
}

/**
 * This function is print routine info.
 *
 * @param format output format
 * @param ... args
 */
void sfud_log_info(const char *format, ...) {
    va_list args;

    /* args point to the first variable parameter */
    va_start(args, format);
    printf("[SFUD]");
    /* must use vprintf to print */
    vsnprintf(log_buf, sizeof(log_buf), format, args);
    printf("%s\n", log_buf);
    va_end(args);
}
