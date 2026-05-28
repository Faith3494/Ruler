#include "led.h"
int main(void)
{
    u32 i;
    LED_Init();
    while(1) {
        LED1_TOGGLE();
        LED2_TOGGLE();
        LED3_TOGGLE();
        LED4_TOGGLE();
        i = 1000000;
        while(i--);
    }
}



