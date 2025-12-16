/*
 * This file is part of the Serial Flash Universal Driver Library.
 *
 * Copyright (c) 2016, Armink, <armink.ztl@gmail.com>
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
 * Function: Analyze the SFDP (Serial Flash Discoverable Parameters) which from JESD216/A/B (V1.X) standard.
 *           JESD216  (V1.0) document: http://www.jedec.org/sites/default/files/docs/JESD216.pdf
 *           JESD216A (V1.5) document: http://www.jedec.org/sites/default/files/docs/JESD216A.pdf
 *           JESD216B (V1.6) document: http://www.jedec.org/sites/default/files/docs/JESD216B.pdf
 *
 * Created on: 2016-05-26
 */

#include "sfud.h"

/**
 * JEDEC Standard JESD216 Terms and definitions:
 *
 * DWORD: Four consecutive 8-bit bytes used as the basic 32-bit building block for headers and parameter tables.
 *
 * Sector: The minimum granularity - size and alignment - of an area that can be erased in the data array
 * of a flash memory device. Different areas within the address range of the data array may have a different
 * minimum erase granularity (sector size).
 */

#ifdef SFUD_USING_SFDP

/* support maximum SFDP major revision by driver */
#define SUPPORT_MAX_SFDP_MAJOR_REV                  1
/* the JEDEC basic flash parameter table length is 9 DWORDs (288-bit) on JESD216 (V1.0) initial release standard */
#define BASIC_TABLE_LEN                             9
/* the smallest eraser in SFDP eraser table */
#define SMALLEST_ERASER_INDEX                       0
/**
 *  SFDP parameter header structure
 */
typedef struct {
    uint8_t id;                                  /**< Parameter ID LSB */
    uint8_t minor_rev;                           /**< Parameter minor revision */
    uint8_t major_rev;                           /**< Parameter major revision */
    uint8_t len;                                 /**< Parameter table length(in double words) */
    uint32_t ptp;                                /**< Parameter table 24bit pointer (byte address) */
} sfdp_para_header;

static sfud_err read_sfdp_data(const sfud_flash *flash, uint32_t addr, uint8_t *read_buf, size_t size);
static bool read_sfdp_header(sfud_flash *flash);
static bool read_basic_header(const sfud_flash *flash, sfdp_para_header *basic_header);
static bool read_basic_table(sfud_flash *flash, sfdp_para_header *basic_header);

/* ../port/sfup_port.c */
extern void sfud_log_debug(const char *file, const long line, const char *format, ...);
extern void sfud_log_info(const char *format, ...);

/**
 * 读取闪存的SFDP参数信息（遵循JEDEC SFDP协议规范）
 * 核心流程：先读取SFDP头部 → 再读取基本参数头 → 最后读取基本参数表，三步均成功则返回真
 *
 * @param flash 指向闪存设备结构体的指针
 * @return true: SFDP参数读取并解析成功；false: 读取失败（闪存不支持SFDP协议或通信出错）
 */
bool sfud_read_sfdp(sfud_flash *flash) {
    // 断言：确保flash指针非空，调试模式下空指针会直接终止程序（防御性编程）
    SFUD_ASSERT(flash);

    // 存储JEDEC标准的SFDP基本闪存参数头（协议规定的结构体，用于解析后续参数表）
    sfdp_para_header basic_header;
    // SFDP参数读取的核心流程：先读SFDP头部 → 再读基本参数头 → 最后读基本参数表（三步缺一不可）
    if (read_sfdp_header(flash) && read_basic_header(flash, &basic_header)) {
        // 前两步成功后，读取并解析基本参数表，返回最终结果
        return read_basic_table(flash, &basic_header);
    } else {
        SFUD_INFO("Warning: Read SFDP parameter header information failed. The %s is not support JEDEC SFDP.", flash->name);
        return false;
    }
}

/**
 * 读取SFDP参数头部信息（SFDP协议的第一步：验证签名与版本）
 * SFDP头部位于SFDP数据结构的000000h地址，是识别SFDP的核心入口
 *
 * @param flash 指向闪存设备结构体的指针
 * @return true: SFDP头部读取并验证成功；false: 读取失败或验证不通过
 */
