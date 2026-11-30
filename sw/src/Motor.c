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
 * low, while INH=0 enables the addressed output.  PA0 is open-drain-only, so
 * driving it low enables the selected motor and releasing it lets the PCB
 * pull-up inhibit all motors.
 */
#define MOTOR_D1_PIN  (1u << 26)
#define MOTOR_D2_PIN  (1u << 23)
#define MOTOR_D3_PIN  (1u << 8)
#define MOTOR_D4_PIN  (1u << 10)
#define MOTOR_INH_PIN (1u << 0)

#define MOTOR_ADDRESS_PINS \
    (MOTOR_D1_PIN | MOTOR_D2_PIN | MOTOR_D3_PIN | MOTOR_D4_PIN)

static uint8_t selectedMotor;
static uint8_t motorRunning;

static uint32_t Motor_AddressPins(uint8_t address){
    uint32_t pins = 0;
    if(address & 0x01u) pins |= MOTOR_D1_PIN;
    if(address & 0x02u) pins |= MOTOR_D2_PIN;
    if(address & 0x04u) pins |= MOTOR_D3_PIN;
    if(address & 0x08u) pins |= MOTOR_D4_PIN;
    return pins;
}

void Motor_Stop(void){
    // PA0 high-impedance + the PCB pull-up makes INH=1 (all outputs low).
    GPIOA->DOECLR31_0 = MOTOR_INH_PIN;
    motorRunning = 0;
}

void Motor_Init(void){
    // Put the decoder in the safe inhibited state before enabling address pins.
    GPIOA->DOUTCLR31_0 = MOTOR_INH_PIN;
    GPIOA->DOECLR31_0 = MOTOR_INH_PIN;
    IOMUX->SECCFG.PINCM[PA0INDEX] = (uint32_t) 0x02000081;

    IOMUX->SECCFG.PINCM[PA26INDEX] = (uint32_t) 0x02000081;
    IOMUX->SECCFG.PINCM[PA23INDEX] = (uint32_t) 0x02000081;
    IOMUX->SECCFG.PINCM[PA8INDEX]  = (uint32_t) 0x02000081;
    IOMUX->SECCFG.PINCM[PA10INDEX] = (uint32_t) 0x02000081;

    GPIOA->DOUTCLR31_0 = MOTOR_ADDRESS_PINS;
    GPIOA->DOESET31_0 = MOTOR_ADDRESS_PINS;
    selectedMotor = MOTOR_NONE;
    motorRunning = 0;
}

int Motor_NumberFromKey(char key, uint8_t *motorNumber){
    uint8_t number;

    if(motorNumber == 0) return 0;

    switch(key){
        case '1': number = 0u;  break;
        case '2': number = 1u;  break;
        case '3': number = 2u;  break;
        case '4': number = 3u;  break;
        case '5': number = 4u;  break;
        case '6': number = 5u;  break;
        case '7': number = 6u;  break;
        case '8': number = 7u;  break;
        case '9': number = 8u;  break;
        case '*': number = 9u;  break;
        case '0': number = 10u; break;
        case '#': number = 11u; break;
        default: return 0;
    }

    *motorNumber = number;
    return 1;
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
    GPIOA->DOUTSET31_0 = Motor_AddressPins((uint8_t)(motorNumber + 1u));
    selectedMotor = motorNumber;
    return 1;
}

int Motor_Start(void){
    if(selectedMotor == MOTOR_NONE) return 0;

    // DOUT is held low; enabling PA0's driver asserts active-low INH.
    GPIOA->DOUTCLR31_0 = MOTOR_INH_PIN;
    GPIOA->DOESET31_0 = MOTOR_INH_PIN;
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

uint8_t Motor_Selected(void){
    return selectedMotor;
}

int Motor_IsRunning(void){
    return motorRunning;
}
