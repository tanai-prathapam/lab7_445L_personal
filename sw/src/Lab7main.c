/* Lab7main.c
 * This is a C language project that implements ECE445L Lab5.
 * Jonathan Valvano
 * June 29, 2026
 */
// Possible hardware interface
// 2-bit input, positive logic switches, positive logic software
//   bit1 PA28 Voice switch 
//   bit0 PA27 Play switch 


#include <ti/devices/msp/msp.h>
#include "../inc/LaunchPad.h"
#include "../inc/Clock.h"
#include "../inc/ST7735_SDC.h"
#include "Lab7.h"
#include "Switch.h"
#include "Mister.h"
#include "../inc/UART.h"
#include "Keypad.h"
#include "BarcodeReader.h"
#include "../inc/Timer.h"
#include "Dump.h"
#include "Motor.h"
#include "MotorSPI.h"
#include "MotorProtocol.h"
#include "SlaveSdFiles.h"
#include "IdStore.h"
#include <string.h>

volatile uint32_t JitterReady = 0;

void (*PeriodicTask)(void);   // user function to be called periodically

#if (DEBUG_MODE == 4) || (DEBUG_MODE == 5) || (DEBUG_MODE == 6)
// UC1 ESP8266 pins (PCB netlist): PA25 = ESP RST, PA21 = ESP RXD (UART2 TX),
// PA22 = ESP TXD (UART2 RX), PA16 = ESP GPIO2.
// The ESP8266 is not connected right now, so hold it in reset (CH_PD is
// pulled up on the PCB) and park its other pins as pulled-down inputs.
// Call AFTER ST7735_InitR(): the LCD driver claims PA16 as SPI1 POCI.
#define ESP_RST_PIN (1u << 25)
static void Esp_Disable(void){
  IOMUX->SECCFG.PINCM[PA25INDEX] = (uint32_t) 0x00000081; // GPIO output
  GPIOA->DOUTCLR31_0 = ESP_RST_PIN;                       // RST low = in reset
  GPIOA->DOESET31_0  = ESP_RST_PIN;
  GPIOA->DOECLR31_0  = (1u << 21) | (1u << 22) | (1u << 16);
  IOMUX->SECCFG.PINCM[PA21INDEX] = (uint32_t) 0x00050081; // input, pull-down
  IOMUX->SECCFG.PINCM[PA22INDEX] = (uint32_t) 0x00050081; // input, pull-down
  IOMUX->SECCFG.PINCM[PA16INDEX] = (uint32_t) 0x00050081; // input, pull-down
}
#endif

void SysTick_InitArm(uint32_t period, uint32_t priority){
  SysTick->CTRL = 0x00;      // disable SysTick during setup
  SysTick->LOAD = period-1;  // reload value
  SCB->SHP[1] = (SCB->SHP[1]&(~0xC0000000))|(priority<<30); // priority 2
  SysTick->VAL = 0;          // any write to VAL clears COUNT and sets VAL equal to LOAD
  SysTick->CTRL = 0x07;      // enable SysTick with 80 MHz bus clock and interrupts
}

#if DEBUG_MODE == 0
// Master MSPM0
int main(void){
  uint32_t n=0;
  __disable_irq(); 
  LaunchPad_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)

  ST7735_InitR(INITR_REDTAB); //INITR_REDTAB for AdaFruit, INITR_BLACKTAB for SPI HiLetgo ST7735R
  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0, 0);  
  ST7735_OutString("ECE445L main0\n");
  ST7735_OutString("Ramp output to DAC\n");
  TIMG0->COUNTERREGS.CTRCTL &= ~0x01; // disarm if not using SDC
  TLV5616_Init(0);
  while(1){
    TLV5616_OutNonBlocking(n);
    n = (n+1)&0x0FFF; // 0 to 4095
    Clock_Delay(43);
  }
}
#elif DEBUG_MODE == 1
extern volatile uint32_t SlaveSdDiskResult;
extern volatile uint8_t SlaveSdLastCommand;
extern volatile uint8_t SlaveSdLastR1;
extern volatile uint32_t SlaveSdOcr;
int main(void){ 
  // Slave MSPM0
  __disable_irq(); 
  // TIMG0 647 load value with prescale of 27
  // store arrays of uint16 create two macros one get 10 left bits and 6 for the right
  // struct with arrays 16 bit for the note and 16 bit for the delay
  // struct time ; tone

  LaunchPad_Init();
  Motor_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  // TIMG0->COUNTERREGS.CTRCTL &= ~0x01; // disarm G0 if not using SDC
  ST7735_InitR(INITR_BLACKTAB); //INITR_REDTAB for AdaFruit, INITR_BLACKTAB for SPI HiLetgo ST7735R

  ST7735_SetRotation(2);
  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetTextColor(ST7735_WHITE);

  ST7735_SetCursor(0, 0);
  ST7735_OutString("TFT OK");
  ST7735_SetCursor(0, 1);
  ST7735_OutString("Testing SD...");

  const char message[] = "Hello from the slave";
  char buffer[64] = {0};
  UINT bytesWritten = 0;
  UINT bytesRead = 0;

  char *stage = "Mount";
  volatile FRESULT result = SlaveSd_Mount();

  if (result == FR_OK) {
    stage = "Write";
    result = SD_Write("DEMO.TXT", message, sizeof(message) - 1, &bytesWritten);
  }

  if (result == FR_OK) {
    stage = "Read";
    result = SD_Read("DEMO.TXT", buffer, sizeof(buffer) - 1, &bytesRead);
  }

  ST7735_SetCursor(0, 3);
  if (result == FR_OK) {
      buffer[bytesRead] = '\0';
      ST7735_OutString("SD readback OK");
      ST7735_SetCursor(0, 4);
      ST7735_OutString(buffer);
  } else {
      ST7735_OutString(stage);
      ST7735_OutString(" error ");
      ST7735_OutUDec((uint32_t)result);
  }

  while (1) {
      __NOP();
  }

}

