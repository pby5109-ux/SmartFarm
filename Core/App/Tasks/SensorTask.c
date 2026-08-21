/**
 * @file SensorTask.c
 * @brief 传感器数据采集和报警检测任务
 * 
 * 本任务负责：
 * 1. 初始化所有传感器（AHT20温湿度、土壤湿度、光照、降雨量）
 * 2. 定期读取传感器数据并更新全局状态
 * 3. 检查环境参数是否超出安全范围
 * 4. 当检测到异常时，发送报警消息到BLE队列并启动蜂鸣器
 * 
 * 任务优先级：osPriorityNormal
 * 任务周期：1000ms（1秒）
 */

#include "aht20/aht20.h"
#include "cmsis_os2.h"
#include "freertos.h"
#include "global/farmState.h"
#include "light/light.h"
#include "main.h"
#include "rain/rain.h"
#include "NTC/NTC.h"
#include "soil_moisture/soil_moisture.h"
#include "pump/pump.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "utils.h"
#include "BeepTimer.h"
#include "Motor/Motor.h"

// ==================== [2026-08-21 修改：控制与报警策略 BEGIN] ====================
// 水泵开启阈值沿用minSoilMoisture，关闭阈值在其基础上增加5%，避免临界值附近频繁启停。
#define PUMP_HYSTERESIS_PERCENT 5U

typedef struct {
  uint8_t lowActive;
  uint8_t highActive;
} RangeAlarmState_t;

/**
 * @brief 把动态消息交给BLE队列；入队失败时所有权仍在SensorTask，必须立即释放。
 */
static void QueueBleMessageOrFree(char *msg) {
  // 原逻辑保留：osMessageQueuePut(BLEQueueHandle, &msg, 0, 0);
  if (osMessageQueuePut(BLEQueueHandle, &msg, 0, 0) != osOK) {
    vPortFree(msg);
  }
}

static void SendFloatEvent(const char *type, const char *reason, float value) {
  char *msg = pvPortMalloc(100);
  if (msg == NULL) {
    return;
  }

  int valueInt, valueDec;
  floatToIntDec(value, &valueInt, &valueDec);
  snprintf(msg, 100, "{\"type\":\"%s\", \"reason\":\"%s\", \"value\":%d.%d}",
           type, reason, valueInt, valueDec);
  QueueBleMessageOrFree(msg);
}

static void SendIntEvent(const char *type, const char *reason, int value) {
  char *msg = pvPortMalloc(100);
  if (msg == NULL) {
    return;
  }

  snprintf(msg, 100, "{\"type\":\"%s\", \"reason\":\"%s\", \"value\":%d}",
           type, reason, value);
  QueueBleMessageOrFree(msg);
}
// ==================== [2026-08-21 修改：控制与报警策略 END] ====================

/**
 * @brief 发送浮点数类型的报警消息
 * 
 * 分配内存创建JSON格式的报警消息，并通过队列发送给BLETask
 * 消息格式：{"type":"warning", "reason":"报警原因", "value":数值}
 * 
 * @param reason 报警原因字符串（如"temperature_high"）
 * @param value 报警时的数值（浮点数）
 * 
 * @note 使用pvPortMalloc分配内存；入队成功后BLETask释放，入队失败时SensorTask释放
 */
static void SendWarningFloat(const char *reason, float value) {
  SendFloatEvent("warning", reason, value);
}

static void SendRecoveredFloat(const char *reason, float value) {
  SendFloatEvent("recovered", reason, value);
}

/**
 * @brief 发送整数类型的报警消息
 * 
 * 分配内存创建JSON格式的报警消息，并通过队列发送给BLETask
 * 消息格式：{"type":"warning", "reason":"报警原因", "value":数值}
 * 
 * @param reason 报警原因字符串（如"soil_moisture_low"）
 * @param value 报警时的数值（整数）
 * 
 * @note 使用pvPortMalloc分配内存；入队成功后BLETask释放，入队失败时SensorTask释放
 */
static void SendWarningInt(const char *reason, int value) {
  SendIntEvent("warning", reason, value);
}

static void SendRecoveredInt(const char *reason, int value) {
  SendIntEvent("recovered", reason, value);
}

/**
 * @brief 检查浮点数是否在安全范围内
 * 
 * 如果值超出范围，发送相应的报警消息
 * 
 * @param value 要检查的浮点数值
 * @param min 最小值阈值
 * @param max 最大值阈值
 * @param minReason 低于最小值时的报警原因字符串
 * @param maxReason 高于最大值时的报警原因字符串
 * @return 返回1表示有报警，返回0表示正常
 */
