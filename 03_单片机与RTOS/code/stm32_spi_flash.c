/**
 * STM32 SPI Flash 读写 + 状态机
 *
 * 功能：
 * - 通过SPI读写外部Flash（W25Q64）
 * - 状态机管理Flash操作流程
 * - 保存和读取系统配置参数
 *
 * 涉及知识点：
 * - SPI通信
 * - 状态机设计模式
 * - Flash读写流程
 * - CRC校验
 */

#include "stm32f10x.h"
#include <string.h>

/* ==================== W25Q64 指令定义 ==================== */
#define W25Q_CMD_READ_ID        0x90    // 读取设备ID
#define W25Q_CMD_READ_DATA      0x03    // 读数据
#define W25Q_CMD_PAGE_PROGRAM   0x02    // 页编程（写数据）
#define W25Q_CMD_SECTOR_ERASE   0x20    // 扇区擦除（4KB）
#define W25Q_CMD_WRITE_ENABLE   0x06    // 写使能
#define W25Q_CMD_READ_STATUS    0x05    // 读状态寄存器
#define W25Q_CMD_CHIP_ERASE     0xC7    // 全片擦除

/* ==================== Flash 参数 ==================== */
#define FLASH_PAGE_SIZE         256     // 页大小256字节
#define FLASH_SECTOR_SIZE       4096    // 扇区大小4KB
#define CONFIG_SAVE_ADDR        0x000000  // 配置保存地址

/* ==================== 状态机定义 ==================== */
typedef enum {
    FLASH_STATE_IDLE,           // 空闲
    FLASH_STATE_WRITE_ENABLE,   // 写使能
    FLASH_STATE_ERASE,          // 擦除中
    FLASH_STATE_PROGRAM,        // 编程中（写数据）
    FLASH_STATE_READ,           // 读取中
    FLASH_STATE_WAIT_BUSY,      // 等待Flash忙
    FLASH_STATE_DONE,           // 操作完成
    FLASH_STATE_ERROR           // 错误
} FlashState_t;

/* ==================== 配置结构体 ==================== */
typedef struct {
    uint32_t magic;             // 魔数，用于验证数据有效性
    uint32_t baudrate;          // 串口波特率
    uint16_t temp_threshold;    // 温度报警阈值（x10）
    uint16_t pwm_duty;          // PWM默认占空比
    uint8_t  device_id;         // 设备编号
    uint8_t  reserved[3];       // 保留对齐
    uint16_t crc16;             // CRC校验
} SystemConfig_t;

/* ==================== 全局变量 ==================== */
FlashState_t flash_state = FLASH_STATE_IDLE;
SystemConfig_t sys_config;
uint8_t spi_tx_buf[260];
uint8_t spi_rx_buf[260];
volatile uint8_t spi_transfer_done = 0;

/* ==================== 函数声明 ==================== */
void SPI_Configuration(void);
void Flash_CS_Low(void);
void Flash_CS_High(void);
uint8_t SPI_TransferByte(uint8_t data);
uint16_t Flash_ReadID(void);
void Flash_WriteEnable(void);
uint8_t Flash_ReadStatus(void);
void Flash_EraseSector(uint32_t addr);
void Flash_WriteData(uint32_t addr, uint8_t *data, uint16_t len);
void Flash_ReadData(uint32_t addr, uint8_t *data, uint16_t len);
uint16_t CRC16_Calculate(uint8_t *data, uint16_t len);
uint8_t Config_Save(SystemConfig_t *config);
uint8_t Config_Load(SystemConfig_t *config);

/* ==================== 主函数 ==================== */
int main(void)
{
    uint16_t flash_id;

    SystemInit();
    SPI_Configuration();

    /* 读取Flash芯片ID */
    flash_id = Flash_ReadID();
    printf("Flash ID: 0x%04X\r\n", flash_id);

    /* 尝试从Flash加载配置 */
    if (Config_Load(&sys_config) != 0)
    {
        printf("Config invalid, using defaults\r\n");

        /* 加载失败，使用默认配置 */
        sys_config.magic = 0xDEADBEEF;
        sys_config.baudrate = 115200;
        sys_config.temp_threshold = 300;    // 30.0°C
        sys_config.pwm_duty = 500;
        sys_config.device_id = 1;

        /* 保存默认配置到Flash */
        Config_Save(&sys_config);
    }
    else
    {
        printf("Config loaded: baud=%lu, threshold=%d\r\n",
               sys_config.baudrate, sys_config.temp_threshold);
    }

    while(1)
    {
        /* 主循环 */
        /* ... 其他任务逻辑 ... */
    }
}