static bool read_sfdp_header(sfud_flash *flash) {
    // 取SFDP结构体指针，简化后续代码访问（避免重复写flash->sfdp，代码优化点）
    sfud_sfdp *sfdp = &flash->sfdp;
    // SFDP头部固定位于SFDP数据结构的0地址（协议强制规定，不可修改）
    uint32_t header_addr = 0;
    // SFDP头部长度为2个DWORD（64位/8字节），对应协议中参数头的基本单位（2 DWORDs = 64-bit）
    uint8_t header[2 * 4] = { 0 };

    // 断言：确保flash指针非空，调试模式下空指针会直接终止程序（防御性编程）
    SFUD_ASSERT(flash);

    // 初始化SFDP可用状态为false（先假设不支持SFDP，后续验证成功再更新状态）
    sfdp->available = false;
    /* 读取SFDP头部的8字节数据 */
    if (read_sfdp_data(flash, header_addr, header, sizeof(header)) != SFUD_SUCCESS) {
        // 日志保持英文，避免中文输出失败
        SFUD_INFO("Error: Can't read SFDP header.");
        return false;
    }

    /* 验证SFDP签名（协议固定要求：前4字节必须是'SFDP'，对应十六进制50444653h，小端存储）
     * 这是识别闪存是否支持SFDP的核心判断条件，签名不匹配则直接判定不支持SFDP */
    if (!(header[0] == 'S' &&
          header[1] == 'F' &&
          header[2] == 'D' &&
          header[3] == 'P')) {
        SFUD_DEBUG("Error: Check SFDP signature error. It's must be 50444653h('S' 'F' 'D' 'P').");
        return false;
          }

    // 解析SFDP版本号：第5字节是主版本，第4字节是次版本（协议规定的版本号存储位置）
    sfdp->minor_rev = header[4];
    sfdp->major_rev = header[5];
    // 检查主版本是否超过库支持的最大值（版本不兼容则无法解析后续参数）
    if (sfdp->major_rev > SUPPORT_MAX_SFDP_MAJOR_REV) {
        SFUD_INFO("Error: This reversion(V%d.%d) SFDP is not supported.", sfdp->major_rev, sfdp->minor_rev);
        return false;
    }

    // 调试日志：输出SFDP版本与参数头数量（方便开发阶段定位版本兼容问题）
    SFUD_DEBUG("Check SFDP header is OK. The reversion is V%d.%d, NPN is %d.", sfdp->major_rev, sfdp->minor_rev,
            header[6]);

    return true;
}

/**
 * 读取JEDEC标准的SFDP基本参数头（SFDP协议第二步：解析必选的基本参数头）
 * 基本参数头是SFDP协议的必选部分，用于定位后续的基本参数表位置
 *
 * @param flash 指向闪存设备结构体的指针（const修饰，表明仅读取不修改）
 * @param basic_header 指向存储基本参数头的结构体指针，用于带回解析结果
 * @return true: 基本参数头读取并验证成功；false: 读取失败或验证不通过
 */
static bool read_basic_header(const sfud_flash *flash, sfdp_para_header *basic_header) {
    // 协议强制规定：JEDEC基本参数头位于SFDP数据结构的08h字节偏移处（必选头，固定位置）
    uint32_t header_addr = 8;
    // 每个SFDP参数头固定为2个DWORD（64位/8字节），协议规定的统一长度
    uint8_t header[2 * 4] = { 0 };

    // 断言：确保flash和basic_header指针非空，调试模式下空指针会直接终止程序（防御性编程）
    SFUD_ASSERT(flash);
    SFUD_ASSERT(basic_header);

    /* 读取JEDEC基本参数头的8字节数据 */
    if (read_sfdp_data(flash, header_addr, header, sizeof(header)) != SFUD_SUCCESS) {
        // 日志保持英文，避免中文输出失败
        SFUD_INFO("Error: Can't read JEDEC basic flash parameter header.");
        return false;
    }

    // 解析基本参数头的各个字段（协议规定的字段存储顺序，一一对应）
    basic_header->id        = header[0];        // 参数表ID（JEDEC基本表固定为0）
    basic_header->minor_rev = header[1];        // 次版本号
    basic_header->major_rev = header[2];        // 主版本号
    basic_header->len       = header[3];        // 参数表长度（字节数）
    // 解析参数表指针（PTP）：由header[4-6]三个字节拼接为24位地址（协议规定的24位地址格式，高位补0）
    basic_header->ptp       = (long)header[4] | (long)header[5] << 8 | (long)header[6] << 16;

    /* 验证基本参数头的有效性 */
    // 检查主版本号是否超过库支持的最大值（版本不兼容则无法解析后续参数表）
    if (basic_header->major_rev > SUPPORT_MAX_SFDP_MAJOR_REV) {
        SFUD_INFO("Error: This reversion(V%d.%d) JEDEC basic flash parameter header is not supported.",
                basic_header->major_rev, basic_header->minor_rev);
        return false;
    }
    // 检查参数表长度是否不小于最小要求长度（长度不足则无法完整解析参数表）
    if (basic_header->len < BASIC_TABLE_LEN) {
        SFUD_INFO("Error: The JEDEC basic flash parameter table length (now is %d) error.", basic_header->len);
        return false;
    }

    // 调试日志：输出基本参数头的关键信息（方便开发阶段定位参数表解析问题）
    SFUD_DEBUG("Check JEDEC basic flash parameter header is OK. The table id is %d, reversion is V%d.%d,"
            " length is %d, parameter table pointer is 0x%06lX.", basic_header->id, basic_header->major_rev,
            basic_header->minor_rev, basic_header->len, basic_header->ptp);

    return true;
}

