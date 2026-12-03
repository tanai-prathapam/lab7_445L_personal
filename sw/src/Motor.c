#include <ti/devices/msp/msp.h>
#include "../inc/LaunchPad.h"
#include "../inc/Clock.h"
#include "Motor.h"

/*
 * Slave MSPM0G3507 connections verified from the PCB netlist:
 *   PA26 -> JP_Motor1 -> decoder D1 (least-significant address bit)
 *   PA23 -> JP_Motor2 -> decoder D2
 *   PA8  -> JP_Motor3 -> decoder D3
 *   PA10 -> JP_Motor4 -> decoder D4 (most-significant address bit)
 *   PA0  -> MC14514 INH, with a 10-kohm pull-up
 *
 * The MC14514 has active-high selected outputs.  INH=1 forces every output
 * low, while INH=0 enables the addressed output.  The PCB pull-up keeps INH
 * high while the MCU is reset; after initialization PA0 actively drives INH.
 */
#define MOTOR_D1_PIN  (1u << 26)
#define MOTOR_D2_PIN  (1u << 23)
#define MOTOR_D3_PIN  (1u << 8)
#define MOTOR_D4_PIN  (1u << 10)
#define MOTOR_INH_PIN (1u << 0)

#define MOTOR_ADDRESS_PINS \
    (MOTOR_D1_PIN | MOTOR_D2_PIN | MOTOR_D3_PIN | MOTOR_D4_PIN)

uint8_t selectedMotor;
uint8_t motorRunning;

// Software motor number (1..9) -> MC14514 address (hardware motor output).
// Index 0 is unused. Software motor 7 drives hardware motor 10.
static const uint8_t Motor_HardwareAddress[MOTOR_LAST + 1u] = {
    0, 1, 11, 3, 4, 5, 6, 10, 8, 9
};

static uint32_t Motor_AddressPins(uint8_t address){
    uint32_t pins = 0;
    if(address & 0x01u) pins |= MOTOR_D1_PIN;
    if(address & 0x02u) pins |= MOTOR_D2_PIN;
    if(address & 0x04u) pins |= MOTOR_D3_PIN;
    if(address & 0x08u) pins |= MOTOR_D4_PIN;
    return pins;
}

void Motor_Stop(void){
    // INH=1 forces every decoder output low.
    GPIOA->DOUTSET31_0 = MOTOR_INH_PIN;
    motorRunning = 0;
}

void Motor_Init(void){
    // Configure INH and D1..D4 as ordinary push-pull GPIO outputs.
    IOMUX->SECCFG.PINCM[PA0INDEX] = (uint32_t) 0x00000081;

    IOMUX->SECCFG.PINCM[PA26INDEX] = (uint32_t) 0x00000081;
    IOMUX->SECCFG.PINCM[PA23INDEX] = (uint32_t) 0x00000081;
    IOMUX->SECCFG.PINCM[PA8INDEX]  = (uint32_t) 0x00000081;
    IOMUX->SECCFG.PINCM[PA10INDEX] = (uint32_t) 0x00000081;

    // Set the safe levels before enabling the output drivers.
    GPIOA->DOUTSET31_0 = MOTOR_INH_PIN;
    GPIOA->DOUTCLR31_0 = MOTOR_ADDRESS_PINS;
    GPIOA->DOESET31_0 = MOTOR_INH_PIN | MOTOR_ADDRESS_PINS;
    selectedMotor = MOTOR_NONE;
    motorRunning = 0;
}

int Motor_Select(uint8_t motorNumber){
    if((motorNumber < MOTOR_FIRST) || (motorNumber > MOTOR_LAST)){
        Motor_Stop();
        GPIOA->DOUTCLR31_0 = MOTOR_ADDRESS_PINS;
        selectedMotor = MOTOR_NONE;
        return 0;
    }

    // Never change the decoder address while a motor output is enabled.
    Motor_Stop();
    GPIOA->DOUTCLR31_0 = MOTOR_ADDRESS_PINS;
    GPIOA->DOUTSET31_0 = Motor_AddressPins(Motor_HardwareAddress[motorNumber]);
    selectedMotor = motorNumber;
    return 1;
}

int Motor_Start(void){
    if(selectedMotor == MOTOR_NONE) return 0;

    // INH=0 enables the decoder output selected by D1..D4.
    GPIOA->DOUTCLR31_0 = MOTOR_INH_PIN;
    motorRunning = 1;
    return 1;
}

int Motor_RunFor(uint8_t motorNumber, uint32_t milliseconds){
    if(!Motor_Select(motorNumber)) return 0;
    if(!Motor_Start()) return 0;
    Clock_Delay1ms(milliseconds);
    Motor_Stop();
    return 1;
}

// Decoder output / board connector (M1..M12) used for a software motor.
uint8_t Motor_HardwareOutput(uint8_t motorNumber){
    if((motorNumber < MOTOR_FIRST) || (motorNumber > MOTOR_LAST)) return 0;
    return Motor_HardwareAddress[motorNumber];
}

uint8_t Motor_Selected(void){
    return selectedMotor;
}

int Motor_IsRunning(void){
    return motorRunning;
}
