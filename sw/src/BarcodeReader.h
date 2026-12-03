#ifndef BARCODE_READER_H
#define BARCODE_READER_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define BARCODE_MAX_LENGTH 64U // Payload characters excluding final '\0'

typedef enum {
    BARCODE_NONE = 0,
    BARCODE_READY,
    BARCODE_INVALID,
    BARCODE_BUFFER_SMALL,
    BARCODE_RX_OVERFLOW
} BarcodeResult;

/* 
 * PA8=UART1_TX, PA9=UART1_RX; 8 data bits, no parity, 1 stop bit
 * Exclusively owns UART1 and UART1_IRQHandler
 * Returns false for invalid clock/baud/divisors, leaving prior config intact
*/
bool BarcodeReader_Init(uint32_t uartClockHz, uint32_t baud);

/* 
 * Foreground-only, nonblocking: consume at most one RX queue's worth of bytes
 * Accept printable ASCII ended by CR, LF, CRLF, or a 20 ms idle gap; ignores empty lines
*/
BarcodeResult BarcodeReader_Read(char *dst, size_t capacity);

/*
 * Call every 1 ms (e.g. from a timer ISR). A scan with no CR/LF terminator
 * is completed once the line has been idle for 20 ms. Without the tick,
 * only CR/LF-terminated scans complete.
*/
void BarcodeReader_Tick1ms(void);

// Queue/overflow query, without consuming bytes
bool BarcodeReader_HasPendingInput(void);

/*
 * Optional scanner command transport: enqueue one byte into hardware TX FIFO
 * if space exists, otherwise return false immediately
*/
bool BarcodeReader_TryWriteByte(uint8_t byte);

void UART1_IRQHandler(void);
#endif