#include "main.h"
#include "adc.h"
#include "dma.h"
#include "spi.h"
#include "gpio.h"

#include "app_cpp.h"
#include "app_cpp.hpp"
#include "st7789.h"
#include "Joystick.h"
#include <stdint.h>
#include <stdio.h>
#include "image_data.h"

uint16_t adc_buffer[2];
uint8_t display_buf[20];
Joystick_t joystick1 = JOYSTICK_CREATE(&hadc1, adc_buffer, 2, 0, 1, GPIOB, GPIO_PIN_10, GPIO_PIN_RESET, 100);
App app;

void App::init()
{
    ST7789_Init();
    Joystick_Init(&joystick1);
    HAL_Delay(50);
    Joystick_Calibrate(&joystick1);

    ST7789_Fill_Color(BLACK);
}

void App::loop()
{
    Joystick_Update(&joystick1);
    // sprintf((char *)display_buf, "joy_x:%d   ", joystick1.state.x);
    // ST7789_WriteString(0, 0, (char *)display_buf, Font_11x18, YELLOW, BLACK);
    // sprintf((char *)display_buf, "joy_y:%d   ", joystick1.state.y);
    // ST7789_WriteString(0, 18, (char *)display_buf, Font_11x18, YELLOW, BLACK);
    // sprintf((char *)display_buf, "joy_p:%d   ", joystick1.state.pressed);
    // ST7789_WriteString(0, 36, (char *)display_buf, Font_11x18, YELLOW, BLACK);
}



void App_Init(void)
{
    app.init();
}

void App_Loop(void)
{
    app.loop();
}
