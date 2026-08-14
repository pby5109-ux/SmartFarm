/**
 * @file    low_power.h
 * @brief   STM32F103 低功耗管理模块
 *          支持 Stop 模式进入 + RTC/IWDG 定时唤醒 + 外部EXTI唤醒
 *
 * 使用流程：
 *   1. 初始化：LP_Init(WAKEUP_SOURCE_RTC | WAKEUP_SOURCE_EXTI)
 *   2. 进入低功耗：LP_EnterStop(30)  // 30秒后自动唤醒
 *   3. 唤醒后：LP_WakeupRestore()    // 恢复时钟（自动在内部调用）
 */

#ifndef LOW_POWER_H
#define LOW_POWER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "main.h"
#include <stdint.h>

/* ============================================================================
 * 唤醒源掩码（可按位OR组合）
 * ============================================================================ */
#define WAKEUP_SOURCE_RTC   (1U << 0)   /*!< RTC 闹钟定时唤醒 */
#define WAKEUP_SOURCE_EXTI  (1U << 1)   /*!< 外部中断（按键等）唤醒 */

/* ============================================================================
 * 低功耗状态
 * ============================================================================ */
typedef enum {
    LP_STATE_ACTIVE   = 0,  /*!< 正常运行 */
    LP_STATE_SLEEPING = 1,  /*!< 已进入 Stop 模式 */
} LP_State_t;

/* ============================================================================
 * 回调函数类型
 * ============================================================================ */
typedef void (*LP_WakeupCallback_t)(void);   /*!< 唤醒后用户回调（可选） */

/* ============================================================================
 * API 声明
 * ============================================================================ */

/**
 * @brief  初始化低功耗模块（RTC + EXTI唤醒源初始化）
 * @param  wakeup_sources  唤醒源掩码，如 WAKEUP_SOURCE_RTC | WAKEUP_SOURCE_EXTI
 */
void LP_Init(uint32_t wakeup_sources);

/**
 * @brief  进入 Stop 模式（调用后 CPU 停止，等待唤醒）
 * @param  sleep_seconds  定时唤醒秒数（0 = 不设置RTC，仅等外部中断唤醒）
 * @note   唤醒后此函数返回，时钟已自动恢复
 */
void LP_EnterStop(uint32_t sleep_seconds);

/**
 * @brief  唤醒后恢复系统时钟（Stop模式会关闭PLL/HSE，必须重新启动）
 * @note   LP_EnterStop内部已调用，一般不需要手动调用
 */
void LP_WakeupRestore(void);

/**
 * @brief  注册唤醒回调（唤醒并恢复时钟后触发）
 * @param  cb  回调函数指针，NULL 则清除
 */
void LP_RegisterWakeupCallback(LP_WakeupCallback_t cb);

/**
 * @brief  获取当前低功耗状态
 */
LP_State_t LP_GetState(void);

/**
 * @brief  RTC 闹钟中断服务（在 stm32f1xx_it.c 的 RTC_Alarm_IRQHandler 中调用）
 */
void LP_RTC_AlarmIRQHandler(void);

#ifdef __cplusplus
}
#endif

#endif /* LOW_POWER_H */
