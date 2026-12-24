# KOS entry point. Keep configuration, host tools and images out of Buildroot.
ROOT := $(CURDIR)
O ?= $(ROOT)/output
BR2_DL_DIR ?= $(ROOT)/dl
DEFCONFIG ?= kos_x86_64_defconfig
BR = $(MAKE) -C $(ROOT)/buildroot_src O="$(abspath $(O))" \
	BR2_EXTERNAL="$(ROOT)/config" BR2_DL_DIR="$(abspath $(BR2_DL_DIR))"

.DEFAULT_GOAL := all
.NOTPARALLEL:
.PHONY: all defconfig
all:
	+@if test ! -f "$(abspath $(O))/.config"; then $(BR) $(DEFCONFIG); fi
	+$(BR) all

defconfig:
	+$(BR) $(DEFCONFIG)

# Forward Buildroot targets such as menuconfig, kosd-rebuild, and clean.
%:
	+$(BR) $@

# Reuse an existing pair of images without regenerating the GPT or data UUID.
.PHONY: gns3-package
gns3-package:
	config/board/gns3/package.py "$(abspath $(O))/images"
