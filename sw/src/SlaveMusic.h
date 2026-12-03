#ifndef SLAVE_MUSIC_H
#define SLAVE_MUSIC_H

#include <stdint.h>
#include "ff.h"

// Slave foreground. Mount the SD card before starting playback.
FRESULT SlaveMusic_Start(const char *filename, uint32_t cpuHz);
void SlaveMusic_Service(void);

// Stop the current cue and close its file before starting a new one.
FRESULT SlaveMusic_Stop(void);

extern volatile FRESULT SlaveMusic_Result;
extern volatile uint32_t SlaveMusic_SamplesPlayed;
extern volatile uint32_t SlaveMusic_Underruns;
extern volatile uint8_t SlaveMusic_Finished;

#endif
