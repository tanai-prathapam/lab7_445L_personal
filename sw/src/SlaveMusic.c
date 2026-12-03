#include "Lab7.h"

#if DEBUG_MODE == 1 || DEBUG_MODE == 7
#include <stdbool.h>
#include <stddef.h>
#include <ti/devices/msp/msp.h>
#include "../inc/Clock.h"
#include "SlaveMusic.h"

enum {
    AUDIO_SAMPLE_RATE = 8000,
    AUDIO_BUFFER_BYTES = 4096,
    AUDIO_BUFFER_MASK = AUDIO_BUFFER_BYTES - 1,
    AUDIO_READ_BYTES = 1024,
    PWM_CARRIER_HZ = 64000
};

static FIL MusicFile;
static bool MusicFileOpen;
static volatile bool PlaybackRunning;
static uint8_t AudioBuffer[AUDIO_BUFFER_BYTES];
static volatile uint32_t AudioRead;
static volatile uint32_t AudioWrite;
static volatile bool AudioAtEof;
volatile FRESULT SlaveMusic_Result;
volatile uint32_t SlaveMusic_SamplesPlayed;
volatile uint8_t SlaveMusic_Finished;
static bool PwmConnected;
static uint32_t PwmLoad;
static uint32_t MaxHighTicks;

#define SPEAKER_PIN (1u << 15)
#define SPEAKER_GPIO_MUX 0x81u
#define SPEAKER_PWM_MUX (0x80u | IOMUX_PINCM37_PF_TIMA1_CCP0)
volatile uint32_t SlaveMusic_Underruns;

static void SilenceSpeaker(void) {
    IOMUX->SECCFG.PINCM[IOMUX_PINCM37] = SPEAKER_GPIO_MUX;
    PwmConnected = false;
}

static void InitPwm(uint32_t period) {
    GPIOA->DOUTCLR31_0 = SPEAKER_PIN;
    GPIOA->DOESET31_0 = SPEAKER_PIN;
    SilenceSpeaker();

    PwmLoad = period - 1u;
    MaxHighTicks = period / 4u;  // Limit MOSFET on-time to roughly 25%.
    TIMA1->GPRCM.RSTCTL = GPTIMER_RSTCTL_KEY_UNLOCK_W |
                           GPTIMER_RSTCTL_RESETSTKYCLR_CLR |
                           GPTIMER_RSTCTL_RESETASSERT_ASSERT;
    TIMA1->GPRCM.PWREN = GPTIMER_PWREN_KEY_UNLOCK_W | GPTIMER_PWREN_ENABLE_ENABLE;
    Clock_Delay1ms(1);
    TIMA1->CLKSEL = GPTIMER_CLKSEL_BUSCLK_SEL_ENABLE;
    TIMA1->CLKDIV = 0;
    TIMA1->COMMONREGS.CPS = 0;
    TIMA1->COMMONREGS.CCLKCTL = GPTIMER_CCLKCTL_CLKEN_ENABLED;
    TIMA1->COMMONREGS.CCPD = GPTIMER_CCPD_C0CCP0_OUTPUT;
    TIMA1->PDBGCTL = GPTIMER_PDBGCTL_FREE_RUN;
    TIMA1->COUNTERREGS.LOAD = PwmLoad;
    TIMA1->COUNTERREGS.CC_01[0] = PwmLoad - 1u;
    TIMA1->COUNTERREGS.CCCTL_01[0] = GPTIMER_CCCTL_01_CCUPD_ZERO_EVT;
    TIMA1->COUNTERREGS.OCTL_01[0] = GPTIMER_OCTL_01_CCPO_FUNCVAL;
    TIMA1->COUNTERREGS.CCACT_01[0] = GPTIMER_CCACT_01_LACT_CCP_HIGH |
                                      GPTIMER_CCACT_01_CDACT_CCP_LOW;
    TIMA1->COUNTERREGS.CTRCTL = GPTIMER_CTRCTL_CM_DOWN |
                                GPTIMER_CTRCTL_REPEAT_REPEAT_1 |
                                GPTIMER_CTRCTL_EN_ENABLED;
}

