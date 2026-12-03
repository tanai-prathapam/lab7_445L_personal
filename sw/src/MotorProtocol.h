#ifndef MOTOR_PROTOCOL_H
#define MOTOR_PROTOCOL_H

#include <stdint.h>

#define MOTOR_PROTOCOL_SELECT 0xA5u
#define MOTOR_PROTOCOL_SIZE   3u
#define MOTOR_PROTOCOL_FIRST  1u
#define MOTOR_PROTOCOL_LAST   9u

// Strict nine-motor keypad mapping:
// A followed by 1/2/3, B followed by 4/5/6, or C followed by 7/8/9.
int MotorProtocol_RowFromKey(char key, uint8_t *row);
int MotorProtocol_NumberFromSelection(uint8_t row, char key,
                                      uint8_t *motorNumber);

// Build and validate a complete motor-select command for the SPI link.
int MotorProtocol_EncodeSelect(uint8_t motorNumber,
                               uint8_t packet[MOTOR_PROTOCOL_SIZE]);
int MotorProtocol_DecodeSelect(const uint8_t *packet, uint32_t length,
                               uint8_t *motorNumber);

#endif
