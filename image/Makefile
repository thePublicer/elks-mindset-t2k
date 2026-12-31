# Makefile for the ELKS images

ifndef TOPDIR
$(error TOPDIR is not defined, ELKS not configured yet)
endif

# for CONFIG_IMG_EXTRA_IMAGES
include $(TOPDIR)/.config

# MBR boot sector
HD_MBR_BOOT = $(TOPDIR)/bootblocks/mbr.bin

# Directory for final filesystem to be generated from
DESTDIR = $(TOPDIR)/target
export DESTDIR

TARGETS = image

ifdef CONFIG_IMG_EXTRA_IMAGES
TARGETS += images
endif

.PHONY: all clean

all: $(TARGETS)

image:
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/.config"

copy: copyminix

copyminix:
	$(MAKE) -f Make.image copyminix "CONFIG=$(TOPDIR)/.config"

copyfat:
	$(MAKE) -f Make.image copyfat "CONFIG=$(TOPDIR)/.config"

copyrom:
	$(MAKE) -f Make.image copyrom "CONFIG=$(TOPDIR)/.config"

compress:
	cd $(TOPDIR)/target/bin; ls | xargs -P $$(getconf _NPROCESSORS_ONLN) -n1 elks-compress

.NOTPARALLEL: images images-minix images-fat images-hd
images: images-minix images-fat images-hd

images-minix: fd360-minix fd720-minix fd1200-minix fd1440-minix fd2880-minix

images-fat: fd360-fat fd720-fat fd1200-fat fd1440-fat fd2880-fat

images-hd: hd32-minix hd32mbr-minix hd64-minix hd64mbr-minix hd32-fat hd32mbr-fat

fd360-minix:
	echo CONFIG_APPS_360K=y		> Config
	echo CONFIG_IMG_FD360=y		>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd360-minix
	rm Config

fd720-minix:
	echo CONFIG_APPS_720K=y		> Config
	echo CONFIG_IMG_FD720=y		>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd720-minix
	rm Config

fd1200-minix:
	echo CONFIG_APPS_1200K=y	> Config
	echo CONFIG_IMG_FD1200=y	>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd1200-minix
	rm Config

fd1440-minix:
	echo CONFIG_APPS_1440K=y	> Config
	echo CONFIG_IMG_FD1440=y	>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd1440-minix
	rm Config

fd2880-minix:
	echo CONFIG_APPS_2880K=y	> Config
	echo CONFIG_IMG_FD2880=y	>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd2880-minix
	rm Config

hd32-minix:
	echo CONFIG_APPS_HD=y   	> Config
	echo CONFIG_IMG_HD=y		>> Config
	echo CONFIG_IMG_BLOCKS=31752 >> Config
	echo CONFIG_IMG_SECT=63		>> Config
	echo CONFIG_IMG_HEAD=16		>> Config
	echo CONFIG_IMG_CYL=63		>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=hd32-minix
	rm Config

hd64-minix:
	echo CONFIG_APPS_HD=y   	> Config
	echo CONFIG_IMG_HD=y		>> Config
	echo CONFIG_IMG_BLOCKS=65535 >> Config
	echo CONFIG_IMG_SECT=63		>> Config
	echo CONFIG_IMG_HEAD=16		>> Config
	echo CONFIG_IMG_CYL=127		>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=hd64-minix
	rm Config

fd360-fat:
	echo CONFIG_APPS_360K=y		> Config
	echo CONFIG_IMG_FD360=y		>> Config
	echo CONFIG_IMG_FAT=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd360-fat
	rm Config

fd720-fat:
	echo CONFIG_APPS_720K=y		> Config
	echo CONFIG_IMG_FD720=y		>> Config
	echo CONFIG_IMG_FAT=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd720-fat
	rm Config

fd1200-fat:
	echo CONFIG_APPS_1200K=y	> Config
	echo CONFIG_IMG_FD1200=y	>> Config
	echo CONFIG_IMG_FAT=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd1200-fat
	rm Config

fd1440-fat:
	echo CONFIG_APPS_1440K=y	> Config
	echo CONFIG_IMG_FD1440=y	>> Config
	echo CONFIG_IMG_FAT=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	        >> Config < $(TOPDIR)/.config
	sed -n -e '/CONFIG_APPS_COMPRESS/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd1440-fat
	rm Config

# FAT16 image
fd2880-fat:
	echo CONFIG_APPS_2880K=y	> Config
	echo CONFIG_IMG_FD2880=y	>> Config
	echo CONFIG_IMG_FAT=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=fd2880-fat
	rm Config

