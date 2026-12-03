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

volatile uint32_t JitterReady = 0;

void (*PeriodicTask)(void);   // user function to be called periodically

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
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator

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
int main(void){ 
  // Slave MSPM0
  __disable_irq(); 
  // TIMG0 647 load value with prescale of 27
  // store arrays of uint16 create two macros one get 10 left bits and 6 for the right
  // struct with arrays 16 bit for the note and 16 bit for the delay
  // struct time ; tone

  LaunchPad_Init();
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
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
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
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
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
  // UC2's LCD is on SPI1; motor communication is on SPI0.
  ST7735_InitR(INITR_BLACKTAB);
  Motor_Init();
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
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
  if(!BarcodeReader_Init(40000000U,115200)){
        __enable_irq();
        ST7735_InitR(INITR_GREENTAB);
        ST7735_SetCursor(0,0);
        ST7735_OutString("Barcode UART cfg failed");
        while(1){__WFI();}
    }
  __enable_irq();
  ST7735_InitR(INITR_GREENTAB);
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
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
  ST7735_InitR(INITR_GREENTAB);
  ST7735_SetRotation(2);        // Rotate 180° from orientation 0
  Keypad_Init();
  MotorSPI_ControllerInit();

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
  UC1_ADMIN,          // State 0
  UC1_IDLE,           // State 1 - waiting for a barcode scan
  UC1_CHECK_ID,       // State 2
  UC1_REJECT,         // State 3 - ID already used
  UC1_KEYPAD_INPUT,   // State 4 - row letter then column digit
  UC1_DISPENSE_WAIT   // State 5 - SPI command sent, UC2 dispensing
} UC1_State;

#define UC1_KEYPAD_TIMEOUT_MS 30000u   // abandon a session after 30 s idle
#define UC1_REJECT_MS          2000u

static UC1_State state = UC1_IDLE;
static char *rejectMsg = "Already scanned!";
static volatile uint32_t Uc1Ms = 0;    // free-running 1 ms tick (ISR)

// Scanner debug counters (defined in BarcodeReader.c)
extern volatile uint32_t BarcodeIRQCount;
extern volatile uint32_t BarcodeByteCount;
extern volatile uint32_t BarcodeLastByte;

// Shows what the UART received. Remove once scanning is reliable.
static void ShowScanDebug(BarcodeResult lastResult){
  static uint32_t lb = 0xFFFFFFFFu, ll = 0xFFFFFFFFu;
  static int lr = -1;
  if((lb == BarcodeByteCount) && (ll == BarcodeLastByte) &&
     (lr == (int)lastResult)) return;
  lb = BarcodeByteCount; ll = BarcodeLastByte; lr = (int)lastResult;
  ST7735_SetCursor(0,3); ST7735_OutString("Bytes:      ");
  ST7735_SetCursor(6,3); ST7735_OutUDec(lb);
  ST7735_SetCursor(0,4); ST7735_OutString("Last: ");
  ST7735_OutUHex2(ll, ST7735_YELLOW);
  ST7735_SetCursor(0,5); ST7735_OutString("Res:  ");
  ST7735_OutUDec((uint32_t)lr);   // 0 none,1 ready,2 invalid,3 small,4 overflow
}

void TIMG0_IRQHandler(void){// runs every 1ms
  if((TIMG0->CPU_INT.IIDX) == 1){ // this will acknowledge
    static uint16_t counter = 0;
    Uc1Ms++;
    counter = (counter + 1) % 1000;
    if(counter % 100 == 0) {
        MatrixKeypad_Task();
      }
  }
}

// Drain any queued scans so stale reads cannot trigger the next session.
static void FlushBarcode(void){
  char junk[BARCODE_MAX_LENGTH+1];
  while(BarcodeReader_Read(junk, sizeof(junk)) != BARCODE_NONE){}
}

