#include "Motor.h"
#include "tim.h"


void motor_on() {
    HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
    // 配置通道1的占空比，影响电机转速（占空比过低可能导致电机无法启动）
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 85);
}
void motor_off() {
    HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);
    // 停止PWM输出，电机停止转动
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, 0);
}
