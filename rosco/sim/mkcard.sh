#!/bin/sh
# mkcard.sh card.img [files...] - make a 64MB test card: MBR + one FAT16 partition
set -e
img=$1; shift
rm -f "$img"; truncate -s 64M "$img"
printf 'label: dos\nstart=2048, type=6, bootable\n' | /usr/sbin/sfdisk -q "$img"
/usr/sbin/mkfs.vfat -F 16 -n ROSCO --offset 2048 "$img" $(( (64*1024*1024/512 - 2048) / 2 )) >/dev/null
[ $# -eq 0 ] || mcopy -i "$img@@1M" "$@" ::
