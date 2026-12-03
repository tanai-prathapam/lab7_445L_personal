#include <stddef.h>
#include "SlaveSdFiles.h"

static FATFS Volume;
static FIL File;

FRESULT SlaveSd_Mount(void) {
    return f_mount(&Volume, "", 1);
}

FRESULT SD_Read(const char *filename, void *buffer, UINT capacity,
                UINT *bytesRead) {
    if (bytesRead == NULL) {
        return FR_INVALID_PARAMETER;
    }
    *bytesRead = 0;
    if (filename == NULL || (capacity != 0 && buffer == NULL)) {
        return FR_INVALID_PARAMETER;
    }

    FRESULT result = f_open(&File, filename, FA_READ);
    if (result != FR_OK) {
        return result;
    }
    if (capacity != 0) {
        result = f_read(&File, buffer, capacity, bytesRead);
    }
    FRESULT closeResult = f_close(&File);
    return result != FR_OK ? result : closeResult;
}

static FRESULT WriteFile(const char *filename, const void *data, UINT length,
                         UINT *bytesWritten, BYTE mode) {
    if (bytesWritten == NULL) {
        return FR_INVALID_PARAMETER;
    }
    *bytesWritten = 0;
    if (filename == NULL || (length != 0 && data == NULL)) {
        return FR_INVALID_PARAMETER;
    }

    FRESULT result = f_open(&File, filename, FA_WRITE | mode);
    if (result != FR_OK) {
        return result;
    }

    if (length != 0) {
        result = f_write(&File, data, length, bytesWritten);
        if (result == FR_OK && *bytesWritten != length) {
            result = FR_DENIED;  // The file could not grow by the requested amount.
        }
    }
    FRESULT closeResult = f_close(&File);
    return result != FR_OK ? result : closeResult;
}

FRESULT SD_Write(const char *filename, const void *data, UINT length,
                 UINT *bytesWritten) {
    return WriteFile(filename, data, length, bytesWritten, FA_CREATE_ALWAYS);
}

FRESULT SlaveSd_Append(const char *filename, const void *data, UINT length,
                       UINT *bytesWritten) {
    return WriteFile(filename, data, length, bytesWritten, FA_OPEN_APPEND);
}

int IsFirstTimeID(char ID) {
    //TODO Jonathan, check if ID is already in the SD card
    return 0;
}

int StoreID(char barcode) {
    //TODO Jonathan, store ID successfully to SD card
    return 1;
}

int IsAdminID(char barcode) {
    return (barcode == ALEENA || barcode == JONATHAN || barcode == EGAN || barcode == TANAI);
}