/* ==================== SPI配置 ==================== */

/**
 * SPI1配置：主机模式，CPOL=0 CPHA=0
 * SCK=PA5, MISO=PA6, MOSI=PA7, CS=PA4(手动控制)
 */
void SPI_Configuration(void)
{
    SPI_InitTypeDef SPI_InitStruct;
    GPIO_InitTypeDef GPIO_InitStruct;

    /* 开时钟 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_SPI1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    /* SCK, MOSI: 复用推挽输出 */
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_5 | GPIO_Pin_7;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* MISO: 浮空输入 */
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_6;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    /* CS: 普通推挽输出，手动控制 */
    GPIO_InitStruct.GPIO_Pin = GPIO_Pin_4;
    GPIO_InitStruct.GPIO_Mode = GPIO_Mode_Out_PP;
    GPIO_InitStruct.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStruct);

    Flash_CS_High();  // 默认拉高，不选中

    /* SPI参数配置 */
    SPI_InitStruct.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
    SPI_InitStruct.SPI_Mode = SPI_Mode_Master;
    SPI_InitStruct.SPI_DataSize = SPI_DataSize_8b;
    SPI_InitStruct.SPI_CPOL = SPI_CPOL_Low;         // 空闲时SCK低电平
    SPI_InitStruct.SPI_CPHA = SPI_CPHA_1Edge;       // 第一个边沿采样
    SPI_InitStruct.SPI_NSS = SPI_NSS_Soft;          // 软件控制CS
    SPI_InitStruct.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_4;  // 72/4=18MHz
    SPI_InitStruct.SPI_FirstBit = SPI_FirstBit_MSB;
    SPI_InitStruct.SPI_CRCPolynomial = 7;
    SPI_Init(SPI1, &SPI_InitStruct);

    SPI_Cmd(SPI1, ENABLE);
}

/* ==================== SPI底层操作 ==================== */

/**
 * SPI收发一个字节（阻塞方式）
 * SPI是全双工，发一个字节的同时也收一个字节
 */
uint8_t SPI_TransferByte(uint8_t data)
{
    /* 等待发送缓冲区空 */
    while(SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) == RESET);

    /* 发送数据 */
    SPI_I2S_SendData(SPI1, data);

    /* 等待接收缓冲区非空 */
    while(SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_RXNE) == RESET);

    /* 返回接收到的数据 */
    return SPI_I2S_ReceiveData(SPI1);
}

void Flash_CS_Low(void)
{
    GPIO_ResetBits(GPIOA, GPIO_Pin_4);
}

void Flash_CS_High(void)
{
    GPIO_SetBits(GPIOA, GPIO_Pin_4);
}

/* ==================== W25Q64 操作函数 ==================== */

/**
 * 读取Flash芯片ID
 * 返回值：0xEF16表示W25Q64
 */
uint16_t Flash_ReadID(void)
{
    uint16_t id;

    Flash_CS_Low();

    SPI_TransferByte(W25Q_CMD_READ_ID);   // 发送读ID命令
    SPI_TransferByte(0x00);                 // 3个dummy字节
    SPI_TransferByte(0x00);
    SPI_TransferByte(0x00);

    id = SPI_TransferByte(0xFF) << 8;      // 读厂商ID
    id |= SPI_TransferByte(0xFF);           // 读设备ID

    Flash_CS_High();

    return id;
}

/**
 * 写使能
 * 每次写入或擦除前必须先调用
 */
void Flash_WriteEnable(void)
{
    Flash_CS_Low();
    SPI_TransferByte(W25Q_CMD_WRITE_ENABLE);
    Flash_CS_High();
}

/**
 * 读状态寄存器
 * bit0 = BUSY: 1表示正在擦除/编程，0表示空闲
 */
uint8_t Flash_ReadStatus(void)
{
    uint8_t status;

    Flash_CS_Low();
    SPI_TransferByte(W25Q_CMD_READ_STATUS);
    status = SPI_TransferByte(0xFF);
    Flash_CS_High();

    return status;
}

/**
 * 等待Flash空闲（轮询BUSY位）
 */
void Flash_WaitBusy(void)
{
    uint32_t timeout = 100000;

    while((Flash_ReadStatus() & 0x01) == 0x01)
    {
        if(--timeout == 0)
        {
            printf("Flash timeout!\r\n");
            break;
        }
    }
}