static uint8_t CheckRangeFloat(float value, float min, float max, const char *minReason,
                               const char *maxReason, RangeAlarmState_t *state) {
  const uint8_t lowNow = (value < min);
  const uint8_t highNow = (value > max);

  // ==================== [2026-08-21 修改：浮点报警边沿 BEGIN] ====================
  // 原逻辑保留：
  // uint8_t warning = 0;
  // if (value < min) { SendWarningFloat(minReason, value); warning = 1; }
  // if (value > max) { SendWarningFloat(maxReason, value); warning = 1; }
  // return warning;
  // 新逻辑：只在正常→异常时报警，在异常→正常时发送恢复消息。
  if (lowNow && !state->lowActive) {
    SendWarningFloat(minReason, value);
  } else if (!lowNow && state->lowActive) {
    SendRecoveredFloat(minReason, value);
  }

  if (highNow && !state->highActive) {
    SendWarningFloat(maxReason, value);
  } else if (!highNow && state->highActive) {
    SendRecoveredFloat(maxReason, value);
  }

  state->lowActive = lowNow;
  state->highActive = highNow;
  // ==================== [2026-08-21 修改：浮点报警边沿 END] ====================
  return (uint8_t)(lowNow || highNow);
}

/**
 * @brief 检查整数是否在安全范围内
 * 
 * 如果值超出范围，发送相应的报警消息
 * 
 * @param value 要检查的整数值
 * @param min 最小值阈值
 * @param max 最大值阈值
 * @param minReason 低于最小值时的报警原因字符串
 * @param maxReason 高于最大值时的报警原因字符串
 * @return 返回1表示有报警，返回0表示正常
 */
static uint8_t CheckRangeInt(int value, int min, int max, const char *minReason,
                             const char *maxReason, RangeAlarmState_t *state) {
  const uint8_t lowNow = (value < min);
  const uint8_t highNow = (value > max);

  // ==================== [2026-08-21 修改：整数报警边沿 BEGIN] ====================
  // 原逻辑保留：
  // uint8_t warning = 0;
  // if (value < min) { SendWarningInt(minReason, value); warning = 1; }
  // if (value > max) { SendWarningInt(maxReason, value); warning = 1; }
  // return warning;
  // 新逻辑：只在状态边沿发送warning/recovered，持续异常不重复入队。
  if (lowNow && !state->lowActive) {
    SendWarningInt(minReason, value);
  } else if (!lowNow && state->lowActive) {
    SendRecoveredInt(minReason, value);
  }

  if (highNow && !state->highActive) {
    SendWarningInt(maxReason, value);
  } else if (!highNow && state->highActive) {
    SendRecoveredInt(maxReason, value);
  }

  state->lowActive = lowNow;
  state->highActive = highNow;
  // ==================== [2026-08-21 修改：整数报警边沿 END] ====================
  return (uint8_t)(lowNow || highNow);
}

/**
 * @brief 传感器任务主函数
 * 
 * 任务执行流程：
 * 1. 初始化环境安全范围阈值
 * 2. 初始化所有传感器（需要互斥锁保护I2C总线）
 * 3. 进入主循环：
 *    - 读取所有传感器数据
 *    - 更新全局状态变量
 *    - 检查各参数是否超出安全范围
 *    - 如有异常，发送报警并启动蜂鸣器
 *    - 延时1秒后继续下一次循环
 * 
 * @param argument 任务参数（未使用）
 * 
 * @note 
 * - 使用i2c1Mutex互斥锁保护I2C1总线，因为OLED和AHT20共享I2C1
 * - 任务周期为1秒，保证数据更新及时且不会过于频繁
 */
