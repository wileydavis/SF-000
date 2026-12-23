// The Mini J fader module, rev A, for the Pico SDK. (Every pin: main.cpp)
#ifndef _BOARDS_MINIJ_H
#define _BOARDS_MINIJ_H
// pico_cmake_set PICO_PLATFORM=rp2350
#define PICO_RP2350A 0
#define PICO_BOOT_STAGE2_CHOOSE_W25Q080 1
#ifndef PICO_FLASH_SPI_CLKDIV
#define PICO_FLASH_SPI_CLKDIV 2
#endif
// pico_cmake_set_default PICO_FLASH_SIZE_BYTES = (16 * 1024 * 1024)
#ifndef PICO_FLASH_SIZE_BYTES
#define PICO_FLASH_SIZE_BYTES (16 * 1024 * 1024)
#endif
#define PICO_XOSC_STARTUP_DELAY_MULTIPLIER 64
#endif
