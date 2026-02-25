#include "stm32f10x.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "stm32f10x_usart.h"
#include "stm32f10x_tim.h"
#include <stdio.h>

/* ================== DHT11 CONFIG ================== */
#define DHT_PORT GPIOA
#define DHT_PIN  GPIO_Pin_1

/* ================== DELAY ================== */
void TIM2_Init(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

    TIM_TimeBaseInitTypeDef tim;
    tim.TIM_Prescaler = 72 - 1;      // 72MHz / 72 = 1MHz (1us)
    tim.TIM_Period = 0xFFFF;
    tim.TIM_CounterMode = TIM_CounterMode_Up;
    tim.TIM_ClockDivision = TIM_CKD_DIV1;

    TIM_TimeBaseInit(TIM2, &tim);
    TIM_Cmd(TIM2, ENABLE);
}

void Delay_us(uint16_t us)
{
    TIM_SetCounter(TIM2, 0);
    while (TIM_GetCounter(TIM2) < us);
}

void Delay_ms(uint32_t ms)
{
    while (ms--)
    {
        Delay_us(1000);
    }
}

/* ================== DHT11 ================== */
// Kh?i t?o Clock riêng cho DHT11 d? tránh ph? thu?c vào UART
void DHT_Init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
}

void DHT_Pin_Output(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = DHT_PIN;
    gpio.GPIO_Mode = GPIO_Mode_Out_PP; // Push-Pull d? kéo m?c th?p d?t khoát hon
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT_PORT, &gpio);
}

void DHT_Pin_Input(void)
{
    GPIO_InitTypeDef gpio;
    gpio.GPIO_Pin = DHT_PIN;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING; // Ð?c tín hi?u th? n?i (Module thu?ng có s?n tr? kéo lên)
    GPIO_Init(DHT_PORT, &gpio);
}

uint8_t DHT_Start(void)
{
    uint16_t timeout = 0;

    DHT_Pin_Output();
    GPIO_ResetBits(DHT_PORT, DHT_PIN);
    Delay_ms(18);              // MCU kéo chân DATA xu?ng th?p >18ms

    GPIO_SetBits(DHT_PORT, DHT_PIN);
    Delay_us(30);              // MCU kéo lên cao 20-40us r?i nh? ra

    DHT_Pin_Input();

    // 1. Ch? DHT11 kéo xu?ng th?p (Ph?n h?i)
    timeout = 0;
    while (GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN))
    {
        Delay_us(1);
        if (++timeout > 100) return 1; // Quá 100us không th?y kéo xu?ng -> L?i
    }

    // 2. Ch? DHT11 kéo lên cao (Chu?n b? g?i d? li?u)
    timeout = 0;
    while (!GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN))
    {
        Delay_us(1);
        if (++timeout > 100) return 1; 
    }

    // 3. Ch? DHT11 kéo xu?ng th?p l?i (B?t d?u truy?n bit d?u tiên)
    timeout = 0;
    while (GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN))
    {
        Delay_us(1);
        if (++timeout > 100) return 1;
    }

    return 0; // Kh?i d?ng thành công
}

uint8_t DHT_ReadByte(void)
{
    uint8_t i, data = 0;
    uint16_t timeout;

    for (i = 0; i < 8; i++)
    {
        // Ch? DHT11 kéo lên HIGH d? b?t d?u 1 bit
        timeout = 0;
        while (!GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN))
        {
            Delay_us(1);
            if (++timeout > 100) break;
        }

        Delay_us(40); // Ch? 40us d? ki?m tra d? r?ng c?a xung HIGH

        data <<= 1; // D?ch trái 1 bit (nhanh hon phép nhân r?t nhi?u)
        
        // N?u sau 40us chân v?n ? m?c HIGH -> Bit 1
        if (GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN))
        {
            data |= 1; // Ghi bit 1 vào bi?n data
            
            // Ch? cho d?n khi DHT11 kéo xu?ng LOW l?i d? k?t thúc bit này
            timeout = 0;
            while (GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN))
            {
                Delay_us(1);
                if (++timeout > 100) break;
            }
        }
        // N?u LOW -> Bit 0 (không c?n làm gì vì bit v?a d?ch vào m?c d?nh là 0)
    }

    return data;
}

uint8_t DHT_Read(uint8_t *temp, uint8_t *humi)
{
    uint8_t rh_int, rh_dec, t_int, t_dec, checksum;

    if (DHT_Start()) return 1;

    rh_int   = DHT_ReadByte();
    rh_dec   = DHT_ReadByte();
    t_int    = DHT_ReadByte();
    t_dec    = DHT_ReadByte();
    checksum = DHT_ReadByte();

    if ((rh_int + rh_dec + t_int + t_dec) != checksum) return 2;

    *temp = t_int;
    *humi = rh_int;
    return 0;
}

/* ================== UART ================== */
void USART1_Init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1 | RCC_APB2Periph_GPIOA, ENABLE);

    GPIO_InitTypeDef gpio;

    // TX - PA9
    gpio.GPIO_Pin = GPIO_Pin_9;
    gpio.GPIO_Mode = GPIO_Mode_AF_PP;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &gpio);

    // RX - PA10
    gpio.GPIO_Pin = GPIO_Pin_10;
    gpio.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(GPIOA, &gpio);

    USART_InitTypeDef us;
    us.USART_BaudRate =115200;
    us.USART_WordLength = USART_WordLength_8b;
    us.USART_StopBits = USART_StopBits_1;
    us.USART_Parity = USART_Parity_No;
    us.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    us.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;

    USART_Init(USART1, &us);
    USART_Cmd(USART1, ENABLE);
}

void UART_SendString(char *str)
{
    while (*str)
    {
        USART_SendData(USART1, *str++);
        while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
    }
}

/* ================== MAIN ================== */
int main(void)
{
    uint8_t temp, humi;
    char buf[50];

    // Kh?i t?o h? th?ng
    SystemInit();
    TIM2_Init();
    DHT_Init(); // Thêm hàm c?p Clock cho GPIOA ? dây
    USART1_Init();

    UART_SendString("System Ready!\r\n");

    while (1)
    {
        uint8_t status = DHT_Read(&temp, &humi);
        if (status == 0)
        {
            sprintf(buf, "Temp: %d C | Humi: %d %%\r\n", temp, humi);
            UART_SendString(buf);
        }
        else if (status == 1)
        {
            UART_SendString("DHT11 ERROR: No Response\r\n");
        }
        else if (status == 2)
        {
            UART_SendString("DHT11 ERROR: Checksum Failed\r\n");
        }

        Delay_ms(2000);    // DHT11 c?n ít nh?t 1.5 - 2 giây d? ph?c h?i gi?a các l?n do
    }
}