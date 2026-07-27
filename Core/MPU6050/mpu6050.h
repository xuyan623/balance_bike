#ifndef __MPU6050_H
#define __MPU6050_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f1xx_hal.h"

typedef struct
{
    float pitch;
    float roll;
    float yaw;
    short gyro_x;
    short gyro_y;
    short gyro_z;
    short acc_x;
    short acc_y;
    short acc_z;
} MPU_t;

typedef struct
{
    I2C_HandleTypeDef *hi2c;
    uint16_t address;
} MPU6050Bus_t;

#define MPU6050_DEFAULT_I2C_ADDRESS ((uint16_t)(0x68U << 1))
#define MPU_ADDR                    0x68U

#define delay_ms HAL_Delay

#define MPU_SELF_TESTX_REG         0x0DU
#define MPU_SELF_TESTY_REG         0x0EU
#define MPU_SELF_TESTZ_REG         0x0FU
#define MPU_SELF_TESTA_REG         0x10U
#define MPU_SAMPLE_RATE_REG        0x19U
#define MPU_CFG_REG                0x1AU
#define MPU_GYRO_CFG_REG           0x1BU
#define MPU_ACCEL_CFG_REG          0x1CU
#define MPU_MOTION_DET_REG         0x1FU
#define MPU_FIFO_EN_REG            0x23U
#define MPU_I2CMST_CTRL_REG        0x24U
#define MPU_I2CSLV0_ADDR_REG       0x25U
#define MPU_I2CSLV0_REG            0x26U
#define MPU_I2CSLV0_CTRL_REG       0x27U
#define MPU_I2CSLV1_ADDR_REG       0x28U
#define MPU_I2CSLV1_REG            0x29U
#define MPU_I2CSLV1_CTRL_REG       0x2AU
#define MPU_I2CSLV2_ADDR_REG       0x2BU
#define MPU_I2CSLV2_REG            0x2CU
#define MPU_I2CSLV2_CTRL_REG       0x2DU
#define MPU_I2CSLV3_ADDR_REG       0x2EU
#define MPU_I2CSLV3_REG            0x2FU
#define MPU_I2CSLV3_CTRL_REG       0x30U
#define MPU_I2CSLV4_ADDR_REG       0x31U
#define MPU_I2CSLV4_REG            0x32U
#define MPU_I2CSLV4_DO_REG         0x33U
#define MPU_I2CSLV4_CTRL_REG       0x34U
#define MPU_I2CSLV4_DI_REG         0x35U
#define MPU_I2CMST_STA_REG         0x36U
#define MPU_INTBP_CFG_REG          0x37U
#define MPU_INT_EN_REG             0x38U
#define MPU_INT_STA_REG            0x3AU
#define MPU_ACCEL_XOUTH_REG        0x3BU
#define MPU_ACCEL_XOUTL_REG        0x3CU
#define MPU_ACCEL_YOUTH_REG        0x3DU
#define MPU_ACCEL_YOUTL_REG        0x3EU
#define MPU_ACCEL_ZOUTH_REG        0x3FU
#define MPU_ACCEL_ZOUTL_REG        0x40U
#define MPU_TEMP_OUTH_REG          0x41U
#define MPU_TEMP_OUTL_REG          0x42U
#define MPU_GYRO_XOUTH_REG         0x43U
#define MPU_GYRO_XOUTL_REG         0x44U
#define MPU_GYRO_YOUTH_REG         0x45U
#define MPU_GYRO_YOUTL_REG         0x46U
#define MPU_GYRO_ZOUTH_REG         0x47U
#define MPU_GYRO_ZOUTL_REG         0x48U
#define MPU_I2CSLV0_DO_REG         0x63U
#define MPU_I2CSLV1_DO_REG         0x64U
#define MPU_I2CSLV2_DO_REG         0x65U
#define MPU_I2CSLV3_DO_REG         0x66U
#define MPU_I2CMST_DELAY_REG       0x67U
#define MPU_SIGPATH_RST_REG        0x68U
#define MPU_MDETECT_CTRL_REG       0x69U
#define MPU_USER_CTRL_REG          0x6AU
#define MPU_PWR_MGMT1_REG          0x6BU
#define MPU_PWR_MGMT2_REG          0x6CU
#define MPU_FIFO_CNTH_REG          0x72U
#define MPU_FIFO_CNTL_REG          0x73U
#define MPU_FIFO_RW_REG            0x74U
#define MPU_DEVICE_ID_REG          0x75U

HAL_StatusTypeDef MPU6050_BindBus(I2C_HandleTypeDef *hi2c, uint16_t address);
HAL_StatusTypeDef MPU6050_BindDefaultBus(void);
const MPU6050Bus_t *MPU6050_GetBus(void);

uint8_t MPU_Init(void);
uint8_t MPU_Write_Len(uint8_t addr, uint8_t reg, uint8_t len, uint8_t *buf);
uint8_t MPU_Read_Len(uint8_t addr, uint8_t reg, uint8_t len, uint8_t *buf);
uint8_t MPU_Write_Byte(uint8_t reg, uint8_t data);
uint8_t MPU_Read_Byte(uint8_t reg);

uint8_t MPU_Set_Gyro_Fsr(uint8_t fsr);
uint8_t MPU_Set_Accel_Fsr(uint8_t fsr);
uint8_t MPU_Set_LPF(uint16_t lpf);
uint8_t MPU_Set_Rate(uint16_t rate);
uint8_t MPU_Set_Fifo(uint8_t sens);

short MPU_Get_Temperature(void);
uint8_t MPU_Get_Gyroscope(short *gx, short *gy, short *gz);
uint8_t MPU_Get_Accelerometer(short *ax, short *ay, short *az);

#ifdef __cplusplus
}
#endif

#endif
