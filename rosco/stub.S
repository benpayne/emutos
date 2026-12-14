/*
 * stub.S - starts EmuTOS from the rosco_m68k firmware's program loader
 *
 * The firmware loads /ROSCODE1.BIN (this stub, followed by emutos.img) at
 * 0x40000 and jumps to it in supervisor mode. We copy EmuTOS to the top of
 * RAM, where it was linked to run, and start it. Position independent, so it
 * also works from a menu program which loads elsewhere below the OS.
 */
#include "../include/config_rosco_r1.h"

        .text
        move.w  #0x2700,sr
        clr.l   0x420.w             // memvalid: make this a cold boot...
        clr.l   0x426.w             // resvalid: ...with no reset handler

        lea     payload(pc),a0
        lea     ROSCO_R1_OS_BASE,a1
        move.l  #(payload_end-payload+3)/4,d0
copy:   move.l  (a0)+,(a1)+
        subq.l  #1,d0
        bne.s   copy
        jmp     ROSCO_R1_OS_BASE

        .even
payload:
        .incbin "emutos.img"
payload_end:
        .even
        .if (payload_end-payload) > (ROSCO_R1_RAM_END-ROSCO_R1_OS_BASE)
        .error "EmuTOS image is too big: lower ROSCO_R1_OS_BASE"
        .endif
