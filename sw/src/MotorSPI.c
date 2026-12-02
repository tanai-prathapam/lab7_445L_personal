#include <ti/devices/msp/msp.h>
#include <ti/driverlib/dl_gpio.h>
#include <ti/driverlib/dl_spi.h>
#include "MotorSPI.h"
#include "MotorProtocol.h"
#include "Motor.h"
#include "../inc/Clock.h"

#define MOTOR_SPI_TIMEOUT       800000u
#define MOTOR_SPI_REPLY_DELAY    80000u
#define MOTOR_SPI_QUERY           0x5Au
#define MOTOR_SPI_REPLY_ERROR     0xFFu

static volatile uint8_t rxPacket[MOTOR_PROTOCOL_SIZE];
static volatile uint8_t commandPacket[MOTOR_PROTOCOL_SIZE];
static volatile uint32_t rxLength;
static volatile uint8_t commandReady;
static uint8_t selectedRow = 0xFFu;

volatile uint32_t MotorSPI_RxCount;
volatile uint32_t MotorSPI_BadPacketCount;
volatile uint32_t MotorSPI_RunCount;

static const DL_SPI_ClockConfig motorSPIClockConfig = {
  .clockSel = DL_SPI_CLOCK_BUSCLK,
  .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1
};

static void MotorSPI_PowerInit(void){
  DL_SPI_reset(SPI0);
  DL_SPI_enablePower(SPI0);
  Clock_Delay(32u);
}

void MotorSPI_ControllerInit(void){
  static const DL_SPI_Config config = {
    .mode = DL_SPI_MODE_CONTROLLER,
    .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0,
    .parity = DL_SPI_PARITY_NONE,
    .dataSize = DL_SPI_DATA_SIZE_8,
    .bitOrder = DL_SPI_BIT_ORDER_MSB_FIRST,
    .chipSelectPin = DL_SPI_CHIP_SELECT_0
  };

  MotorSPI_PowerInit();

  // UC1 PCB routing: PA2=CS0, PA12=SCLK, PA14=PICO, PA10=POCI.
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM7,
                                        IOMUX_PINCM7_PF_SPI0_CS0);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM34,
                                        IOMUX_PINCM34_PF_SPI0_SCLK);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM36,
                                        IOMUX_PINCM36_PF_SPI0_PICO);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM21,
                                       IOMUX_PINCM21_PF_SPI0_POCI);

  DL_SPI_setClockConfig(SPI0, &motorSPIClockConfig);
  DL_SPI_init(SPI0, &config);
  // BUSCLK is 40 MHz: 40 MHz / (2 * (19 + 1)) = 1 MHz SPI clock.
  DL_SPI_setBitRateSerialClockDivider(SPI0, 19u);
  DL_SPI_setFIFOThreshold(SPI0, DL_SPI_RX_FIFO_LEVEL_ONE_FRAME,
                          DL_SPI_TX_FIFO_LEVEL_EMPTY);
  DL_SPI_enable(SPI0);
  selectedRow = 0xFFu;
}

static int MotorSPI_Transfer(const uint8_t *tx, uint8_t *rx,
                             uint32_t length){
  uint32_t timeout = MOTOR_SPI_TIMEOUT;
  uint32_t index;

  while(DL_SPI_isBusy(SPI0) && timeout) timeout--;
  if(timeout == 0u) return 0;

  while(!DL_SPI_isRXFIFOEmpty(SPI0)){
    (void)DL_SPI_receiveData8(SPI0);
  }
  if(DL_SPI_fillTXFIFO8(SPI0, tx, length) != length) return 0;

  timeout = MOTOR_SPI_TIMEOUT;
  while(DL_SPI_isBusy(SPI0) && timeout) timeout--;
  if(timeout == 0u) return 0;

  for(index = 0u; index < length; index++){
    timeout = MOTOR_SPI_TIMEOUT;
    while(DL_SPI_isRXFIFOEmpty(SPI0) && timeout) timeout--;
    if(timeout == 0u) return 0;
    rx[index] = DL_SPI_receiveData8(SPI0);
  }
  return 1;
}

static int MotorSPI_SendSelect(const uint8_t *packet, uint8_t motorNumber){
  uint8_t ignored[MOTOR_PROTOCOL_SIZE];
  uint8_t query = MOTOR_SPI_QUERY;
  uint8_t reply;

  if(!MotorSPI_Transfer(packet, ignored, MOTOR_PROTOCOL_SIZE)) return 0;

  // Give UC2 time to validate the command, drive the motor GPIOs, and queue
  // its result. The query then clocks that result back to UC1.
  Clock_Delay(MOTOR_SPI_REPLY_DELAY);
  if(!MotorSPI_Transfer(&query, &reply, 1u)) return 0;
  return reply == motorNumber;
}

MotorSPI_Result MotorSPI_HandleKey(char key, uint8_t *motorNumber){
  uint8_t packet[MOTOR_PROTOCOL_SIZE];
  uint8_t row;
  uint8_t column;

  if(MotorProtocol_RowFromKey(key, &row)){
    selectedRow = row;
    return MOTOR_SPI_ROW_SELECTED;
  }
  if(!MotorProtocol_ColumnFromKey(key, &column)) return MOTOR_SPI_INVALID_KEY;
  if(selectedRow >= 4u) return MOTOR_SPI_INVALID_KEY;
  if(!MotorProtocol_NumberFromRowColumn(selectedRow, column, motorNumber)){
    return MOTOR_SPI_INVALID_KEY;
  }
  if(!MotorProtocol_EncodeSelect(*motorNumber, packet)){
    return MOTOR_SPI_INVALID_KEY;
  }
  if(!MotorSPI_SendSelect(packet, *motorNumber)) return MOTOR_SPI_TARGET_ERROR;
  return MOTOR_SPI_SENT;
}