// -------------------      SysTick_Handler    -------------------------------
// Interrupt service routine
// Executed every 12.5ns*(period)
#elif DEBUG_MODE == 2
void SysTick_Handler(void){
}


// MISTER TESTER
int main(void){
  __disable_irq(); 
  LaunchPad_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  Mister_Init();
  __enable_irq();

  while(1){
    Mister_On();
    Mister_Off();
  }
}
#elif DEBUG_MODE == 3
// UC2: SPI motor target with local communication diagnostics.
// ST7735_InitR() initializes SPI1 and also arms Timer G0. UC2 does not use
// the timer task, but it must acknowledge the interrupt so execution can
// return to the SPI target main loop.
void TIMG0_IRQHandler(void){
  (void)TIMG0->CPU_INT.IIDX;
}

int main(void){
  uint32_t lastRx = 0xFFFFFFFFu;
  uint32_t lastRun = 0xFFFFFFFFu;
  uint32_t lastBad = 0xFFFFFFFFu;
  uint32_t lastBytes = 0xFFFFFFFFu;
  uint8_t lastMotor = 0u;
  uint8_t lastByte = 0xFFu;
  uint8_t motor;

  __disable_irq(); 
  LaunchPad_Init();
  // LaunchPad_Init drives PA0 low, but on UC2 PA0 is the MC14514 INH line:
  // low = decoder enabled with floating address pins, so a motor would run
  // through the whole LCD init and can brown out the board into a reset loop.
  // Inhibit the decoder immediately.
  Motor_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  // UC2's LCD is on SPI1; motor communication is on SPI0.
  ST7735_InitR(INITR_BLACKTAB);
  MotorSPI_TargetInit();
  __enable_irq();

  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0,0); ST7735_OutString("UC2 SPI target");
  ST7735_SetCursor(0,2); ST7735_OutString("RX:   0");
  ST7735_SetCursor(0,3); ST7735_OutString("RUN:  0");
  ST7735_SetCursor(0,4); ST7735_OutString("BAD:  0");
  ST7735_SetCursor(0,5); ST7735_OutString("Bytes:0");
  ST7735_SetCursor(0,6); ST7735_OutString("Last: 00");
  ST7735_SetCursor(0,8); ST7735_OutString("Motor: none");

  while(1){
    MotorSPI_Process();

    if(lastRx != MotorSPI_RxCount){
      lastRx = MotorSPI_RxCount;
      ST7735_SetCursor(5,2); ST7735_OutUDec(lastRx);
    }
    if(lastRun != MotorSPI_RunCount){
      lastRun = MotorSPI_RunCount;
      ST7735_SetCursor(5,3); ST7735_OutUDec(lastRun);
    }
    if(lastBad != MotorSPI_BadPacketCount){
      lastBad = MotorSPI_BadPacketCount;
      ST7735_SetCursor(5,4); ST7735_OutUDec(lastBad);
    }
    if(lastBytes != MotorSPI_ByteCount){
      lastBytes = MotorSPI_ByteCount;
      ST7735_SetCursor(6,5); ST7735_OutUDec(lastBytes);
    }
    if(lastByte != MotorSPI_LastRxByte){
      lastByte = MotorSPI_LastRxByte;
      ST7735_SetCursor(6,6); ST7735_OutUHex2(lastByte, ST7735_YELLOW);
    }
    motor = Motor_Selected();
    if((motor != MOTOR_NONE) && (motor != lastMotor)){
      lastMotor = motor;
      ST7735_SetCursor(7,8); ST7735_OutUDec(motor);
      ST7735_OutString("   ");
    }
  }
}
#elif DEBUG_MODE == 4
// Barcode/RFID Test
int main(void){
  char barcode[BARCODE_MAX_LENGTH+1];
  __disable_irq(); 
  LaunchPad_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  if(!BarcodeReader_Init(40000000U,115200)){
        __enable_irq();
        ST7735_InitR(INITR_GREENTAB);
        ST7735_SetCursor(0,0);
        ST7735_OutString("Barcode UART cfg failed");
        while(1){__WFI();}
    }
  __enable_irq();
  ST7735_InitR(INITR_GREENTAB);
  Esp_Disable();
  ST7735_SetCursor(0,0);
  ST7735_OutString("Barcode test: waiting");

  while(1){
    BarcodeResult result=BarcodeReader_Read(barcode,sizeof(barcode));
    if(result==BARCODE_READY){
        ST7735_SetCursor(0,2);
        ST7735_OutString("Scanned: ");
        ST7735_OutString(barcode);
    }else if(result!=BARCODE_NONE){
        UART_OutString("Rejected scan; check settings, length, or UART overrun.\r\n");
    }

    uint32_t saved=__get_PRIMASK();
    __disable_irq();
    if(!BarcodeReader_HasPendingInput()){
        __DSB();
        __WFI();
    }
    __set_PRIMASK(saved);
  }
}
#elif DEBUG_MODE == 5

