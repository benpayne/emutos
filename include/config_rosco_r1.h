/*
 * rosco_m68k revision 1.x (MC68010 + MC68901 MFP, 1MB RAM)
 *
 * EmuTOS is loaded into the top of onboard RAM by a small stub (see
 * rosco/stub.S) which the rosco firmware starts from /ROSCODE1.BIN.
 */
#ifdef MACHINE_ROSCO_R1

/* EmuTOS text lives from here to the end of the 1MB of onboard RAM;
 * everything below is ST-RAM. Also used by emutos.ld and rosco/stub.S.
 */
#define ROSCO_R1_OS_BASE 0xDC000
#define ROSCO_R1_RAM_END 0x100000

#define CONF_ATARI_HARDWARE 0
#define CONF_WITH_ADVANCED_CPU 1
#define CONF_WITH_APOLLO_68080 0
#define CONF_WITH_CACHE_CONTROL 0
#define CONF_WITH_BUS_ERROR 1
#define CONF_WITH_RESET 0

#define CONF_STRAM_SIZE ROSCO_R1_OS_BASE
#define CONF_WITH_ALT_RAM 0
#define CONF_WITH_MEMORY_TEST 0

/* The MFP is at odd addresses from 0xF80001, clocked at 3.6864 MHz */
#define CONF_WITH_MFP 1
#define CONF_WITH_MFP_RS232 1
#define CONF_WITH_EARLY_MFP 1
#define CONF_WITH_MFP_3_6864MHZ 1
#define CONF_MFP_BASE 0x00F80000

/* 9600 is the fastest standard rate available from a 3.6864 MHz MFP clock */
#define DEFAULT_BAUDRATE B9600

/* SD card is bit-banged on the MFP GPIOs: see bios/spi_mfp.S */
#define CONF_WITH_SDMMC 1
#define CONF_WITH_SPI_MFP 1

#define CONF_SERIAL_CONSOLE 1
#define CONF_SERIAL_CONSOLE_ANSI 1
#define CONF_SERIAL_CONSOLE_POLLING_MODE 1
#define RS232_DEBUG_PRINT 1

/* Console output goes to a Xosera card instead, if one is fitted */
#define CONF_WITH_XOSERA_V027 1

#define ALWAYS_SHOW_INITINFO 1
#define USE_STOP_INSN_TO_FREE_HOST_CPU 0
#define DETECT_NATIVE_FEATURES 0

#endif