static void ChangeState(UC1_State next){
  state = next;
  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0, 0);

  switch(state){
    case UC1_ADMIN:
      ST7735_OutString("Admin mode");
      break;
    case UC1_IDLE:
      MotorSPI_ResetSelection();
      MatrixKeypad_Flush();
      // TODO Audio: idle music
      ST7735_OutString("Scan UT ID");
      break;
    case UC1_REJECT:
      // TODO Audio: "already scanned" sound
      ST7735_OutString(rejectMsg);
      break;
    case UC1_KEYPAD_INPUT:
      MotorSPI_ResetSelection();   // never inherit a row from a prior user
      MatrixKeypad_Flush();        // ignore keys pressed before the scan
      ST7735_OutString("Press A/B/C then\nthe item number");
      break;
    case UC1_DISPENSE_WAIT:
      ST7735_OutString("Dispensing...");
      break;
    default:
      break;
  }
}

int main(void) {
  char key;
  uint8_t motorNumber;
  MotorSPI_Result sendResult;
  uint32_t lastActivity = 0;

  char barcode[BARCODE_MAX_LENGTH+1];
  BarcodeResult result;
  BarcodeResult lastScanResult = BARCODE_NONE;
  bool scannerOk;

  __disable_irq();
  LaunchPad_Init();
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
  // Scanner first, exactly as in the working barcode test (mode 4).
  scannerOk = BarcodeReader_Init(40000000U, 115200);
  ST7735_InitR(INITR_GREENTAB);
  ST7735_SetRotation(2);        // Rotate 180 degrees from orientation 0
  Keypad_Init();
  MotorSPI_ControllerInit();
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
        // TODO: admin functions (restock, clear IDs). Return when done.
        ChangeState(UC1_IDLE);
        break;

      case UC1_IDLE:
        if(MatrixKeypad_Get(&key)){
          // TODO Audio_PlayNotAllowed();  keys ignored until an ID is scanned
        }
        result = BarcodeReader_Read(barcode, sizeof(barcode));
        if(result != BARCODE_NONE) lastScanResult = result;
        ShowScanDebug(lastScanResult);
        if(result == BARCODE_READY){
          ChangeState(UC1_CHECK_ID);
        }else if(result != BARCODE_NONE){
          // Bad scan (overflow/invalid): stay in IDLE. TODO Audio: error beep
        }
        break;

      case UC1_CHECK_ID:
        // Original barcode flow: BarcodeReader_Read() has already accepted
        // the complete scan, so proceed directly to item selection.
        lastActivity = Uc1Ms;
        ChangeState(UC1_KEYPAD_INPUT);
        break;

      case UC1_REJECT:
        Clock_Delay1ms(UC1_REJECT_MS);
        FlushBarcode();               // drop rescans made during the delay
        ChangeState(UC1_IDLE);
        break;

      case UC1_KEYPAD_INPUT:
        if((Uc1Ms - lastActivity) > UC1_KEYPAD_TIMEOUT_MS){
          ChangeState(UC1_IDLE);      // user walked away
          break;
        }
        if(!MatrixKeypad_Get(&key)) break;   // nothing pressed yet
        lastActivity = Uc1Ms;

        ST7735_SetCursor(0,12); ST7735_OutString("                     ");
        ST7735_SetCursor(0,12);
        sendResult = MotorSPI_HandleKey(key, &motorNumber);
        if(sendResult == MOTOR_SPI_SENT){
          // UC2 acknowledges after finishing the run, so the motor is done.
          ST7735_FillScreen(ST7735_BLACK);
          ST7735_SetCursor(0,0);
          ST7735_OutString("Enjoy! Item ");
          ST7735_OutUDec(motorNumber);
          Clock_Delay1ms(1500);
          FlushBarcode();
          ChangeState(UC1_IDLE);
        }else if(sendResult == MOTOR_SPI_ROW_SELECTED){
          ST7735_OutString("Selected row: ");
          ST7735_OutChar(key);
        }else if(sendResult == MOTOR_SPI_INVALID_KEY){
          ST7735_OutString("Row A/B/C first");
        }else{
          // UC2 did not confirm. ID not stored, so the user may retry.
          ST7735_OutString("Dispense error rx=");
          ST7735_OutUHex2(MotorSPI_LastReply, ST7735_YELLOW);
        }
        break;

      case UC1_DISPENSE_WAIT:
        // Reserved: HandleKey currently blocks until UC2 acknowledges.
        ChangeState(UC1_IDLE);
        break;

      default:
        ChangeState(UC1_IDLE);
        break;
    }
  }
}