void TIMG0_IRQHandler(void){// runs every 1ms
  if((TIMG0->CPU_INT.IIDX) == 1){ // this will acknowledge
    static uint16_t counter = 0;
    counter = (counter + 1) % 1000;
    if(counter % 100 == 0) {
        MatrixKeypad_Task();
      }
  }
}

int main(void) {
  char c;
  uint8_t motorNumber;
  MotorSPI_Result sendResult;
  uint16_t map, lastMap = 0xFFFF;
  uint32_t count = 0;
  uint32_t line = 4;
  int32_t row, col;

  __disable_irq();
  LaunchPad_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  ST7735_InitR(INITR_GREENTAB);
  ST7735_SetRotation(2);        // Rotate 180° from orientation 0
  Keypad_Init();
  MotorSPI_ControllerInit();
  Esp_Disable();

  TimerG0_IntArm(1000, 40, 2);
  __enable_irq();

  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0,0); ST7735_OutString("Mode 5: ISR + FIFO");

  while(1) {

    map = Debug_IsrBitmap;

    if(map != lastMap) {
      lastMap = map;
      ST7735_SetCursor(0,2);
      ST7735_OutUHex2((map >> 8) & 0xFF, ST7735_YELLOW);
      ST7735_OutUHex2(map & 0xFF, ST7735_YELLOW);
    }

    for(row = 0; row < 4; row++) {
      ST7735_SetCursor(2,4+row);
      for(col = 0; col < 4; col++) {
        if(map & (1u << ((4*row) + col))) {
          ST7735_OutChar(MatrixKeypad_KeyAt(row, col));
        } else {
          ST7735_OutChar('.');
        }
        ST7735_OutChar(' ');
      }
    }

    // ISR's view
    ST7735_SetCursor(0,10); ST7735_OutString("ISR map:");
    ST7735_SetCursor(9,10); ST7735_OutUHex2(Debug_IsrBitmap, ST7735_YELLOW);

    ST7735_SetCursor(0,11); ST7735_OutString("ISR key:");
    ST7735_SetCursor(9,11); ST7735_OutChar(Debug_IsrKey ? Debug_IsrKey : '-');
    ST7735_OutChar(' ');
    ST7735_OutUDec(Debug_IsrKeysDown);

    ST7735_SetCursor(0,8); ST7735_OutString("Ticks:");
    ST7735_SetCursor(9,8); ST7735_OutUDec(Debug_IsrCount);

    if(MatrixKeypad_Get(&c)) {
      count++;
      ST7735_SetCursor(9,10); ST7735_OutUDec(count);
      ST7735_SetCursor(9,11); ST7735_OutChar(c);

      // Strict pairs: A1-A3, B4-B6, and C7-C9.
      sendResult = MotorSPI_HandleKey(c, &motorNumber);
      ST7735_SetCursor(0,12); ST7735_OutString("                     ");
      ST7735_SetCursor(0,12);
      if(sendResult == MOTOR_SPI_SENT){
        ST7735_OutString("Motor accepted: ");
        ST7735_OutUDec(motorNumber);
      }else if(sendResult == MOTOR_SPI_ROW_SELECTED){
        ST7735_OutString("Selected row: ");
        ST7735_OutChar(c);
      }else if(sendResult == MOTOR_SPI_INVALID_KEY){
        ST7735_OutString("Select row/column");
      }else{
        ST7735_OutString("SPI err, rx=");
        ST7735_OutUHex2(MotorSPI_LastReply, ST7735_YELLOW);
      }
    }
  }
}


#elif DEBUG_MODE == 6
//------------------------------------------------------------------------------------------------------------
//------------------------------------------------------------------------------------------------------------
//---------------------------------------------------MAIN---UC1---MACHINE-------------------------------------
//------------------------------------------------------------------------------------------------------------
//------------------------------------------------------------------------------------------------------------

typedef enum {
  UC1_ADMIN,          // State 0 - admin menu: * run a motor, # delete IDs, D exit
  UC1_IDLE,           // State 1 - waiting for a barcode scan
  UC1_CHECK_ID,       // State 2 - admin / format / already-used checks
  UC1_REJECT,         // State 3 - invalid or already-used ID
  UC1_KEYPAD_INPUT,   // State 4 - row letter then column digit
  UC1_DISPENSE_WAIT,  // State 5 - SPI command sent, UC2 dispensing
  UC1_DONE,           // State 6 - dispense confirmed, ID stored
  UC1_ADMIN_MOTOR     // State 7 - admin picks any motor 1-9 (no ID stored)
} UC1_State;