/**
 * 读取JEDEC标准的SFDP基本参数表（SFDP协议第三步：解析核心参数并存储）
 * 从基本参数头指向的地址读取参数表，解析擦除、写入、地址、容量等关键参数，是SFDP解析的核心步骤
 *
 * @param flash 指向闪存设备结构体的指针，用于存储解析后的SFDP参数
 * @param basic_header 指向已解析的基本参数头结构体，提供参数表的地址和长度信息
 * @return true: 基本参数表读取并解析成功；false: 读取失败或解析出错
 */
static bool read_basic_table(sfud_flash *flash, sfdp_para_header *basic_header) {
    // 取SFDP结构体指针，简化后续代码访问（避免重复写flash->sfdp，代码优化点）
    sfud_sfdp *sfdp = &flash->sfdp;
    // 参数表地址：从基本参数头的PTP（参数表指针）获取（协议规定的参数表起始地址）
    uint32_t table_addr = basic_header->ptp;
    // 基本参数表缓冲区：BASIC_TABLE_LEN个表项，每个表项4字节（DWORD），协议规定的存储格式
    uint8_t table[BASIC_TABLE_LEN * 4] = { 0 }, i, j;

    // 断言：确保flash和basic_header指针非空，调试模式下空指针会直接终止程序（防御性编程）
    SFUD_ASSERT(flash);
    SFUD_ASSERT(basic_header);

    /* 读取JEDEC基本参数表的全部数据 */
    if (read_sfdp_data(flash, table_addr, table, sizeof(table)) != SFUD_SUCCESS) {
        // 日志保持英文，避免中文输出失败
        SFUD_INFO("Warning: Can't read JEDEC basic flash parameter table.");
        return false;
    }

    /* 打印基本参数表的原始数据（调试用，方便开发阶段定位参数解析问题） */
    SFUD_DEBUG("JEDEC basic flash parameter table info:");
    SFUD_DEBUG("MSB-LSB  3    2    1    0");
    for (i = 0; i < BASIC_TABLE_LEN; i++) {
        SFUD_DEBUG("[%04d] 0x%02X 0x%02X 0x%02X 0x%02X", i + 1, table[i * 4 + 3], table[i * 4 + 2], table[i * 4 + 1],
                table[i * 4]);
    }

    /* 解析4KB擦除支持状态与对应命令：table[1]存储4K擦除命令，table[0]低2位（0x03掩码）标识支持状态 */
    sfdp->erase_4k_cmd = table[1];
    switch (table[0] & 0x03) {
    case 1:
        sfdp->erase_4k = true;
        SFUD_DEBUG("4 KB Erase is supported throughout the device. Command is 0x%02X.", sfdp->erase_4k_cmd);
        break;
    case 3:
        sfdp->erase_4k = false;
        SFUD_DEBUG("Uniform 4 KB erase is unavailable for this device.");
        break;
    default:
        SFUD_INFO("Error: Uniform 4 KB erase supported information error.");
        return false;
    }

    /* 解析写入粒度：table[0]的bit2（(0x01<<2)掩码）决定写入粒度类型 */
    // TODO: 当前仅支持SFDP v1.0提供的页大小读取方式，后续支持v1.5及以上版本的读取方式
    switch ((table[0] & (0x01 << 2)) >> 2) {
    case 0:
        sfdp->write_gran = 1;
        SFUD_DEBUG("Write granularity is 1 byte.");
        break;
    case 1:
        sfdp->write_gran = 256;
        SFUD_DEBUG("Write granularity is 64 bytes or larger.");
        break;
    }

    /* 解析状态寄存器的块保护位属性：table[0]的bit3决定是否为非易失性 */
    switch ((table[0] & (0x01 << 3)) >> 3) {
    case 0:
        // 块保护位为非易失性，或可通过06h/50h指令分别设置为非易失/易失
        sfdp->sr_is_non_vola = true;
        SFUD_DEBUG("Target flash status register is non-volatile.");
        break;
    case 1:
        // 块保护位仅为易失性，需进一步解析写使能指令
        sfdp->sr_is_non_vola = false;
        SFUD_DEBUG("Block Protect bits in device's status register are solely volatile.");
        /* 解析易失性状态寄存器的写使能指令：table[0]的bit4决定指令类型 */
        switch ((table[0] & (0x01 << 4)) >> 4) {
        case 0:
            sfdp->vola_sr_we_cmd = SFUD_VOLATILE_SR_WRITE_ENABLE; // 50h指令
            SFUD_DEBUG("Flash device requires instruction 50h as the write enable prior "
                    "to performing a volatile write to the status register.");
            break;
        case 1:
            sfdp->vola_sr_we_cmd = SFUD_CMD_WRITE_ENABLE; // 06h指令
            SFUD_DEBUG("Flash device requires instruction 06h as the write enable prior "
                    "to performing a volatile write to the status register.");
            break;
        }
        break;
    }

    /* 解析地址字节数：table[2]的bit1和bit2（0x03<<1掩码）决定寻址方式（3/4字节） */
    switch ((table[2] & (0x03 << 1)) >> 1) {
    case 0:
        sfdp->addr_3_byte = true;
        sfdp->addr_4_byte = false;
        SFUD_DEBUG("3-Byte only addressing.");
        break;
    case 1:
        sfdp->addr_3_byte = true;
        sfdp->addr_4_byte = true;
        SFUD_DEBUG("3- or 4-Byte addressing.");
        break;
    case 2:
        sfdp->addr_3_byte = false;
        sfdp->addr_4_byte = true;
        SFUD_DEBUG("4-Byte only addressing.");
        break;
    default:
        sfdp->addr_3_byte = false;
        sfdp->addr_4_byte = false;
        SFUD_INFO("Error: Read address bytes error!");
        return false;
    }

    /* 解析闪存容量：table[4-7]拼接为32位值，table[7]的bit7决定容量计算方式 */
    uint32_t table2_temp = ((long)table[7] << 24) | ((long)table[6] << 16) | ((long)table[5] << 8) | (long)table[4];
    switch ((table[7] & (0x01 << 7)) >> 7) {
    case 0:
        sfdp->capacity = 1 + (table2_temp >> 3);
        break;
    case 1:
        table2_temp &= 0x7FFFFFFF; // 清除bit31，仅保留低31位
        // 容量超过32Gb/4GB时，库不支持（超出sfdp->capacity的存储范围）
        if (table2_temp > sizeof(sfdp->capacity) * 8 + 3) {
            sfdp->capacity = 0;
            SFUD_INFO("Error: The flash capacity is grater than 32 Gb/ 4 GB! Not Supported.");
            return false;
        }
        sfdp->capacity = 1L << (table2_temp - 3); // 按位运算计算容量（字节）
        break;
    }
    SFUD_DEBUG("Capacity is %ld Bytes.", sfdp->capacity);

    /* 解析擦除类型与对应命令：table[28]开始每2字节为一个擦除项（大小指数+命令），非0项才解析 */
    for (i = 0, j = 0; i < SFUD_SFDP_ERASE_TYPE_MAX_NUM; i++) {
        if (table[28 + 2 * i] != 0x00) {
            sfdp->eraser[j].size = 1L << table[28 + 2 * i]; // 大小=2^指数（字节）
            sfdp->eraser[j].cmd = table[28 + 2 * i + 1];
            SFUD_DEBUG("Flash device supports %ldKB block erase. Command is 0x%02X.", sfdp->eraser[j].size / 1024,
                    sfdp->eraser[j].cmd);
            j++;
        }
    }

    /* 对擦除粒度进行升序排序（冒泡排序），目的是后续选择最小擦除粒度优化擦除效率 */
    for (i = 0, j = 0; i < SFUD_SFDP_ERASE_TYPE_MAX_NUM; i++) {
        if (sfdp->eraser[i].size) {
            for (j = i + 1; j < SFUD_SFDP_ERASE_TYPE_MAX_NUM; j++) {
                if (sfdp->eraser[j].size != 0 && sfdp->eraser[i].size > sfdp->eraser[j].size) {
                    // 交换两个擦除项，将更小的粒度移到前面
                    uint32_t temp_size = sfdp->eraser[i].size;
                    uint8_t temp_cmd = sfdp->eraser[i].cmd;
                    sfdp->eraser[i].size = sfdp->eraser[j].size;
                    sfdp->eraser[i].cmd = sfdp->eraser[j].cmd;
                    sfdp->eraser[j].size = temp_size;
                    sfdp->eraser[j].cmd = temp_cmd;
                }
            }
        }
    }

    // 标记SFDP参数可用（后续可直接使用解析后的参数）
    sfdp->available = true;
    return true;
}

