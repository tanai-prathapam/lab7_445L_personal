#ifndef SLAVE_SD_FILES_H
#define SLAVE_SD_FILES_H


#include "ff.h"

// Mount after initializing SPI1. Use from the slave foreground only.
FRESULT SlaveSd_Mount(void);

// Read up to capacity bytes from the start of a named file and close it.
// A successful short read reached EOF. The buffer is raw bytes.
FRESULT SD_Read(const char *filename, void *buffer, UINT capacity,
                UINT *bytesRead);

// Create or replace the contents of a named file and close it.
// A failed write can leave partial contents. Check the result and byte count.
FRESULT SD_Write(const char *filename, const void *data, UINT length,
                 UINT *bytesWritten);

// Append data to a file, creating it if needed. Closes the file before returning.
// bytesWritten receives the accepted byte count, which can be short on failure.
// Check the result and byte count before treating the record as saved.
FRESULT SlaveSd_Append(const char *filename, const void *data, UINT length,
                       UINT *bytesWritten);

#endif
