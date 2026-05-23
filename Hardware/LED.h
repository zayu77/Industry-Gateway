#ifndef __LED_H
#define __LED_H

void LED_Init(void); //可以被外部声明

void LED_Control(GPIO_TypeDef* GPIOx, uint16_t GPIO_Pin, uint8_t state);

void LED1_ON(void);

void LED1_OFF(void);

void LED1_Turn(void);

void LED2_ON(void);

void LED2_OFF(void);

void LED2_Turn(void);

#endif
