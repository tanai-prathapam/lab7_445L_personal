#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>

#define MOTOR_FIRST 1u
#define MOTOR_LAST  12u
#define MOTOR_NONE  0xFFu

extern uint8_t selectedMotor;
extern uint8_t motorRunning;

// Initialize the slave-MCU motor decoder interface with all motors off.
// JP_Motor1..JP_Motor4 must each connect center pin 2 to decoder pin 3.
void Motor_Init(void);

// Convert a key from the first three keypad columns to motor number 0..11.
// Row 1: 1,2,3 -> 0,1,2; row 2: 4,5,6 -> 3,4,5;
// row 3: 7,8,9 -> 6,7,8; row 4: *,0,# -> 9,10,11.
// A-D are not motor-selection keys. Returns 1 for a valid motor key.
int Motor_NumberFromKey(char key, uint8_t *motorNumber);

// Select software motor 0..11 while the decoder is inhibited.
// The PCB wires these motors to decoder S1..S12, so the driver translates
// motor number N to decoder address N+1.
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
int Motor_IsRunning(void);

#endif
