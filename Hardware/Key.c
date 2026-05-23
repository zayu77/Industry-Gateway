#include "stm32f10x.h"
#include "Delay.h"

void Key_Init(void){
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB,ENABLE);
	
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Mode=GPIO_Mode_IPU;
	GPIO_InitStructure.GPIO_Pin=GPIO_Pin_1|GPIO_Pin_11;
	GPIO_InitStructure.GPIO_Speed=GPIO_Speed_50MHz;
	GPIO_Init(GPIOB,&GPIO_InitStructure);
}

uint8_t Key_GetNum(void){
	uint8_t KeyNum=0;
	if(GPIO_ReadInputDataBit(GPIOB,1)==0){
		Delay_ms(20);//防抖
		while(GPIO_ReadInputDataBit(GPIOB,1)==0);// // 等待按键释放
		Delay_ms(20);
		KeyNum=1;
	}
	if(GPIO_ReadInputDataBit(GPIOB,11)==0){
		Delay_ms(20);//防抖
		while(GPIO_ReadInputDataBit(GPIOB,11)==0);
		Delay_ms(20);
		KeyNum=2;
	}
	return KeyNum;
}