/**
 * 读取闪存的SFDP数据（SFDP协议的底层数据读取接口）
 * 通过发送SFDP读取指令（0x5A）获取指定地址的SFDP参数数据，遵循JEDEC SFDP协议的指令格式
 *
 * @param flash 指向闪存设备结构体的指针（const修饰，仅读取不修改）
 * @param addr SFDP数据的读取地址（协议规定为24位地址，最大不超过2^24-1）
 * @param read_buf 存储读取数据的缓冲区指针
 * @param size 要读取的数据长度
 * @return sfud_err 读取结果：成功返回SFUD_SUCCESS，失败返回对应错误码
 */
static sfud_err read_sfdp_data(const sfud_flash *flash, uint32_t addr, uint8_t *read_buf, size_t size) {
    // SFDP读取指令包（协议规定的固定格式）：
    // 第1字节：SFDP读取指令（0x5A，SFUD_CMD_READ_SFDP_REGISTER）
    // 第2-4字节：24位SFDP数据地址（高位到低位）
    // 第5字节：dummy字节（协议要求的空字节，用于时序匹配）
    uint8_t cmd[] = {
            SFUD_CMD_READ_SFDP_REGISTER,
            (addr >> 16) & 0xFF,
            (addr >> 8) & 0xFF,
            (addr >> 0) & 0xFF,
            SFUD_DUMMY_DATA,
    };

    // 断言：确保flash指针非空（防御性编程）
    SFUD_ASSERT(flash);
    // 断言：SFDP地址为24位，必须小于2^24（协议强制限制，超出则地址无效）
    SFUD_ASSERT(addr < 1L << 24);
    // 断言：读取缓冲区指针非空（避免空指针访问）
    SFUD_ASSERT(read_buf);
    // 断言：SPI核心读写函数已实现（底层硬件接口必须存在）
    SFUD_ASSERT(flash->spi.wr);

    // 调用SPI读写函数：发送指令包，同时接收指定长度的SFDP数据，返回执行结果
    return flash->spi.wr(&flash->spi, cmd, sizeof(cmd), read_buf, size);
}