#define UC1_KEYPAD_TIMEOUT_MS 30000u   // abandon a session after 30 s idle
#define UC1_REJECT_MS          2000u
#define UC1_ADMIN_TIMEOUT_MS  30000u   // leave admin mode after 30 s idle
#define UC1_DONE_MS            2000u
#define UC1_BADSCAN_MS         1500u   // "scan again" hint on the idle screen

// ---- Software fake scanner (for testing without the barcode hardware) ----
// 1 = in IDLE, keypad keys inject a scan instead of using the UART:
//   '*' = brand-new unseen ID (counter increments each press)
//   '#' = re-send the last ID (should hit "Already scanned!")
//   'D' = admin ID (enters the admin menu)
// 0 = use the real scanner.
#define UC1_FAKE_SCANNER 0

// 1 = show raw UART counters on the idle screen (scanner bring-up only).
#define UC1_SCAN_DEBUG 0

#if UC1_FAKE_SCANNER
static uint32_t fakeSerial = 0;
static void FakeScan_Make(char *dst, uint32_t serial){
  // Format "dddddd dddddddddd" ("600861 90" + 8-digit serial)
  uint32_t i;
  strcpy(dst, "600861 9000000000");
  for(i = 0; i < 8; i++){
    dst[16 - i] = (char)('0' + (serial % 10));
    serial /= 10;
  }
}
#endif

static UC1_State state = UC1_IDLE;
static char *rejectMsg = "Already scanned!";
static volatile uint32_t Uc1Ms = 0;    // free-running 1 ms tick (ISR)
static uint32_t stateEnteredMs = 0;    // Uc1Ms when the current state began
static char barcode[BARCODE_MAX_LENGTH+1];   // last completed scan
static char currentId[BARCODE_MAX_LENGTH+1]; // ID of the active session
static uint8_t selRow = 0xFFu;          // UC1 copy of the selected row (0..2)
static char pendingKey;                 // column key that starts a dispense
static uint8_t motorNumber;             // item being dispensed
static uint8_t idStored;                // 1 = StoreID succeeded in UC1_DONE
static uint8_t adminDispense;           // 1 = current dispense came from admin

#if UC1_SCAN_DEBUG
// Scanner debug counters (defined in BarcodeReader.c)
extern volatile uint32_t BarcodeIRQCount;
extern volatile uint32_t BarcodeByteCount;
extern volatile uint32_t BarcodeLastByte;

// Shows what the UART received.
// "RX pin" is the live level of PA9 (UART1 RX, J_IDReader pin 3): an idle
// TTL scanner holds it High; "low seen" latches Y if any edge ever arrives.
// IRQ 0 with "low seen N" means no signal reaches PA9 (wiring/scanner mode).
#define SCAN_RX_PIN (1u << 9)
static void ShowScanDebug(BarcodeResult lastResult){
  static uint32_t lb = 0xFFFFFFFFu, ll = 0xFFFFFFFFu, li = 0xFFFFFFFFu;
  static int lr = -1, lp = -1, lowSeen = 0, lls = -1;
  int pin = (GPIOA->DIN31_0 & SCAN_RX_PIN) ? 1 : 0;
  if(!pin) lowSeen = 1;
  if((lb == BarcodeByteCount) && (ll == BarcodeLastByte) &&
     (lr == (int)lastResult) && (li == BarcodeIRQCount) &&
     (lp == pin) && (lls == lowSeen)) return;
  li = BarcodeIRQCount; lp = pin; lls = lowSeen;
  ST7735_SetCursor(0,10); ST7735_OutString("IRQ:        ");
  ST7735_SetCursor(6,10); ST7735_OutUDec(li);
  ST7735_SetCursor(0,11); ST7735_OutString("RX pin: ");
  ST7735_OutChar(pin ? 'H' : 'L');
  ST7735_OutString(" low seen: ");
  ST7735_OutChar(lowSeen ? 'Y' : 'N');
  lb = BarcodeByteCount; ll = BarcodeLastByte; lr = (int)lastResult;
  ST7735_SetCursor(0,13); ST7735_OutString("Bytes:      ");
  ST7735_SetCursor(6,13); ST7735_OutUDec(lb);
  ST7735_SetCursor(0,14); ST7735_OutString("Last: ");
  ST7735_OutUHex2(ll, ST7735_YELLOW);
  ST7735_OutString(" Res: ");
  ST7735_OutUDec((uint32_t)lr);   // 0 none,1 ready,2 invalid,3 small,4 overflow
}
#endif

// PA15 drives the master speaker's active-high MOSFET gate.
#define UC1_SPEAKER_PIN (1 << 15)
#define UC1_SPEAKER_TICK_HZ 4000
#define UC1_SPEAKER_QUEUE_SIZE 16
#define UC1_SPEAKER_GAP_TICKS 48  // 12 ms between queued tones

typedef enum {
  UC1_BEEP_KEY,
  UC1_BEEP_SCAN
} Uc1Beep;

