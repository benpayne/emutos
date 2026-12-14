/*
 * spi_mfp.S - SD card SPI, bit-banged on the GPIOs of a MC68901 MFP
 *
 * For rosco_m68k revision 1.x. SPI mode 0. The bit timing follows the
 * rosco_m68k firmware's mfp_gpio_spi.h (Copyright (c) 2020 Xark, MIT License).
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include "asmdefs.h"

#if CONF_WITH_SPI_MFP

#define MFP_GPDR        (CONF_MFP_BASE+1)

#define SPI_CS_B        2       // GPIO1, output
#define SPI_SCK_B       3       // GPIO2, output
#define SPI_COPI_B      4       // GPIO3, output
#define SPI_CIPO_B      5       // GPIO4, input

        .globl  _spi_clock_ident
        .globl  _spi_clock_sd
        .globl  _spi_clock_mmc
        .globl  _spi_cs_assert
        .globl  _spi_cs_unassert
        .globl  _spi_initialise
        .globl  _spi_recv_byte
        .globl  _spi_send_byte

        .text

// The pin directions are set by early_init_mfp() in bios.c
_spi_initialise:
_spi_cs_unassert:
        bset.b  #SPI_CS_B,MFP_GPDR
// We always run as fast as the CPU can, so there is no clock to select
_spi_clock_ident:
_spi_clock_sd:
_spi_clock_mmc:
        rts

_spi_cs_assert:
        bclr.b  #SPI_CS_B,MFP_GPDR
        rts

// void spi_send_byte(UBYTE input)
_spi_send_byte:
        move.b  5(sp),d0                // d0 = byte to send
        movem.l d2-d3,-(sp)
        lea     MFP_GPDR,a0
        move.b  (a0),d1                 // d1 = SCK lo, COPI lo
        andi.b  #~((1<<SPI_SCK_B)|(1<<SPI_COPI_B)),d1
        moveq   #(1<<SPI_COPI_B),d3
        .rept   8
        add.b   d0,d0                   // next bit, MSB first, to carry
        scs     d2
        and.b   d3,d2
        or.b    d1,d2
        move.b  d2,(a0)                 // SCK lo, COPI valid
        bset.b  #SPI_SCK_B,(a0)         // SCK hi: card samples COPI
        .endr
        movem.l (sp)+,d2-d3
        rts

// UBYTE spi_recv_byte(void)
_spi_recv_byte:
        movem.l d2-d3,-(sp)
        lea     MFP_GPDR,a0
        move.b  (a0),d1                 // d1 = SCK lo; COPI must idle high
        ori.b   #(1<<SPI_COPI_B),d1
        andi.b  #~(1<<SPI_SCK_B),d1
        move.b  d1,d2                   // d2 = SCK hi
        ori.b   #(1<<SPI_SCK_B),d2
        moveq   #0,d0
        .rept   8
        add.b   d0,d0
        move.b  d1,(a0)                 // SCK lo: card shifts out next bit
        move.b  d2,(a0)                 // SCK hi
        btst.b  #SPI_CIPO_B,(a0)
        sne     d3
        sub.b   d3,d0                   // add 0 or 1
        .endr
        movem.l (sp)+,d2-d3
        rts

#endif /* CONF_WITH_SPI_MFP */
