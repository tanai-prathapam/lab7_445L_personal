#ifndef MOTOR_SPI_H
#define MOTOR_SPI_H

#include <stdint.h>

typedef enum {
  MOTOR_SPI_INVALID_KEY = 0,
  MOTOR_SPI_SENT = 1,
  MOTOR_SPI_TARGET_ERROR = 2,
  MOTOR_SPI_ROW_SELECTED = 3
} MotorSPI_Result;

// UC1 controller interface. Valid pairs are A1-A3, B4-B6, and C7-C9.
void MotorSPI_ControllerInit(void);
MotorSPI_Result MotorSPI_HandleKey(char key, uint8_t *motorNumber);
void MotorSPI_ResetSelection(void);   // forget a pending row letter

// UC2 peripheral interface. Process must be called continuously from main.
void MotorSPI_TargetInit(void);
void MotorSPI_Process(void);
int MotorSPI_CommandPending(void);   // 1 = a select packet awaits Process

extern volatile uint32_t MotorSPI_RxCount;
extern volatile uint32_t MotorSPI_BadPacketCount;
extern volatile uint32_t MotorSPI_RunCount;
extern volatile uint32_t MotorSPI_ByteCount;
extern volatile uint8_t MotorSPI_LastRxByte;
extern volatile uint8_t MotorSPI_LastReply;
extern volatile uint32_t MotorSPI_StaleCount;

#endif