static Uc1Beep speakerQueue[UC1_SPEAKER_QUEUE_SIZE];
static volatile uint32_t speakerHead;
static volatile uint32_t speakerTail;
static uint32_t speakerTicks;
static uint32_t speakerHalfPeriod;
static uint32_t speakerGap;
static bool speakerHigh;

static void Uc1Speaker_Init(void){
  GPIOA->DOUTCLR31_0 = UC1_SPEAKER_PIN;
  IOMUX->SECCFG.PINCM[IOMUX_PINCM37] = 0x00000081u;  // PA15 GPIO
  GPIOA->DOESET31_0 = UC1_SPEAKER_PIN;

  // Run above TIMG0's priority so requests cannot interrupt the handler.
  SysTick_InitArm(Clock_Freq() / UC1_SPEAKER_TICK_HZ, 1);
  SysTick->CTRL = 0;  // The first queued request starts the timer.
}

static void Uc1Speaker_Request(Uc1Beep beep){
  uint32_t saved = __get_PRIMASK();
  __disable_irq();
  uint32_t head = speakerHead;
  uint32_t next = (head + 1u) % UC1_SPEAKER_QUEUE_SIZE;
  if(next != speakerTail){
    speakerQueue[head] = beep;
    speakerHead = next;
    if((SysTick->CTRL & 1u) == 0u){
      SysTick->VAL = 0;
      SysTick->CTRL = 7u;  // Core clock, interrupt, enable.
    }
  }
  __set_PRIMASK(saved);
}

void SysTick_Handler(void){
  if(speakerTicks == 0){
    if(speakerGap != 0){
      --speakerGap;
      return;
    }
    uint32_t tail = speakerTail;
    if(tail == speakerHead){
      SysTick->CTRL = 0;
      return;
    }

    Uc1Beep beep = speakerQueue[tail];
    speakerTail = (tail + 1u) % UC1_SPEAKER_QUEUE_SIZE;
    if(beep == UC1_BEEP_SCAN){
      speakerTicks = 360u;     // 90 ms
      speakerHalfPeriod = 1u;  // 2 kHz
    }else{
      speakerTicks = 120u;     // 30 ms
      speakerHalfPeriod = 2u;  // 1 kHz
    }
  }

  if((speakerTicks % speakerHalfPeriod) == 0){
    speakerHigh = !speakerHigh;
    if(speakerHigh){
      GPIOA->DOUTSET31_0 = UC1_SPEAKER_PIN;
    }else{
      GPIOA->DOUTCLR31_0 = UC1_SPEAKER_PIN;
    }
  }
  if(--speakerTicks == 0){
    GPIOA->DOUTCLR31_0 = UC1_SPEAKER_PIN;
    speakerHigh = false;
    speakerGap = UC1_SPEAKER_GAP_TICKS;
  }
}

void TIMG0_IRQHandler(void){// runs every 1ms
  if((TIMG0->CPU_INT.IIDX) == 1){ // this will acknowledge
    static uint8_t keypadMs = 0;
    Uc1Ms++;
    BarcodeReader_Tick1ms();   // idle-gap framing for unterminated scans
    if(++keypadMs == 10u){
      keypadMs = 0;
      if(MatrixKeypad_Task() != 0) Uc1Speaker_Request(UC1_BEEP_KEY);
    }
  }
}

// Drain any queued scans so stale reads cannot trigger the next session.
static void FlushBarcode(void){
  char junk[BARCODE_MAX_LENGTH+1];
  while(BarcodeReader_Read(junk, sizeof(junk)) != BARCODE_NONE){}
}

// Each state draws its own full screen in ChangeState; short notes that
// do not change state go on line 12.
static void ShowNote(const char *msg){
  ST7735_SetCursor(0,12); ST7735_OutString("                     ");
  ST7735_SetCursor(0,12); ST7735_OutString((char *)msg);
}

static void ShowRowHint(void){
  ST7735_SetCursor(0,6); ST7735_OutString("                     ");
  ST7735_SetCursor(0,6);
  if(selRow < 3u){
    ST7735_OutString("Row ");
    ST7735_OutChar((char)('A' + selRow));
    ST7735_OutString(": press ");
    ST7735_OutChar((char)('1' + 3u*selRow));
    ST7735_OutChar('-');
    ST7735_OutChar((char)('3' + 3u*selRow));
  }else{
    ST7735_OutString("Row: none");
  }
}

static void ShowIdCount(void){
  ST7735_SetCursor(0,7); ST7735_OutString("IDs stored:      ");
  ST7735_SetCursor(12,7); ST7735_OutUDec((uint32_t)IdStore_Count());
}