/**
 * 从SFDP参数的擦除器表中选择最适合的擦除器（优先选大粒度擦除器，减少擦除命令执行次数）
 *
 * @param flash 指向闪存设备结构体的指针（需已完成SFDP参数解析）
 * @param addr 擦除起始地址（硬件要求擦除地址必须与擦除粒度对齐）
 * @param erase_size 要擦除的字节数
 * @return size_t 选中的擦除器在sfud_sfdp.eraser[]中的索引，默认返回最小擦除器索引
 */
size_t sfud_sfdp_get_suitable_eraser(const sfud_flash *flash, uint32_t addr, size_t erase_size) {
    // 初始化为最小擦除器索引（保底选项，所有场景都兼容）
    size_t index = SMALLEST_ERASER_INDEX, i;
    // 断言：确保SFDP参数已解析并可用（该函数仅在SFDP可用时生效）
    SFUD_ASSERT(flash->sfdp.available);

    // 关键判断：擦除起始地址未按最小擦除器大小对齐 → 只能使用最小擦除器（硬件限制，擦除地址必须对齐）
    if (addr % flash->sfdp.eraser[SMALLEST_ERASER_INDEX].size) {
        return SMALLEST_ERASER_INDEX;
    }

    // 从最大的擦除器开始遍历（核心逻辑：优先选大粒度擦除器，减少擦除命令次数，提升效率）
    // 擦除器表已按粒度升序排序，最大擦除器在表的末尾
    for (i = SFUD_SFDP_ERASE_TYPE_MAX_NUM - 1;; i--) {
        // 选中条件：擦除器有效 + 擦除大小≥当前擦除器粒度 + 地址按当前擦除器粒度对齐
        if ((flash->sfdp.eraser[i].size != 0) && (erase_size >= flash->sfdp.eraser[i].size)
                && (addr % flash->sfdp.eraser[i].size == 0)) {
            index = i;
            break; // 找到最适合的擦除器，立即退出循环
        }
        // 遍历到最小擦除器时，终止循环（保底返回最小擦除器）
        if (i == SMALLEST_ERASER_INDEX) {
            break;
        }
    }

    return index;
}

#endif /* SFUD_USING_SFDP */
