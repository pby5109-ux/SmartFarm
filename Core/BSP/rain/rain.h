#ifndef SMARTFARM_RAIN_H
#define SMARTFARM_RAIN_H
#include "main.h"

void Rain_init(void);
uint16_t Rain_Get();
extern uint16_t rain_and_NTC_message[2];

#endif //SMARTFARM_RAIN_H