static void RefillMusic(bool prefill) {
    if (!MusicFileOpen) {
        return;
    }
    uint32_t write = AudioWrite;
    uint32_t available = (AudioRead - write - 1u) & AUDIO_BUFFER_MASK;
    uint32_t contiguous = AUDIO_BUFFER_BYTES - write;
    uint32_t request = available < contiguous ? available : contiguous;
    if (!prefill && request < AUDIO_READ_BYTES && request < contiguous) {
        return;  // Prefer large reads and handle the tail at the ring wrap.
    }
    if (request == 0) {
        return;
    }
    if (request > AUDIO_READ_BYTES) {
        request = AUDIO_READ_BYTES;
    }

    UINT got;
    FRESULT result = f_read(&MusicFile, &AudioBuffer[write], request, &got);
    if (result == FR_OK) {
        __DMB();  // Publish bytes to SysTick after the buffer is filled.
        AudioWrite = (write + got) & AUDIO_BUFFER_MASK;
    }
    if (result != FR_OK || f_tell(&MusicFile) == f_size(&MusicFile)) {
        FRESULT closeResult = f_close(&MusicFile);
        SlaveMusic_Result = result != FR_OK ? result : closeResult;
        MusicFileOpen = false;
        AudioAtEof = true;
    }
}

void SlaveMusic_Service(void) {
    RefillMusic(false);
}

FRESULT SlaveMusic_Stop(void) {
    uint32_t saved = __get_PRIMASK();
    __disable_irq();
    if (PlaybackRunning) {
        SysTick->CTRL = 0;
        SCB->ICSR = SCB_ICSR_PENDSTCLR_Msk;
        SilenceSpeaker();
        TIMA1->COUNTERREGS.CTRCTL = 0;
        PlaybackRunning = false;
    }
    SlaveMusic_Finished = 0;
    __set_PRIMASK(saved);

    if (!MusicFileOpen) {
        return FR_OK;
    }
    MusicFileOpen = false;
    return f_close(&MusicFile);
}

FRESULT SlaveMusic_Start(const char *filename, uint32_t cpuHz) {
    uint32_t cycles = cpuHz / AUDIO_SAMPLE_RATE;
    uint32_t carrierPeriod = cpuHz / PWM_CARRIER_HZ;
    if (filename == NULL || carrierPeriod < 8u || carrierPeriod > 65536u ||
        cycles == 0 || cycles > 0x01000000u || MusicFileOpen ||
        (SysTick->CTRL & 1u) != 0) {
        return FR_INVALID_PARAMETER;
    }
    AudioRead = 0;
    AudioWrite = 0;
    AudioAtEof = false;
    SlaveMusic_Underruns = 0;
    SlaveMusic_SamplesPlayed = 0;
    SlaveMusic_Finished = 0;

    SlaveMusic_Result = f_open(&MusicFile, filename, FA_READ);
    if (SlaveMusic_Result != FR_OK) {
        return SlaveMusic_Result;
    }
    MusicFileOpen = true;
    for (unsigned i = 0; i < AUDIO_BUFFER_BYTES / AUDIO_READ_BYTES; ++i) {
        RefillMusic(true);
    }
    if (SlaveMusic_Result != FR_OK) {
        return SlaveMusic_Result;
    }
    if (AudioWrite == 0) {
        SlaveMusic_Result = FR_INVALID_OBJECT;  // Empty audio file.
        return SlaveMusic_Result;
    }

    InitPwm(carrierPeriod);
    SysTick->LOAD = cycles - 1u;
    SysTick->VAL = 0;
    PlaybackRunning = true;
    SysTick->CTRL = 7u;  // CPU clock, interrupt, enable.
    return FR_OK;
}

void SysTick_Handler(void) {
    if (!PlaybackRunning) return;
    uint32_t read = AudioRead;
    if (read == AudioWrite) {
        if (PwmConnected) SilenceSpeaker();
        if (AudioAtEof) {
            SysTick->CTRL = 0;
            TIMA1->COUNTERREGS.CTRCTL = 0;
            PlaybackRunning = false;
            SlaveMusic_Finished = 1;
        } else {
            ++SlaveMusic_Underruns;
        }
        return;
    }
    __DMB();
    uint32_t highTicks = 1u + (((uint32_t)AudioBuffer[read] * MaxHighTicks) >> 8);
    TIMA1->COUNTERREGS.CC_01[0] = PwmLoad - highTicks;
    if (!PwmConnected) {
        IOMUX->SECCFG.PINCM[IOMUX_PINCM37] = SPEAKER_PWM_MUX;
        PwmConnected = true;
    }
    ++SlaveMusic_SamplesPlayed;
    __DMB();  // Release the slot after consuming the sample.
    AudioRead = (read + 1u) & AUDIO_BUFFER_MASK;
}

#endif