/**
 * 擦除一个扇区（4KB）
 * 注意：擦除后该扇区所有数据变为0xFF
 */
void Flash_EraseSector(uint32_t addr)
{
    Flash_WriteEnable();

    Flash_CS_Low();
    SPI_TransferByte(W25Q_CMD_SECTOR_ERASE);
    SPI_TransferByte((addr >> 16) & 0xFF);  // 地址高字节
    SPI_TransferByte((addr >> 8) & 0xFF);   // 地址中字节
    SPI_TransferByte(addr & 0xFF);           // 地址低字节
    Flash_CS_High();

    Flash_WaitBusy();  // 擦除需要时间，等待完成
}

/**
 * 页编程（写数据）
 * 注意：一次最多写256字节，且不能跨页
 */
void Flash_WriteData(uint32_t addr, uint8_t *data, uint16_t len)
{
    Flash_WriteEnable();

    Flash_CS_Low();
    SPI_TransferByte(W25Q_CMD_PAGE_PROGRAM);
    SPI_TransferByte((addr >> 16) & 0xFF);
    SPI_TransferByte((addr >> 8) & 0xFF);
    SPI_TransferByte(addr & 0xFF);

    for(uint16_t i = 0; i < len; i++)
    {
        SPI_TransferByte(data[i]);
    }

    Flash_CS_High();

    Flash_WaitBusy();  // 编程需要时间
}

/**
 * 读取数据
 * 读取没有长度限制，地址自动递增
 */
void Flash_ReadData(uint32_t addr, uint8_t *data, uint16_t len)
{
    Flash_CS_Low();

    SPI_TransferByte(W25Q_CMD_READ_DATA);
    SPI_TransferByte((addr >> 16) & 0xFF);
    SPI_TransferByte((addr >> 8) & 0xFF);
    SPI_TransferByte(addr & 0xFF);

    for(uint16_t i = 0; i < len; i++)
    {
        data[i] = SPI_TransferByte(0xFF);
    }

    Flash_CS_High();
}

/* ==================== CRC16校验 ==================== */

/**
 * CRC16校验（Modbus协议用的算法）
 * 用于验证配置数据完整性
 */
uint16_t CRC16_Calculate(uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFF;

    for(uint16_t i = 0; i < len; i++)
    {
        crc ^= data[i];
        for(uint8_t j = 0; j < 8; j++)
        {
            if(crc & 0x0001)
                crc = (crc >> 1) ^ 0xA001;
            else
                crc >>= 1;
        }
    }

    return crc;
}

/* ==================== 配置保存/加载 ==================== */

/**
 * 保存配置到Flash
 * 流程：擦除扇区 → 写入数据
 *
 * 返回0成功，1失败
 */
uint8_t Config_Save(SystemConfig_t *config)
{
    /* 计算CRC（不包括crc字段本身） */
    config->crc16 = CRC16_Calculate(
        (uint8_t *)config,
        sizeof(SystemConfig_t) - 2
    );

    /* 擦除扇区 */
    Flash_EraseSector(CONFIG_SAVE_ADDR);

    /* 写入配置 */
    Flash_WriteData(CONFIG_SAVE_ADDR,
                    (uint8_t *)config,
                    sizeof(SystemConfig_t));

    /* 回读验证 */
    SystemConfig_t verify;
    Flash_ReadData(CONFIG_SAVE_ADDR,
                   (uint8_t *)&verify,
                   sizeof(SystemConfig_t));

    if (memcmp(config, &verify, sizeof(SystemConfig_t)) != 0)
    {
        printf("Config verify failed!\r\n");
        return 1;
    }

    printf("Config saved OK\r\n");
    return 0;
}

/**
 * 从Flash加载配置
 * 流程：读取数据 → 校验魔数 → 校验CRC
 *
 * 返回0成功，1失败
 */
uint8_t Config_Load(SystemConfig_t *config)
{
    Flash_ReadData(CONFIG_SAVE_ADDR,
                   (uint8_t *)config,
                   sizeof(SystemConfig_t));

    /* 检查魔数 */
    if (config->magic != 0xDEADBEEF)
    {
        return 1;  // 数据无效
    }

    /* 检查CRC */
    uint16_t expected_crc = CRC16_Calculate(
        (uint8_t *)config,
        sizeof(SystemConfig_t) - 2
    );

    if (config->crc16 != expected_crc)
    {
        return 1;  // CRC校验失败
    }

    return 0;  // 数据有效
}
