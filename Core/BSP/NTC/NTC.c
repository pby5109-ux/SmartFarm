#include "NTC.h"
#include "adc.h"
#include "tgmath.h"

extern uint16_t rain_and_NTC_message[2];

float ADC2Resistance(uint16_t adc_value) {
    return (adc_value / (4095.0f - adc_value)) * 10000.0f;
}
/**
 * 获得土壤温度
 * 测量到的传感器的电压值
 * @return -40~105的温度值
 */
float soil_temperature_Get(float R1) {
    float B = 3950.0f;
    float R2 = 10000.0f;
    float T2 = 25.0f;
    return (1.0 / ((1.0 / B) * log(R1 / R2) + (1.0 / (T2 + 273.15))) - 273.15);
}