#elif DEBUG_MODE == 7
//------------------------------------------------------------------------------------------------------------
//---------------------------------------------------MAIN---UC2---MACHINE-------------------------------------
//------------------------------------------------------------------------------------------------------------
// UC2: SPI target + motor driver. UC1 sends a select packet; UC2 runs the
// motor (blocking ~500 ms inside MotorSPI_Process) and then queues the reply
// that UC1 is polling for.
// ST7735_InitR() arms Timer G0. UC2 does not use the timer task, but it must
// acknowledge the interrupt.
void TIMG0_IRQHandler(void){
  (void)TIMG0->CPU_INT.IIDX;
}

typedef enum {
  UC2_IDLE,       // waiting for a select packet from UC1
  UC2_DISPENSE,   // run the motor and send the reply to UC1
  UC2_DONE,       // show result briefly (success)
  UC2_FAULT       // bad packet / motor error (reply 0xFF already sent)
} UC2_State;

#define UC2_RESULT_MS 1500u

static UC2_State uc2State = UC2_IDLE;

static void UC2_ChangeState(UC2_State next){
  uc2State = next;
  ST7735_FillScreen(ST7735_BLACK);
  ST7735_SetCursor(0,0);
  switch(next){
    case UC2_IDLE:
      // TODO Audio: idle music
      ST7735_OutString("UC2 ready");
      break;
    case UC2_DISPENSE:
      // TODO Audio: dispensing sound
      ST7735_OutString("Dispensing...");
      break;
    case UC2_DONE:
      // TODO Audio: success jingle
      ST7735_OutString("Dispensed motor ");
      ST7735_OutUDec(Motor_Selected());
      break;
    case UC2_FAULT:
      // TODO Audio: error buzz
      ST7735_OutString("Dispense fault");
      break;
    default:
      break;
  }
  // Debug counters
  ST7735_SetCursor(0,3); ST7735_OutString("RX:  ");  ST7735_OutUDec(MotorSPI_RxCount);
  ST7735_SetCursor(0,4); ST7735_OutString("RUN: ");  ST7735_OutUDec(MotorSPI_RunCount);
  ST7735_SetCursor(0,5); ST7735_OutString("BAD: ");  ST7735_OutUDec(MotorSPI_BadPacketCount);
}

int main(void){
  uint32_t runBefore;

  __disable_irq();
  LaunchPad_Init();
  Clock_Init_HFXT_40_80MHz(0);  // 0.005% accurate running off external crystal oscillator
  // UC2's LCD is on SPI1; motor communication is on SPI0.
  ST7735_InitR(INITR_BLACKTAB);
  Motor_Init();
  MotorSPI_TargetInit();
  __enable_irq();

  UC2_ChangeState(UC2_IDLE);

  while(1){
    switch(uc2State){
      case UC2_IDLE:
        // Do not redraw here: UC1 only gets its reply after Process runs, and
        // LCD drawing in this loop would add latency.
        if(MotorSPI_CommandPending()){
          UC2_ChangeState(UC2_DISPENSE);
        }
        break;

      case UC2_DISPENSE:
        runBefore = MotorSPI_RunCount;
        MotorSPI_Process();   // runs motor, then queues reply (motor # or 0xFF)
        if(MotorSPI_RunCount != runBefore){
          UC2_ChangeState(UC2_DONE);
        }else{
          UC2_ChangeState(UC2_FAULT);
        }
        break;

      case UC2_DONE:
      case UC2_FAULT:
        // Keep the result on screen, but stay responsive: a new command
        // arriving early is handled immediately.
        {
          uint32_t i;
          for(i = 0u; i < UC2_RESULT_MS && !MotorSPI_CommandPending(); i++){
            Clock_Delay1ms(1);
          }
        }
        if(MotorSPI_CommandPending()) UC2_ChangeState(UC2_DISPENSE);
        else                          UC2_ChangeState(UC2_IDLE);
        break;

      default:
        UC2_ChangeState(UC2_IDLE);
        break;
    }
  }
}
#endif
