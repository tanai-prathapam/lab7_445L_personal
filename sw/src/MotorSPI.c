#include <ti/devices/msp/msp.h>
#include <ti/driverlib/dl_gpio.h>
#include <ti/driverlib/dl_spi.h>
#include "MotorSPI.h"
#include "MotorProtocol.h"
#include "Motor.h"
#include "../inc/Clock.h"
#include "../inc/LaunchPad.h"

#define MOTOR_SPI_TIMEOUT       800000u
// Cycle counts below were tuned when the PCB clock ran ~2.5x slow (40 MHz
// crystal init on a 16 MHz crystal); scaled x2.5 to keep the same real timing.
#define MOTOR_SPI_REPLY_DELAY   200000u
// UC2 replies only after its motor run, so the poll window must
// exceed that (each try is ~MOTOR_SPI_REPLY_DELAY cycles plus a transfer).
#define MOTOR_SPI_QUERY_TRIES     1200u   // ~3 s window (UC2 redraws its LCD, then runs)
#define MOTOR_SPI_DRAIN_MAX          8u   // > SPI TX FIFO depth
// Dispense run time. The old "300" ran ~750 ms real time at the slow clock.
#define MOTOR_SPI_RUN_MS           750u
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
volatile uint32_t MotorSPI_ByteCount;
volatile uint8_t MotorSPI_LastRxByte;
volatile uint8_t MotorSPI_LastReply; // UC1: last reply byte seen from UC2
volatile uint32_t MotorSPI_StaleCount; // UC1: late replies drained/skipped

static const DL_SPI_ClockConfig motorSPIClockConfig = {
  .clockSel = DL_SPI_CLOCK_BUSCLK,
  .divideRatio = DL_SPI_CLOCK_DIVIDE_RATIO_1
};

static void MotorSPI_PowerInit(void){
  DL_SPI_reset(SPI0);
  DL_SPI_enablePower(SPI0);
  Clock_Delay(32u);
}

// UC1 bit-bangs SPI mode 0 (CPOL=0, CPHA=0, MSB first) on GPIO.
// The PCB crosses the data nets relative to what SPI0 supports:
//   uC1 PA14 (SPI0_PICO pin) <-> uC2 PA4  (SPI0_POCI-only pin)
//   uC1 PA10 (SPI0_POCI pin) <-> uC2 PA9  (SPI0_PICO-only pin)
// so UC1 drives MOSI on PA10 and samples MISO on PA14 as plain GPIO, while
// UC2 uses SPI0 hardware on PA2 (CS), PA11 (SCLK), PA9 (PICO), PA4 (POCI).
#define MOTOR_CS_PIN    (1u << 2)
#define MOTOR_SCK_PIN   (1u << 12)
#define MOTOR_MOSI_PIN  (1u << 10)
#define MOTOR_MISO_PIN  (1u << 14)
#define MOTOR_SPI_HALF_BIT_DELAY 100u

void MotorSPI_ControllerInit(void){
  IOMUX->SECCFG.PINCM[PA2INDEX]  = (uint32_t) 0x00000081; // CS output
  IOMUX->SECCFG.PINCM[PA12INDEX] = (uint32_t) 0x00000081; // SCK output
  IOMUX->SECCFG.PINCM[PA10INDEX] = (uint32_t) 0x00000081; // MOSI output
  IOMUX->SECCFG.PINCM[PA14INDEX] = (uint32_t) 0x00060081; // MISO in, pull-down

  GPIOA->DOUTSET31_0 = MOTOR_CS_PIN;                      // CS idle high
  GPIOA->DOUTCLR31_0 = MOTOR_SCK_PIN | MOTOR_MOSI_PIN;    // SCK idle low
  GPIOA->DOESET31_0  = MOTOR_CS_PIN | MOTOR_SCK_PIN | MOTOR_MOSI_PIN;
  selectedRow = 0xFFu;
}

static uint8_t MotorSPI_ExchangeByte(uint8_t out){
  uint8_t in = 0u;
  int bit;

  for(bit = 7; bit >= 0; bit--){
    if(out & (1u << bit)) GPIOA->DOUTSET31_0 = MOTOR_MOSI_PIN;
    else                  GPIOA->DOUTCLR31_0 = MOTOR_MOSI_PIN;
    Clock_Delay(MOTOR_SPI_HALF_BIT_DELAY);
    GPIOA->DOUTSET31_0 = MOTOR_SCK_PIN;                   // target samples
    Clock_Delay(MOTOR_SPI_HALF_BIT_DELAY);
    in = (uint8_t)((in << 1) | ((GPIOA->DIN31_0 & MOTOR_MISO_PIN) ? 1u : 0u));
    GPIOA->DOUTCLR31_0 = MOTOR_SCK_PIN;
  }
  return in;
}