static void ChangeState(UC1_State next){
  state = next;
  stateEnteredMs = Uc1Ms;
  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0, 0);

  switch(state){
    case UC1_ADMIN:
      MotorSPI_ResetSelection();
      MatrixKeypad_Flush();
      ST7735_OutString("ADMIN MODE");
      ST7735_SetCursor(0,2); ST7735_OutString("*  run any motor");
      ST7735_SetCursor(0,3); ST7735_OutString("#  delete all IDs");
      ST7735_SetCursor(0,4); ST7735_OutString("D  exit");
      ShowIdCount();
      break;
    case UC1_ADMIN_MOTOR:
      MotorSPI_ResetSelection();
      MatrixKeypad_Flush();
      selRow = 0xFFu;
      ST7735_OutString("ADMIN: run motor");
      ST7735_SetCursor(0,2); ST7735_OutString("Press A/B/C, then");
      ST7735_SetCursor(0,3); ST7735_OutString("item # (no ID used)");
      ST7735_SetCursor(0,4); ST7735_OutString("D  back to menu");
      ShowRowHint();
      break;
    case UC1_IDLE:
      MotorSPI_ResetSelection();
      MatrixKeypad_Flush();
      selRow = 0xFFu;
      // TODO Audio: idle music
      ST7735_OutString("Scan UT ID");
      break;
    case UC1_CHECK_ID:
      ST7735_OutString("Checking ID...");
      ST7735_SetCursor(0,2); ST7735_OutString(barcode);
      break;
    case UC1_REJECT:
      // TODO Audio: "already scanned" sound
      ST7735_OutString(rejectMsg);
      ST7735_SetCursor(0,2); ST7735_OutString(barcode);   // what was read
      break;
    case UC1_KEYPAD_INPUT:
      MotorSPI_ResetSelection();   // never inherit a row from a prior user
      MatrixKeypad_Flush();        // ignore keys pressed before this screen
      selRow = 0xFFu;
      ST7735_OutString("ID OK");
      ST7735_SetCursor(0,1); ST7735_OutString(currentId);
      ST7735_SetCursor(0,3); ST7735_OutString("Press A/B/C, then");
      ST7735_SetCursor(0,4); ST7735_OutString("the item number");
      ShowRowHint();
      break;
    case UC1_DISPENSE_WAIT:
      if(adminDispense) ST7735_OutString("ADMIN: ");
      ST7735_OutString("Dispensing item ");
      ST7735_OutUDec(motorNumber);
      ST7735_SetCursor(0,2); ST7735_OutString("Please wait...");
      break;
    case UC1_DONE:
      ST7735_OutString("Enjoy! Item ");
      ST7735_OutUDec(motorNumber);
      ST7735_SetCursor(0,2);
      ST7735_OutString(idStored ? "ID recorded" : "ID store FULL");
      break;
    default:
      break;
  }
}

