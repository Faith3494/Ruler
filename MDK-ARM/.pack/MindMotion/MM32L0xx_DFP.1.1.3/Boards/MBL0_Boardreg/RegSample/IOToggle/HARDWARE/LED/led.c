#include "led.h"

void LED_Init(void)
{

    RCC->AHBENR |= 0x3 << 17;

    GPIOA->CRH |= GPIO_CRH_MODE15;
    GPIOA->ODR |= GPIO_ODR_ODR15;

    GPIOB->CRL |= GPIO_CRL_MODE3 | GPIO_CRL_MODE4 | GPIO_CRL_MODE5;
    GPIOB->ODR |= GPIO_ODR_ODR3 | GPIO_ODR_ODR4 | GPIO_ODR_ODR5;

    LED1_OFF();
    LED2_OFF();
    LED3_OFF();
    LED4_OFF();
}

