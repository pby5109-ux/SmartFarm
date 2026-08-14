#include "farmState.h"

// 全局变量定义
FarmState farmState;        // 当前农场环境状态，由SensorTask定期更新
FarmSafeRange farmSafeRange; // 环境安全范围阈值，用户可通过界面修改

// 初始化环境安全范围阈值
void EnvSafeRange_Init() {
  // 温度范围：15-30摄氏度
  farmSafeRange.minTemperature = 15;
  farmSafeRange.maxTemperature = 30;
  
  // 湿度范围：20-70%
  farmSafeRange.minHumidity = 20;
  farmSafeRange.maxHumidity = 70;
  
  // 土壤湿度范围：20-80%
  farmSafeRange.minSoilMoisture = 20;
  farmSafeRange.maxSoilMoisture = 80;
  
  // 光照强度范围：30-800勒克斯
  farmSafeRange.minLightIntensity = 30;
  farmSafeRange.maxLightIntensity = 800;
  
  // 最大降雨量阈值：80%
  farmSafeRange.maxRainGauge = 80;

  // 土壤温度范围：10到45摄氏度（低温下限避免常温土壤持续误报警）
  farmSafeRange.minSoilTemperature = 10;
  farmSafeRange.maxSoilTemperature = 45;
}