int main(void) {
  char key;
  uint8_t row;
  uint8_t num;
  MotorSPI_Result sendResult;
  uint32_t lastActivity = 0;
  uint32_t noteMs = 0;
  uint8_t noteShown = 0;
  BarcodeResult result;
#if UC1_SCAN_DEBUG
  BarcodeResult lastScanResult = BARCODE_NONE;
#endif
  bool scannerOk;

  __disable_irq();
  LaunchPad_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  // Scanner first, exactly as in the working barcode test (mode 4).
  scannerOk = BarcodeReader_Init(40000000U, 115200);
  ST7735_InitR(INITR_GREENTAB);
  ST7735_SetRotation(2);        // Rotate 180 degrees from orientation 0
  Keypad_Init();
  MotorSPI_ControllerInit();
  Esp_Disable();
  Uc1Speaker_Init();
  TimerG0_IntArm(1000, 40, 2);
  __enable_irq();
  if(!scannerOk){
    ST7735_FillScreen(ST7735_BLACK);
    ST7735_SetCursor(0,0);
    ST7735_OutString("Barcode UART cfg\nfailed");
    while(1){__WFI();}
  }

  ChangeState(UC1_IDLE);

  while(1) {
    switch(state) {
      case UC1_ADMIN:
        if((Uc1Ms - lastActivity) > UC1_ADMIN_TIMEOUT_MS){
          FlushBarcode();
          ChangeState(UC1_IDLE);      // admin walked away
          break;
        }
        if(!MatrixKeypad_Get(&key)) break;
        lastActivity = Uc1Ms;
        if(key == '*'){
          ChangeState(UC1_ADMIN_MOTOR);
        }else if(key == '#'){
          IdStore_Clear();            // every student may dispense again
          ShowIdCount();
          ShowNote("All IDs deleted");
        }else if(key == 'D'){
          FlushBarcode();
          ChangeState(UC1_IDLE);
        }else{
          ShowNote("Use *, # or D");
        }
        break;

      case UC1_ADMIN_MOTOR:
        if((Uc1Ms - lastActivity) > UC1_ADMIN_TIMEOUT_MS){
          FlushBarcode();
          ChangeState(UC1_IDLE);
          break;
        }
        if(!MatrixKeypad_Get(&key)) break;
        lastActivity = Uc1Ms;
        if(key == 'D'){
          ChangeState(UC1_ADMIN);
        }else if(MotorProtocol_RowFromKey(key, &row)){
          (void)MotorSPI_HandleKey(key, &num);   // records the row in MotorSPI
          selRow = row;
          ShowRowHint();
          ShowNote("");
        }else if((selRow < 3u) &&
                 MotorProtocol_NumberFromSelection(selRow, key, &num)){
          pendingKey = key;
          motorNumber = num;
          adminDispense = 1;
          ChangeState(UC1_DISPENSE_WAIT);
        }else if(selRow < 3u){
          ShowNote("Not in that row");
        }else{
          ShowNote("Pick row A/B/C first");
        }
        break;

      case UC1_IDLE:
#if UC1_FAKE_SCANNER
        result = BARCODE_NONE;
        if(MatrixKeypad_Get(&key)){
          if(key == '*'){
            fakeSerial++;
            FakeScan_Make(barcode, fakeSerial);
            result = BARCODE_READY;
          }else if(key == '#' && fakeSerial > 0){
            FakeScan_Make(barcode, fakeSerial);
            result = BARCODE_READY;
          }else if(key == 'D'){
            strcpy(barcode, ALEENA);
            result = BARCODE_READY;
          }
        }
#else
        if(MatrixKeypad_Get(&key)){
          ShowNote("Scan your ID first");
          noteMs = Uc1Ms; noteShown = 1;
        }
        result = BarcodeReader_Read(barcode, sizeof(barcode));
#endif
#if UC1_SCAN_DEBUG
        if(result != BARCODE_NONE) lastScanResult = result;
        ShowScanDebug(lastScanResult);
#endif
        if(result == BARCODE_READY){
          Uc1Speaker_Request(UC1_BEEP_SCAN);
          ChangeState(UC1_CHECK_ID);
        }else if(result != BARCODE_NONE){
          // Bad scan (overflow/invalid/too long): stay in IDLE.
          // TODO Audio: error beep
          ShowNote("Bad scan, try again");
          noteMs = Uc1Ms; noteShown = 1;
        }else if(noteShown && ((Uc1Ms - noteMs) >= UC1_BADSCAN_MS)){
          ShowNote("");
          noteShown = 0;
        }
        break;

      case UC1_CHECK_ID:
        // Admin first, so admin cards are never "already scanned".
        if(IsAdminID(barcode)){
          lastActivity = Uc1Ms;
          ChangeState(UC1_ADMIN);
        }else if(!IsValidIDFormat(barcode)){
          rejectMsg = "Invalid ID";
          ChangeState(UC1_REJECT);
        }else if(!IsFirstTimeID(barcode)){
          rejectMsg = "Already scanned!";
          ChangeState(UC1_REJECT);
        }else{
          strcpy(currentId, barcode);  // stored only after a successful dispense
          lastActivity = Uc1Ms;
          ChangeState(UC1_KEYPAD_INPUT);
        }
        break;

      case UC1_REJECT:
        if((Uc1Ms - stateEnteredMs) >= UC1_REJECT_MS){
          FlushBarcode();               // drop rescans made during the reject
          ChangeState(UC1_IDLE);
        }
        break;

      case UC1_KEYPAD_INPUT:
        if((Uc1Ms - lastActivity) > UC1_KEYPAD_TIMEOUT_MS){
          ChangeState(UC1_IDLE);      // user walked away
          break;
        }
        if(!MatrixKeypad_Get(&key)) break;   // nothing pressed yet
        lastActivity = Uc1Ms;

        if(MotorProtocol_RowFromKey(key, &row)){
          (void)MotorSPI_HandleKey(key, &num);   // records the row in MotorSPI
          selRow = row;
          ShowRowHint();
          ShowNote("");
        }else if((selRow < 3u) &&
                 MotorProtocol_NumberFromSelection(selRow, key, &num)){
          pendingKey = key;
          motorNumber = num;
          adminDispense = 0;
          ChangeState(UC1_DISPENSE_WAIT);   // screen says "Dispensing" first
        }else if(selRow < 3u){
          ShowNote("Not in that row");
        }else{
          ShowNote("Pick row A/B/C first");
        }
        break;

      case UC1_DISPENSE_WAIT:
        // Blocks until UC2 replies (it answers after the motor run).
        sendResult = MotorSPI_HandleKey(pendingKey, &num);
        if(adminDispense){
          adminDispense = 0;
          lastActivity = Uc1Ms;
          ChangeState(UC1_ADMIN_MOTOR);    // stay in admin; no ID stored
          if(sendResult == MOTOR_SPI_SENT){
            ST7735_SetCursor(0,12); ST7735_OutString("Ran motor ");
            ST7735_OutUDec(motorNumber);
          }else{
            ST7735_SetCursor(0,12); ST7735_OutString("Motor error rx=");
            ST7735_OutUHex2(MotorSPI_LastReply, ST7735_YELLOW);
          }
        }else if(sendResult == MOTOR_SPI_SENT){
          idStored = (uint8_t)StoreID(currentId);   // now "already scanned"
          ChangeState(UC1_DONE);
        }else{
          // UC2 did not confirm. ID not stored, so the user may retry.
          lastActivity = Uc1Ms;
          ChangeState(UC1_KEYPAD_INPUT);
          ST7735_SetCursor(0,12); ST7735_OutString("Dispense error rx=");
          ST7735_OutUHex2(MotorSPI_LastReply, ST7735_YELLOW);
        }
        break;

      case UC1_DONE:
        if((Uc1Ms - stateEnteredMs) >= UC1_DONE_MS){
          FlushBarcode();
          ChangeState(UC1_IDLE);
        }
        break;

      default:
        ChangeState(UC1_IDLE);
        break;
    }
  }
}


