#ifndef MOTOR_PROTOCOL_H
#define MOTOR_PROTOCOL_H

#include <stdint.h>

#define MOTOR_PROTOCOL_SELECT 0xA5u
#define MOTOR_PROTOCOL_SIZE   3u
#define MOTOR_PROTOCOL_FIRST  1u
#define MOTOR_PROTOCOL_LAST   12u

// A-D select one of four motor rows. Numeric keypad keys select one of
// three physical columns: 1/4/7, 2/5/8, or 3/6/9.
int MotorProtocol_RowFromKey(char key, uint8_t *row);
int MotorProtocol_ColumnFromKey(char key, uint8_t *column);
int MotorProtocol_NumberFromRowColumn(uint8_t row, uint8_t column,
                                      uint8_t *motorNumber);

// Build and validate a complete motor-select command for the SPI link.
int MotorProtocol_EncodeSelect(uint8_t motorNumber,
                               uint8_t packet[MOTOR_PROTOCOL_SIZE]);
int MotorProtocol_DecodeSelect(const uint8_t *packet, uint32_t length,
                               uint8_t *motorNumber);

#endif
