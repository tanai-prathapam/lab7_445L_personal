#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>

#define MOTOR_FIRST 1u
#define MOTOR_LAST  9u
#define MOTOR_NONE  0xFFu

extern uint8_t selectedMotor;
extern uint8_t motorRunning;

// Initialize the slave-MCU motor decoder interface with all motors off.
// JP_Motor1..JP_Motor4 must each connect center pin 2 to decoder pin 3.
void Motor_Init(void);

// Select software motor 1..9 while the decoder is inhibited.
// Returns 1 on success; invalid values leave every motor off and return 0.
int Motor_Select(uint8_t motorNumber);

// Enable the selected motor at full power.  Returns 0 if none is selected.
int Motor_Start(void);

// Inhibit the decoder immediately so every vending motor is off.
void Motor_Stop(void);

// Select, run, and stop one motor for a caller-supplied time.
// No project document defines the dispensing time, so there is no default.
int Motor_RunFor(uint8_t motorNumber, uint32_t milliseconds);

uint8_t Motor_Selected(void);
// Decoder output / board connector (M1..M12) driven for motor 1..9; 0 if invalid.
uint8_t Motor_HardwareOutput(uint8_t motorNumber);
int Motor_IsRunning(void);

#endif