void StartSensorTask(void *argument) {
  static RangeAlarmState_t soilTemperatureAlarm = {0};
  static RangeAlarmState_t temperatureAlarm = {0};
  static RangeAlarmState_t humidityAlarm = {0};
  static RangeAlarmState_t soilMoistureAlarm = {0};
  static RangeAlarmState_t lightIntensityAlarm = {0};
  static uint8_t rainGaugeHighActive = 0;
  static uint8_t beeperAlarmActive = 0;

  // 初始化环境安全范围阈值（设置默认值）
  EnvSafeRange_Init();
  
  // 初始化AHT20温湿度传感器（需要I2C通信，使用互斥锁保护）
  osMutexAcquire(i2c1MutexHandle, osWaitForever);
  AHT20_Init();
  osMutexRelease(i2c1MutexHandle);
  
  // 初始化其他传感器（使用ADC，不需要I2C）
  Rain_init();           // 降雨量传感器
  SoilMoisture_init();   // 土壤湿度传感器
  
  // 主循环：定期采集传感器数据并检测报警
  for (;;) {
    // 读取AHT20温湿度传感器数据（需要I2C通信，使用互斥锁保护）
    osMutexAcquire(i2c1MutexHandle, osWaitForever);
    AHT20_Read(&farmState.temperature, &farmState.humidity);
    osMutexRelease(i2c1MutexHandle);
    
    // 读取其他传感器数据（使用ADC，不需要互斥锁）
    farmState.rainGauge = Rain_Get();           // 读取降雨量
    farmState.soilMoisture = SoilMoisture_Get(); // 读取土壤湿度
    farmState.lightIntensity = Light_Get();     // 读取光照强度
    farmState.soil_temperature = soil_temperature_Get(ADC2Resistance(rain_and_NTC_message[1])); // 读取土壤温度

    // ==================== [2026-08-21 修改：水泵5%滞回 BEGIN] ====================
    // 原逻辑保留：
    // if (farmState.soilMoisture < farmSafeRange.minSoilMoisture) {
    //   Pump_On();
    //   farmState.waterPumpState = 1;
    // } else {
    //   Pump_Off();
    //   farmState.waterPumpState = 0;
    // }
    uint16_t pumpOffThreshold = farmSafeRange.minSoilMoisture + PUMP_HYSTERESIS_PERCENT;
    if (pumpOffThreshold > farmSafeRange.maxSoilMoisture) {
      pumpOffThreshold = farmSafeRange.maxSoilMoisture;
    }

    if (!farmState.waterPumpState &&
        farmState.soilMoisture < farmSafeRange.minSoilMoisture) {
      Pump_On();
      farmState.waterPumpState = 1;
    } else if (farmState.waterPumpState &&
               farmState.soilMoisture >= pumpOffThreshold) {
      Pump_Off();
      farmState.waterPumpState = 0;
    }
    // minSoilMoisture～pumpOffThreshold之间保持原状态，不反复启停。
    // ==================== [2026-08-21 修改：水泵5%滞回 END] ====================
    
    // 检查各环境参数是否超出安全范围，累计报警标志
    uint8_t warning = 0;
    warning += CheckRangeFloat(farmState.soil_temperature, farmSafeRange.minSoilTemperature,
                               farmSafeRange.maxSoilTemperature, "soil_temperature_low",
                               "soil_temperature_high", &soilTemperatureAlarm);
    warning += CheckRangeFloat(farmState.temperature, farmSafeRange.minTemperature,
                               farmSafeRange.maxTemperature, "temperature_low",
                               "temperature_high", &temperatureAlarm);
    warning += CheckRangeFloat(farmState.humidity, farmSafeRange.minHumidity,
                               farmSafeRange.maxHumidity, "humidity_low",
                               "humidity_high", &humidityAlarm);
    
    // 降雨量只有上限检查（超过阈值才报警）
    const uint8_t rainGaugeHighNow = (farmState.rainGauge > farmSafeRange.maxRainGauge);
    // 原逻辑保留：持续超限时每轮发送，且发送的是maxRainGauge而非实测rainGauge。
    if (rainGaugeHighNow && !rainGaugeHighActive) {
      SendWarningInt("rain_gauge_high", farmState.rainGauge);
    } else if (!rainGaugeHighNow && rainGaugeHighActive) {
      SendRecoveredInt("rain_gauge_high", farmState.rainGauge);
    }
    rainGaugeHighActive = rainGaugeHighNow;
    warning += rainGaugeHighNow;
    
    warning += CheckRangeInt(farmState.soilMoisture, farmSafeRange.minSoilMoisture,
                             farmSafeRange.maxSoilMoisture, "soil_moisture_low",
                             "soil_moisture_high", &soilMoistureAlarm);
    warning += CheckRangeInt(farmState.lightIntensity, farmSafeRange.minLightIntensity,
                             farmSafeRange.maxLightIntensity, "light_intensity_low",
                             "light_intensity_high", &lightIntensityAlarm);
   
    // 根据报警标志控制蜂鸣器
    // ==================== [2026-08-21 修改：蜂鸣器状态边沿 BEGIN] ====================
    // 原逻辑保留：
    // if (warning > 0) { Beep_on(); }
    // else { Beep_off(); }
    // 原实现每轮warning>0都调用Beep_on()，可能反复重置软件定时器周期。
    // 新逻辑只在“无报警→有报警”时启动，在“有报警→无报警”时停止。
    if (warning > 0 && !beeperAlarmActive) {
      Beep_on();
      beeperAlarmActive = 1;
    } else if (warning == 0 && beeperAlarmActive) {
      Beep_off();
      beeperAlarmActive = 0;
    }
    // ==================== [2026-08-21 修改：蜂鸣器状态边沿 END] ====================

    //根据室内温度确认是否开启通风管道
    if (farmState.temperature > farmSafeRange.maxTemperature) {
      farmState.fanState = 1;
     motor_on();
    } else {
      farmState.fanState = 0;
      motor_off();
    }

    // 延时1秒后继续下一次数据采集
    osDelay(1000);
  }
}
