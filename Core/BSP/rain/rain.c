#include "rain.h"
#include "usart.h"
#include "adc.h"

uint16_t rain_and_NTC_message[2];

/*
 *开启ADC1的DMA传输，采集数据,但是要注意这里面有两个传感器的值
 *rain_and_NTC_message[0]是降雨量的数据，rain_and_NTC_message[1]是NTC传感器的数据
*/
void Rain_init(void) {
  HAL_ADC_Start_DMA(&hadc1, (uint32_t *)rain_and_NTC_message, sizeof(rain_and_NTC_message)/sizeof(uint16_t));
}

/**
 * 获得下雨大小
 * 此值仅是雨水打在传感器上，导致传感器电阻减小
 * 随后测量到的传感器的电压值
 * 仅能相对地展示降雨大小，无法精确地表示降雨量
 * @return 0~100的降雨值，0表示无雨，100表示大雨
 */
uint16_t Rain_Get() {
  uint16_t adc = rain_and_NTC_message[0];
  if (adc > 4000) {
    adc = 4000;
  }
  return 100 - adc / 40;
}