void MotorSPI_TargetInit(void){
  static const DL_SPI_Config config = {
    .mode = DL_SPI_MODE_PERIPHERAL,
    .frameFormat = DL_SPI_FRAME_FORMAT_MOTO4_POL0_PHA0,
    .parity = DL_SPI_PARITY_NONE,
    .dataSize = DL_SPI_DATA_SIZE_8,
    .bitOrder = DL_SPI_BIT_ORDER_MSB_FIRST,
    .chipSelectPin = DL_SPI_CHIP_SELECT_0
  };

  MotorSPI_PowerInit();

  // UC2 PCB routing: PA2=CS0, PA11=SCLK, PA4=POCI, PA9=PICO.
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM7,
                                       IOMUX_PINCM7_PF_SPI0_CS0);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22,
                                       IOMUX_PINCM22_PF_SPI0_SCLK);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM9,
                                       IOMUX_PINCM9_PF_SPI0_POCI);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM20,
                                        IOMUX_PINCM20_PF_SPI0_PICO);

  DL_SPI_setClockConfig(SPI0, &motorSPIClockConfig);
  DL_SPI_init(SPI0, &config);
  DL_SPI_setFIFOThreshold(SPI0, DL_SPI_RX_FIFO_LEVEL_ONE_FRAME,
                          DL_SPI_TX_FIFO_LEVEL_EMPTY);

  rxLength = 0u;
  commandReady = 0u;
  MotorSPI_RxCount = 0u;
  MotorSPI_BadPacketCount = 0u;
  MotorSPI_RunCount = 0u;

  DL_SPI_enableInterrupt(SPI0, DL_SPI_INTERRUPT_RX |
                                DL_SPI_INTERRUPT_RX_OVERFLOW);
  DL_SPI_enable(SPI0);
  NVIC_ClearPendingIRQ(SPI0_INT_IRQn);
  NVIC_EnableIRQ(SPI0_INT_IRQn);
}

void SPI0_IRQHandler(void){
  uint8_t data;

  switch(DL_SPI_getPendingInterrupt(SPI0)){
    case DL_SPI_IIDX_RX:
      while(!DL_SPI_isRXFIFOEmpty(SPI0)){
        data = DL_SPI_receiveData8(SPI0);

        // The one-byte query only clocks UC2's queued result back to UC1.
        if((rxLength == 0u) && (data == MOTOR_SPI_QUERY)) continue;

        // Re-synchronize at the start opcode if a partial/corrupt transfer
        // was received.
        if((rxLength == 0u) && (data != MOTOR_PROTOCOL_SELECT)){
          MotorSPI_BadPacketCount++;
          continue;
        }

        rxPacket[rxLength++] = data;
        if(rxLength == MOTOR_PROTOCOL_SIZE){
          MotorSPI_RxCount++;
          if(!commandReady){
            commandPacket[0] = rxPacket[0];
            commandPacket[1] = rxPacket[1];
            commandPacket[2] = rxPacket[2];
            commandReady = 1u;
          }else{
            MotorSPI_BadPacketCount++;
          }
          rxLength = 0u;
        }
      }
      break;

    case DL_SPI_IIDX_RX_OVERFLOW:
      while(!DL_SPI_isRXFIFOEmpty(SPI0)){
        (void)DL_SPI_receiveData8(SPI0);
      }
      rxLength = 0u;
      MotorSPI_BadPacketCount++;
      break;

    default:
      break;
  }
}

static void MotorSPI_QueueReply(uint8_t reply){
  uint32_t timeout = MOTOR_SPI_TIMEOUT;

  while(DL_SPI_isTXFIFOFull(SPI0) && timeout) timeout--;
  if(timeout){
    DL_SPI_transmitData8(SPI0, reply);
  }else{
    MotorSPI_BadPacketCount++;
  }
}

void MotorSPI_Process(void){
  uint8_t packet[MOTOR_PROTOCOL_SIZE];
  uint8_t motorNumber;
  uint8_t reply = MOTOR_SPI_REPLY_ERROR;
  uint32_t saved;

  if(!commandReady) return;

  saved = __get_PRIMASK();
  __disable_irq();
  packet[0] = commandPacket[0];
  packet[1] = commandPacket[1];
  packet[2] = commandPacket[2];
  commandReady = 0u;
  __set_PRIMASK(saved);

  if(MotorProtocol_DecodeSelect(packet, MOTOR_PROTOCOL_SIZE, &motorNumber)){
    // Motor_Select inhibits the old output before changing decoder address.
    if(Motor_Select(motorNumber) && Motor_Start()){
      MotorSPI_RunCount++;
      reply = motorNumber;
    }else{
      Motor_Stop();
      MotorSPI_BadPacketCount++;
    }
  }else{
    MotorSPI_BadPacketCount++;
  }

  MotorSPI_QueueReply(reply);
}
