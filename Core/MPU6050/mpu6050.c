#include "mpu6050.h"

#include "i2c.h"

static MPU6050Bus_t g_mpu6050_bus = {0};

static HAL_StatusTypeDef MPU6050_EnsureBus(void)
{
    if (g_mpu6050_bus.hi2c != NULL)
    {
        return HAL_OK;
    }

    return MPU6050_BindDefaultBus();
}

static uint8_t MPU6050_DeviceAddress7Bit(void)
{
    if (g_mpu6050_bus.address != 0U)
    {
        return (uint8_t)(g_mpu6050_bus.address >> 1);
    }

    return MPU_ADDR;
}

static uint16_t MPU6050_ToHalAddress(uint8_t address)
{
    return (uint16_t)(address << 1);
}

HAL_StatusTypeDef MPU6050_BindBus(I2C_HandleTypeDef *hi2c, uint16_t address)
{
    if (hi2c == NULL)
    {
        return HAL_ERROR;
    }

    g_mpu6050_bus.hi2c = hi2c;
    g_mpu6050_bus.address = address;
    return HAL_OK;
}

HAL_StatusTypeDef MPU6050_BindDefaultBus(void)
{
    return MPU6050_BindBus(&hi2c1, MPU6050_DEFAULT_I2C_ADDRESS);
}

const MPU6050Bus_t *MPU6050_GetBus(void)
{
    return &g_mpu6050_bus;
}

uint8_t MPU_Init(void)
{
    uint8_t res;

    if (MPU6050_EnsureBus() != HAL_OK)
    {
        return 1;
    }

    MPU_Write_Byte(MPU_PWR_MGMT1_REG, 0x80U);
    delay_ms(100);
    MPU_Write_Byte(MPU_PWR_MGMT1_REG, 0x00U);
    MPU_Set_Gyro_Fsr(3U);
    MPU_Set_Accel_Fsr(0U);
    MPU_Set_Rate(100U);
    MPU_Write_Byte(MPU_INT_EN_REG, 0x00U);
    MPU_Write_Byte(MPU_USER_CTRL_REG, 0x00U);
    MPU_Write_Byte(MPU_FIFO_EN_REG, 0x00U);
    MPU_Write_Byte(MPU_INTBP_CFG_REG, 0x80U);
    res = MPU_Read_Byte(MPU_DEVICE_ID_REG);
    if (res == MPU_ADDR)
    {
        MPU_Write_Byte(MPU_PWR_MGMT1_REG, 0x01U);
        MPU_Write_Byte(MPU_PWR_MGMT2_REG, 0x00U);
        MPU_Set_Rate(100U);
        return 0;
    }

    return 1;
}

uint8_t MPU_Set_Gyro_Fsr(uint8_t fsr)
{
    return MPU_Write_Byte(MPU_GYRO_CFG_REG, (uint8_t)(fsr << 3));
}

uint8_t MPU_Set_Accel_Fsr(uint8_t fsr)
{
    return MPU_Write_Byte(MPU_ACCEL_CFG_REG, (uint8_t)(fsr << 3));
}

uint8_t MPU_Set_LPF(uint16_t lpf)
{
    uint8_t data = 0;

    if (lpf >= 188U)
    {
        data = 1U;
    }
    else if (lpf >= 98U)
    {
        data = 2U;
    }
    else if (lpf >= 42U)
    {
        data = 3U;
    }
    else if (lpf >= 20U)
    {
        data = 4U;
    }
    else if (lpf >= 10U)
    {
        data = 5U;
    }
    else
    {
        data = 6U;
    }

    return MPU_Write_Byte(MPU_CFG_REG, data);
}

uint8_t MPU_Set_Rate(uint16_t rate)
{
    uint8_t data;

    if (rate > 1000U)
    {
        rate = 1000U;
    }
    if (rate < 4U)
    {
        rate = 4U;
    }

    data = (uint8_t)(1000U / rate - 1U);
    data = MPU_Write_Byte(MPU_SAMPLE_RATE_REG, data);
    if (data != 0U)
    {
        return data;
    }

    return MPU_Set_LPF(rate / 2U);
}

uint8_t MPU_Set_Fifo(uint8_t sens)
{
    return MPU_Write_Byte(MPU_FIFO_EN_REG, sens);
}

short MPU_Get_Temperature(void)
{
    uint8_t buf[2];
    short raw;
    float temp;

    MPU_Read_Len(MPU6050_DeviceAddress7Bit(), MPU_TEMP_OUTH_REG, 2U, buf);
    raw = (short)(((uint16_t)buf[0] << 8) | buf[1]);
    temp = 36.53f + ((float)raw) / 340.0f;
    return (short)(temp * 100.0f);
}

uint8_t MPU_Get_Gyroscope(short *gx, short *gy, short *gz)
{
    uint8_t buf[6];
    uint8_t res = MPU_Read_Len(MPU6050_DeviceAddress7Bit(), MPU_GYRO_XOUTH_REG, 6U, buf);

    if (res == 0U)
    {
        *gx = (short)(((uint16_t)buf[0] << 8) | buf[1]);
        *gy = (short)(((uint16_t)buf[2] << 8) | buf[3]);
        *gz = (short)(((uint16_t)buf[4] << 8) | buf[5]);
    }

    return res;
}

uint8_t MPU_Get_Accelerometer(short *ax, short *ay, short *az)
{
    uint8_t buf[6];
    uint8_t res = MPU_Read_Len(MPU6050_DeviceAddress7Bit(), MPU_ACCEL_XOUTH_REG, 6U, buf);

    if (res == 0U)
    {
        *ax = (short)(((uint16_t)buf[0] << 8) | buf[1]);
        *ay = (short)(((uint16_t)buf[2] << 8) | buf[3]);
        *az = (short)(((uint16_t)buf[4] << 8) | buf[5]);
    }

    return res;
}

uint8_t MPU_Write_Len(uint8_t addr, uint8_t reg, uint8_t len, uint8_t *buf)
{
    if ((buf == NULL) || (len == 0U) || (MPU6050_EnsureBus() != HAL_OK))
    {
        return 1;
    }

    if (HAL_I2C_Mem_Write(g_mpu6050_bus.hi2c,
                          MPU6050_ToHalAddress(addr),
                          reg,
                          I2C_MEMADD_SIZE_8BIT,
                          buf,
                          len,
                          100U) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

uint8_t MPU_Read_Len(uint8_t addr, uint8_t reg, uint8_t len, uint8_t *buf)
{
    if ((buf == NULL) || (len == 0U) || (MPU6050_EnsureBus() != HAL_OK))
    {
        return 1;
    }

    if (HAL_I2C_Mem_Read(g_mpu6050_bus.hi2c,
                         MPU6050_ToHalAddress(addr),
                         reg,
                         I2C_MEMADD_SIZE_8BIT,
                         buf,
                         len,
                         100U) != HAL_OK)
    {
        return 1;
    }

    return 0;
}

uint8_t MPU_Write_Byte(uint8_t reg, uint8_t data)
{
    return MPU_Write_Len(MPU6050_DeviceAddress7Bit(), reg, 1U, &data);
}

uint8_t MPU_Read_Byte(uint8_t reg)
{
    uint8_t res = 0;

    if (MPU_Read_Len(MPU6050_DeviceAddress7Bit(), reg, 1U, &res) != 0U)
    {
        return 0xFFU;
    }

    return res;
}
