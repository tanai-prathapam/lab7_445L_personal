#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <ti/devices/msp/msp.h>
#include "../inc/Clock.h"
#include "../inc/SPI.h"
#include "ff.h"
#include "diskio.h"

#if !ECE445L_Lab6
#error Select the Port A PCB pin map in SPI.h before building the slave SD driver.
#endif
#if defined(SPI1_HAS_SD_CARD) && SPI1_HAS_SD_CARD

enum {
    SD_OK = 0,
    SD_CMD0_FAILED = 1,
    SD_CMD8_FAILED = 2,
    SD_INIT_FAILED = 3,
    SD_OCR_FAILED = 4,
    SD_READ_FAILED = 5,
    SD_WRITE_FAILED = 6,
    SD_BLOCK_SIZE_FAILED = 7,
    SD_SPI_TIMEOUT = 8
};

volatile uint32_t SlaveSdDiskResult;
volatile uint32_t SlaveSdOcr;
volatile uint8_t SlaveSdLastCommand;
volatile uint8_t SlaveSdLastR1;
volatile uint8_t SlaveSdDataToken;

static bool SpiTimedOut;
static bool CardReady;
static bool CardBlockAddressed;
enum { SD_SECTOR_SIZE = 512 };

static uint8_t Transfer(uint8_t byte) {
    if (SpiTimedOut) {
        return 0xFF;
    }
    SPI1->TXDATA = byte;
    for (uint32_t remaining = 100000; remaining != 0; --remaining) {
        if ((SPI1->STAT & 0x14u) == 0) {  // Idle with a byte in the RX FIFO.
            return (uint8_t)SPI1->RXDATA;
        }
    }
    SpiTimedOut = true;
    return 0xFF;
}

static void DeselectCard(void) {
    SDC_CS_HIGH();
    Transfer(0xFF);  // Give the card clocks to release MISO.
}

// Starts a command and leaves the card selected for its trailing data.
static uint8_t Command(uint8_t command, uint32_t argument, uint8_t crc) {
    DeselectCard();
    SDC_CS_LOW();
    Transfer(0xFF);
    SlaveSdLastCommand = command;
    Transfer(0x40u | command);
    Transfer((uint8_t)(argument >> 24));
    Transfer((uint8_t)(argument >> 16));
    Transfer((uint8_t)(argument >> 8));
    Transfer((uint8_t)argument);
    Transfer(crc);

    uint8_t response = 0xFF;
    for (unsigned i = 0; i < 8; ++i) {
        response = Transfer(0xFF);
        if ((response & 0x80u) == 0) {
            break;
        }
    }
    SlaveSdLastR1 = response;
    return response;
}

static uint32_t InitCard(void) {
    Clock_Delay1ms(10);
    for (unsigned i = 0; i < 10; ++i) {
        Transfer(0xFF);  // 80 startup clocks with both devices deselected.
    }

    uint8_t response = 0xFF;
    for (unsigned i = 0; i < 10; ++i) {
        response = Command(0, 0, 0x95);
        if (response == 0x01) {
            break;
        }
        Clock_Delay1ms(10);
    }
    if (response != 0x01) {
        return SD_CMD0_FAILED;
    }

    if (Command(8, 0x1AA, 0x87) != 0x01) {
        return SD_CMD8_FAILED;
    }
    Transfer(0xFF);
    Transfer(0xFF);
    uint8_t voltage = Transfer(0xFF);
    uint8_t checkPattern = Transfer(0xFF);
    if ((voltage & 0x0Fu) != 1 || checkPattern != 0xAA) {
        return SD_CMD8_FAILED;
    }

    for (unsigned i = 0; i < 120; ++i) {
        if (Command(55, 0, 0x01) > 0x01) {
            return SD_INIT_FAILED;
        }
        response = Command(41, 0x40000000u, 0x01);
        if (response == 0) {
            break;
        }
        if (response != 0x01) {
            return SD_INIT_FAILED;
        }
        Clock_Delay1ms(10);
    }
    if (response != 0) {
        return SD_INIT_FAILED;
    }

    if (Command(58, 0, 0x01) != 0) {
        return SD_OCR_FAILED;
    }
    uint32_t ocr = 0;
    for (unsigned i = 0; i < 4; ++i) {
        ocr = (ocr << 8) | Transfer(0xFF);
    }
    SlaveSdOcr = ocr;
    if ((ocr & 0x80000000u) == 0) {
        return SD_OCR_FAILED;
    }

    CardBlockAddressed = (ocr & 0x40000000u) != 0;
    if (!CardBlockAddressed && Command(16, SD_SECTOR_SIZE, 0x01) != 0) {
        return SD_BLOCK_SIZE_FAILED;
    }
    return SD_OK;
}

static uint8_t WaitForToken(uint32_t maxBytes) {
    uint8_t token = 0xFF;
    while (maxBytes-- != 0 && !SpiTimedOut) {
        token = Transfer(0xFF);
        if (token != 0xFF) {
            break;
        }
    }
    SlaveSdDataToken = token;
    return token;
}

// FatFs uses sector numbers. Standard-capacity cards use byte offsets.
static uint32_t CardAddress(uint32_t lba) {
    return CardBlockAddressed ? lba : lba * SD_SECTOR_SIZE;
}