# FAT32 image
hd32-fat:
	echo CONFIG_APPS_HD=y   	> Config
	echo CONFIG_IMG_HD=y		>> Config
	echo CONFIG_IMG_BLOCKS=31752 >> Config
	echo CONFIG_IMG_SECT=63		>> Config
	echo CONFIG_IMG_HEAD=16		>> Config
	echo CONFIG_IMG_CYL=63		>> Config
	echo CONFIG_IMG_FAT=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	sed -n -e '/CONFIG_TIME_/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=hd32-fat
	rm Config

# MBR images
hd32mbr-minix: hd32-minix
	dd if=/dev/zero bs=512 count=63 | cat - hd32-minix.img > hd32mbr-minix.img
	setboot hd32mbr-minix.img -P63,16,63 -Sm $(HD_MBR_BOOT)

hd64mbr-minix: hd64-minix
	dd if=/dev/zero bs=512 count=63 | cat - hd64-minix.img > hd64mbr-minix.img
	setboot hd64mbr-minix.img -P63,16,130 -Sm $(HD_MBR_BOOT)

hd32mbr-fat: hd32-fat
	dd if=/dev/zero bs=512 count=63 | cat - hd32-fat.img > hd32mbr-fat.img
	setboot hd32mbr-fat.img -P63,16,63 -Sf $(HD_MBR_BOOT)

# Mindset 10M SASI drive, 306 cylinders, 4 heads, 17 sectors (drive type 0)
# The partition leaves the last cylinder free, the BIOS keeps it for diagnostics
hd10mbr-mindset:
	echo CONFIG_APPS_HD=y   	> Config
	echo CONFIG_IMG_HD=y		>> Config
	echo CONFIG_IMG_BLOCKS=10361 >> Config
	echo CONFIG_IMG_SECT=17		>> Config
	echo CONFIG_IMG_HEAD=4		>> Config
	echo CONFIG_IMG_CYL=305		>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_IMG_DEV=y		>> Config
	echo CONFIG_IMG_BOOT=y		>> Config
	echo CONFIG_HW_MINDSET=y	>> Config
	sed -n -e '/CONFIG_TIME_/p' -e '/^CONFIG_CHAR_DEV_SND=/p'	>> Config < $(TOPDIR)/.config
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=hd10-mindset
	rm Config
	dd if=/dev/zero bs=512 count=17 | cat - hd10-mindset.img > hd10mbr-mindset.img
	dd if=/dev/zero bs=512 count=69 >> hd10mbr-mindset.img
	rm hd10-mindset.img
	setboot hd10mbr-mindset.img -P17,4,305 -Sm $(HD_MBR_BOOT)

# Second 360K disks with more programs for the Mindset, for drive B. The system mounts
# them on /usr: programs.img, and nanox-programs.img for the floppy with Nano-X
programs:
	$(MAKE) programs-disk
	$(MAKE) nanox-programs-disk

programs-disk:
	rm -rf Template
	mkdir -p Template/bin Template/etc Template/tmp
	$(MAKE) disk2 DISK2=programs DISK2_TAG=:pdisk

nanox-programs-disk:
	rm -rf Template
	mkdir -p Template/bin Template/etc Template/tmp
	cp $(TOPDIR)/elkscmd/rootfs_template/bin/net Template/bin
	cp $(TOPDIR)/elkscmd/rootfs_template/etc/net.cfg Template/etc
	$(MAKE) disk2 DISK2=nanox-programs DISK2_TAG=:ndisk

.PHONY: programs programs-disk nanox-programs-disk disk2

disk2:
	echo CONFIG_APP_TAGS=\"$(DISK2_TAG)\|\"	> Config
	echo CONFIG_IMG_FD360=y		>> Config
	echo CONFIG_IMG_MINIX=y		>> Config
	echo CONFIG_SYS_NO_BININIT=y	>> Config
	echo CONFIG_APPS_COMPRESS=y	>> Config
	echo CONFIG_HW_MINDSET=y	>> Config
	# 64 inodes are enough, and leave more room than the usual 128
	$(MAKE) -f Make.image "CONFIG=$(TOPDIR)/image/Config" NAME=$(DISK2) \
		TEMPLATE_DIR=$(TOPDIR)/image/Template MINIX_MKFSOPTS="-1 -n14 -i64 -s360"
	setboot $(DISK2).img -B9,2,40 $(TOPDIR)/bootblocks/minix.bin
	rm -rf Config Template

# Clean target

clean:
	-rm -rf $(DESTDIR)
	-rm -f *.img *.bin *.wsc