#elif DEBUG_MODE == 7
#include "SlaveMusic.h"

//------------------------------------------------------------------------------------------------------------
//---------------------------------------------------MAIN---UC2---MACHINE-------------------------------------
//------------------------------------------------------------------------------------------------------------
// SPI1_Init arms TIMG0. Use its 1 ms tick for the result screen.
static volatile uint32_t Uc2Ms;
void TIMG0_IRQHandler(void){
  if(TIMG0->CPU_INT.IIDX == 1u){
    ++Uc2Ms;
  }
}

typedef enum {
  UC2_IDLE,       // waiting for a select packet from UC1
  UC2_DISPENSE,   // run the motor and send the reply to UC1
  UC2_DONE,       // show result briefly (success)
  UC2_FAULT       // bad packet / motor error (reply 0xFF already sent)
} UC2_State;

#define UC2_RESULT_MS 1500u

static UC2_State uc2State = UC2_IDLE;
static uint32_t uc2StateEnteredMs;
volatile FRESULT Uc2AudioMountResult = FR_NOT_READY;
volatile FRESULT Uc2AudioStartResult = FR_NOT_READY;

static void UC2_ChangeState(UC2_State next){
  const char *cue = NULL;
  uc2State = next;
  if(Uc2AudioMountResult == FR_OK){
    Uc2AudioStartResult = SlaveMusic_Stop();
  }

  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0,0);
  switch(next){
    case UC2_IDLE:
      cue = "IDLE.RAW";
      ST7735_OutString("UC2 ready");
      break;
    case UC2_DISPENSE:
      // The supplied 3840-byte cue fits in the audio buffer before the motor runs.
      cue = "DISPENSE.RAW";
      ST7735_OutString("Dispensing...");
      break;
    case UC2_DONE:
      cue = "SUCCESS.RAW";
      ST7735_OutString("Dispensed motor ");
      ST7735_OutUDec(Motor_Selected());
      break;
    case UC2_FAULT:
      cue = "FAULT.RAW";
      ST7735_OutString("Dispense fault");
      break;
    default:
      break;
  }
  // Debug counters
  ST7735_SetCursor(0,3); ST7735_OutString("RX:  ");  ST7735_OutUDec(MotorSPI_RxCount);
  ST7735_SetCursor(0,4); ST7735_OutString("RUN: ");  ST7735_OutUDec(MotorSPI_RunCount);
  ST7735_SetCursor(0,5); ST7735_OutString("BAD: ");  ST7735_OutUDec(MotorSPI_BadPacketCount);

  if(cue != NULL && Uc2AudioStartResult == FR_OK){
    Uc2AudioStartResult = SlaveMusic_Start(cue, Clock_Freq());
  }
  uc2StateEnteredMs = Uc2Ms;
}

int main(void){
  uint32_t runBefore;

  __disable_irq();
  LaunchPad_Init();
  // LaunchPad_Init drives PA0 low, but on UC2 PA0 is the MC14514 INH line:
  // low = decoder enabled with floating address pins, so a motor would run
  // through the whole LCD init and can brown out the board into a reset loop.
  // Inhibit the decoder immediately.
  Motor_Init();
  Clock_Init_HFXT_16_80MHz(0);  // PCB has a 16 MHz crystal (the 40 MHz init is for the LaunchPad)
  // UC2's LCD is on SPI1; motor communication is on SPI0.
  ST7735_InitR(INITR_BLACKTAB);
  MotorSPI_TargetInit();
  Mister_Init();
  __enable_irq();
  Uc2AudioMountResult = SlaveSd_Mount();

  UC2_ChangeState(UC2_IDLE);

  while(1){
    SlaveMusic_Service();
    switch(uc2State){
      case UC2_IDLE:
        // Do not redraw here: UC1 only gets its reply after Process runs, and
        // LCD drawing in this loop would add latency.
        if(MotorSPI_CommandPending()){
          UC2_ChangeState(UC2_DISPENSE);
        }else if(Uc2AudioStartResult == FR_OK && SlaveMusic_Finished &&
                 SlaveMusic_Result == FR_OK){
          Uc2AudioStartResult = SlaveMusic_Start("IDLE.RAW", Clock_Freq());
        }
        break;

      case UC2_DISPENSE:
        runBefore = MotorSPI_RunCount;
        MotorSPI_Process();   // runs motor, then queues reply (motor # or 0xFF)
        if(MotorSPI_RunCount != runBefore){
          Mister_On();
          UC2_ChangeState(UC2_DONE);
          Clock_Delay1ms(100);
          Mister_Off();
        }else{
          UC2_ChangeState(UC2_FAULT);
        }
        break;

      case UC2_DONE:
      case UC2_FAULT:
        // Service music and continue watching for the next motor command.
        if(MotorSPI_CommandPending()){
          UC2_ChangeState(UC2_DISPENSE);
        }else if((Uc2Ms - uc2StateEnteredMs) >= UC2_RESULT_MS){
          UC2_ChangeState(UC2_IDLE);
        }
        break;

      default:
        UC2_ChangeState(UC2_IDLE);
        break;
    }
  }
}
#endif