static bool ReadBlock(uint32_t lba, BYTE *buffer) {
    if (Command(17, CardAddress(lba), 0x01) != 0 || WaitForToken(400000) != 0xFE) {
        return false;
    }
    for (unsigned i = 0; i < SD_SECTOR_SIZE; ++i) {
        buffer[i] = Transfer(0xFF);
    }
    Transfer(0xFF);  // Consume both data CRC bytes.
    Transfer(0xFF);
    return !SpiTimedOut;
}

static bool WriteBlock(uint32_t lba, const BYTE *buffer) {
    if (Command(24, CardAddress(lba), 0x01) != 0) {
        return false;
    }
    Transfer(0xFF);
    Transfer(0xFE);
    for (unsigned i = 0; i < SD_SECTOR_SIZE; ++i) {
        Transfer(buffer[i]);
    }
    Transfer(0xFF);  // Data CRC bytes, ignored with SPI CRC disabled.
    Transfer(0xFF);
    if ((WaitForToken(16) & 0x1Fu) != 0x05) {
        return false;
    }

    // Clock one byte to start programming before polling for completion.
    Transfer(0xFF);
    for (uint32_t i = 0; i < 800000 && !SpiTimedOut; ++i) {
        if (Transfer(0xFF) == 0xFF && !SpiTimedOut) {
            uint8_t r1 = Command(13, 0, 0x01);
            uint8_t status = Transfer(0xFF);
            return r1 == 0 && status == 0;
        }
    }
    return false;
}

static void SetDivider(uint32_t divider) {
    // The caller owns SPI1 and has no frame in flight.
    uint32_t control = SPI1->CTL1;
    SPI1->CTL1 = control & ~1u;
    SPI1->CLKCTL = divider;
    SPI1->CTL1 = control;
}

DSTATUS disk_initialize(BYTE drive) {
    if (drive != 0) {
        return STA_NOINIT;
    }
    if (CardReady) {
        return 0;
    }

    SpiTimedOut = false;
    CardBlockAddressed = false;
    SlaveSdOcr = 0;
    SlaveSdLastCommand = 0xFF;
    SlaveSdLastR1 = 0xFF;
    SlaveSdDataToken = 0xFF;
    TFT_CS_HIGH();
    SDC_CS_HIGH();
    uint32_t normalDivider = SPI1->CLKCTL;
    // SPI1_Init selects undivided SYSCLK. Round up to stay at or below 400 kHz.
    SetDivider((Clock_Freq() + 799999u) / 800000u - 1u);
    uint32_t result = InitCard();
    DeselectCard();
    SetDivider(normalDivider);

    SlaveSdDiskResult = SpiTimedOut ? SD_SPI_TIMEOUT : result;
    CardReady = SlaveSdDiskResult == SD_OK;
    return CardReady ? 0 : STA_NOINIT;
}

DSTATUS disk_status(BYTE drive) {
    return drive == 0 && CardReady ? 0 : STA_NOINIT;
}

static DRESULT EndTransfer(bool success, uint32_t error) {
    DeselectCard();
    SlaveSdDiskResult = SpiTimedOut ? SD_SPI_TIMEOUT : (success ? SD_OK : error);
    if (SlaveSdDiskResult != SD_OK) {
        CardReady = false;
        return RES_ERROR;
    }
    return RES_OK;
}

DRESULT disk_read(BYTE drive, BYTE *buffer, LBA_t sector, UINT count) {
    if (drive != 0 || buffer == NULL || count == 0 ||
        (count - 1u) > UINT32_MAX - sector) {
        return RES_PARERR;
    }
    if (!CardReady) {
        return RES_NOTRDY;
    }
    // The range above ensures the last sector can be calculated first.
    if (!CardBlockAddressed && sector + (count - 1u) > UINT32_MAX / SD_SECTOR_SIZE) {
        return RES_PARERR;
    }
    TFT_CS_HIGH();
    for (UINT i = 0; i < count; ++i) {
        if (!ReadBlock(sector + i, buffer)) {
            return EndTransfer(false, SD_READ_FAILED);
        }
        buffer += SD_SECTOR_SIZE;
    }
    return EndTransfer(true, SD_READ_FAILED);
}

DRESULT disk_write(BYTE drive, const BYTE *buffer, LBA_t sector, UINT count) {
    if (drive != 0 || buffer == NULL || count == 0 ||
        (count - 1u) > UINT32_MAX - sector) {
        return RES_PARERR;
    }
    if (!CardReady) {
        return RES_NOTRDY;
    }
    // The range above ensures the last sector can be calculated first.
    if (!CardBlockAddressed && sector + (count - 1u) > UINT32_MAX / SD_SECTOR_SIZE) {
        return RES_PARERR;
    }
    TFT_CS_HIGH();
    for (UINT i = 0; i < count; ++i) {
        if (!WriteBlock(sector + i, buffer)) {
            return EndTransfer(false, SD_WRITE_FAILED);
        }
        buffer += SD_SECTOR_SIZE;
    }
    return EndTransfer(true, SD_WRITE_FAILED);
}

DRESULT disk_ioctl(BYTE drive, BYTE command, void *buffer) {
    if (drive != 0) {
        return RES_PARERR;
    }
    if (!CardReady) {
        return RES_NOTRDY;
    }
    switch (command) {
    case CTRL_SYNC:
        // Each disk_write already waits for the card and checks its status.
        return RES_OK;
    case GET_SECTOR_SIZE:
        if (buffer == NULL) {
            return RES_PARERR;
        }
        *(WORD *)buffer = SD_SECTOR_SIZE;
        return RES_OK;
    default:
        // This build does not format or repartition the card.
        return RES_PARERR;
    }
}
#endif