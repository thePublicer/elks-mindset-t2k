#!/usr/bin/env bash
#
# Run ELKS on the Mindset_Rust emulator (Mindset M1001 or Mindset II)
#
# Usage: ./mindset.sh [emulator options]
#   e.g. ./mindset.sh --scale 2
#        ./mindset.sh --headless --frames 3600 --screenshot elks.png
#
# Environment:
#   MINDSET      emulator binary
#   MINDSET_ROM  system ROM, boot.rom (M1001) or mindset2.rom (Mindset II)
#   IMAGE        floppy image, empty for none (to start from a hard disk)
#   IMAGE_B      second floppy image for drive B, such as image/programs.img
#
# Writes to the floppy are lost on exit unless --save-disks is given.

TOPDIR="$(cd "$(dirname "$0")" && pwd)"
MINDSET="${MINDSET:-$TOPDIR/../Mindset_Rust/target/release/mindset}"
MINDSET_ROM="${MINDSET_ROM:-$TOPDIR/../Mindset_MiSTer/secret/boot.rom}"
IMAGE="${IMAGE-$TOPDIR/image/fd360.img}"

for f in "$MINDSET" "$MINDSET_ROM" ${IMAGE:+"$IMAGE"} ${IMAGE_B:+"$IMAGE_B"}; do
	if [ ! -f "$f" ]; then
		echo "$0: $f not found, see the environment variables in this script" >&2
		exit 1
	fi
done

exec "$MINDSET" --bios "$MINDSET_ROM" ${IMAGE:+--floppy-a "$IMAGE"} \
	${IMAGE_B:+--floppy-b "$IMAGE_B"} "$@"
