#ifndef MOTOR_SPI_H
#define MOTOR_SPI_H

#include <stdint.h>

typedef enum {
  MOTOR_SPI_INVALID_KEY = 0,
  MOTOR_SPI_SENT = 1,
  MOTOR_SPI_TARGET_ERROR = 2,
  MOTOR_SPI_ROW_SELECTED = 3
} MotorSPI_Result;

// UC1 controller interface. A-D selects a row; a numeric key selects a column.
void MotorSPI_ControllerInit(void);
MotorSPI_Result MotorSPI_HandleKey(char key, uint8_t *motorNumber);

// UC2 peripheral interface. Process must be called continuously from main.
void MotorSPI_TargetInit(void);
void MotorSPI_Process(void);

extern volatile uint32_t MotorSPI_RxCount;
extern volatile uint32_t MotorSPI_BadPacketCount;
extern volatile uint32_t MotorSPI_RunCount;

#endif