static int MotorSPI_Transfer(const uint8_t *tx, uint8_t *rx,
                             uint32_t length){
  uint32_t index;

  GPIOA->DOUTCLR31_0 = MOTOR_CS_PIN;
  Clock_Delay(MOTOR_SPI_HALF_BIT_DELAY);
  for(index = 0u; index < length; index++){
    rx[index] = MotorSPI_ExchangeByte(tx[index]);
  }
  Clock_Delay(MOTOR_SPI_HALF_BIT_DELAY);
  GPIOA->DOUTSET31_0 = MOTOR_CS_PIN;
  return 1;
}

static int MotorSPI_SendSelect(const uint8_t *packet, uint8_t motorNumber){
  uint8_t ignored[MOTOR_PROTOCOL_SIZE];
  uint8_t query = MOTOR_SPI_QUERY;
  uint8_t reply = 0u;
  uint32_t attempt;

  // Drain stale replies first. If an earlier reply arrived after UC1 gave
  // up, it is still sitting in UC2's SPI TX FIFO and would otherwise be read
  // as the answer to THIS command (every later command then reads the
  // previous one's motor number: "error rx=7", "rx=8", ...).
  for(attempt = 0u; attempt < MOTOR_SPI_DRAIN_MAX; attempt++){
    if(!MotorSPI_Transfer(&query, &reply, 1u)) return 0;
    if(reply == 0u) break;             // FIFO empty: in sync
    MotorSPI_StaleCount++;
  }

  if(!MotorSPI_Transfer(packet, ignored, MOTOR_PROTOCOL_SIZE)) return 0;

  // UC2 only answers from its main loop, which also redraws its LCD, so the
  // latency is not bounded by a fixed delay. Poll: an unanswered query reads
  // back 0x00 (empty TX FIFO / idle line); UC2's real reply is the motor
  // number, or 0xFF on error. Any other value is a late reply to an older
  // command (e.g. UC2 was still busy when this one arrived): skip it.
  reply = 0u;
  for(attempt = 0u; attempt < MOTOR_SPI_QUERY_TRIES; attempt++){
    Clock_Delay(MOTOR_SPI_REPLY_DELAY);
    if(!MotorSPI_Transfer(&query, &reply, 1u)) return 0;
    if((reply == motorNumber) || (reply == MOTOR_SPI_REPLY_ERROR)) break;
    if(reply != 0u){
      MotorSPI_StaleCount++;
      MotorSPI_LastReply = reply;      // visible if we end up timing out
      reply = 0u;
    }
  }
  if(reply != 0u) MotorSPI_LastReply = reply;
  return reply == motorNumber;
}

void MotorSPI_ResetSelection(void){
  selectedRow = 0xFFu;
}

MotorSPI_Result MotorSPI_HandleKey(char key, uint8_t *motorNumber){
  uint8_t packet[MOTOR_PROTOCOL_SIZE];
  uint8_t row;

  if(MotorProtocol_RowFromKey(key, &row)){
    selectedRow = row;
    return MOTOR_SPI_ROW_SELECTED;
  }
  if(!MotorProtocol_NumberFromSelection(selectedRow, key, motorNumber)){
    return MOTOR_SPI_INVALID_KEY;
  }
  if(!MotorProtocol_EncodeSelect(*motorNumber, packet)){
    return MOTOR_SPI_INVALID_KEY;
  }
  selectedRow = 0xFFu;   // a selection is consumed whether or not UC2 confirms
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

  // UC2 PCB routing: PA2=CS0, PA11=SCLK, PA9=PICO (input), PA4=POCI (output).
  // PA4 only supports POCI and PA9 only supports PICO on this device.
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM7,
                                       IOMUX_PINCM7_PF_SPI0_CS0);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM22,
                                       IOMUX_PINCM22_PF_SPI0_SCLK);
  DL_GPIO_initPeripheralInputFunction(IOMUX_PINCM20,
                                       IOMUX_PINCM20_PF_SPI0_PICO);
  DL_GPIO_initPeripheralOutputFunction(IOMUX_PINCM9,
                                        IOMUX_PINCM9_PF_SPI0_POCI);

  DL_SPI_setClockConfig(SPI0, &motorSPIClockConfig);
  DL_SPI_init(SPI0, &config);
  // Reset the peripheral's serial framing whenever CS returns inactive.
  // TI's peripheral-mode examples require this to keep transactions aligned.
  DL_SPI_enablePeripheralAlignDataOnChipSelect(SPI0);
  DL_SPI_setFIFOThreshold(SPI0, DL_SPI_RX_FIFO_LEVEL_ONE_FRAME,
                          DL_SPI_TX_FIFO_LEVEL_EMPTY);

  rxLength = 0u;
  commandReady = 0u;
  MotorSPI_RxCount = 0u;
  MotorSPI_BadPacketCount = 0u;
  MotorSPI_RunCount = 0u;
  MotorSPI_ByteCount = 0u;
  MotorSPI_LastRxByte = 0u;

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
        MotorSPI_LastRxByte = data;
        MotorSPI_ByteCount++;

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

int MotorSPI_CommandPending(void){
  return commandReady != 0u;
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
    if(Motor_Select(motorNumber) && Motor_RunFor(motorNumber, MOTOR_SPI_RUN_MS)){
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
