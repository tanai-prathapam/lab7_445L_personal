#include "MotorProtocol.h"

static uint8_t MotorProtocol_Checksum(uint8_t command, uint8_t motorNumber){
  return (uint8_t)(command ^ motorNumber ^ 0xFFu);
}

int MotorProtocol_RowFromKey(char key, uint8_t *row){
  if(row == 0) return 0;
  if((key >= 'a') && (key <= 'd')) key = (char)(key - ('a' - 'A'));
  if((key < 'A') || (key > 'D')) return 0;
  *row = (uint8_t)(key - 'A');
  return 1;
}

int MotorProtocol_ColumnFromKey(char key, uint8_t *column){
  if(column == 0) return 0;
  if((key < '1') || (key > '9')) return 0;
  *column = (uint8_t)((key - '1') % 3);
  return 1;
}

int MotorProtocol_NumberFromRowColumn(uint8_t row, uint8_t column,
                                      uint8_t *motorNumber){
  if(motorNumber == 0) return 0;
  if((row >= 4u) || (column >= 3u)) return 0;
  *motorNumber = (uint8_t)((row * 3u) + column + 1u);
  return 1;
}

int MotorProtocol_EncodeSelect(uint8_t motorNumber,
                               uint8_t packet[MOTOR_PROTOCOL_SIZE]){
  if(packet == 0) return 0;
  if((motorNumber < MOTOR_PROTOCOL_FIRST) ||
     (motorNumber > MOTOR_PROTOCOL_LAST)) return 0;

  packet[0] = MOTOR_PROTOCOL_SELECT;
  packet[1] = motorNumber;
  packet[2] = MotorProtocol_Checksum(packet[0], packet[1]);
  return 1;
}

int MotorProtocol_DecodeSelect(const uint8_t *packet, uint32_t length,
                               uint8_t *motorNumber){
  if((packet == 0) || (motorNumber == 0)) return 0;
  if(length != MOTOR_PROTOCOL_SIZE) return 0;
  if(packet[0] != MOTOR_PROTOCOL_SELECT) return 0;
  if((packet[1] < MOTOR_PROTOCOL_FIRST) ||
     (packet[1] > MOTOR_PROTOCOL_LAST)) return 0;
  if(packet[2] != MotorProtocol_Checksum(packet[0], packet[1])) return 0;

  *motorNumber = packet[1];
  return 1;
}
