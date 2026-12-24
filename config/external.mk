include $(sort $(wildcard $(BR2_EXTERNAL_KOS_PATH)/package/*/*.mk))

# Q35 firmware needs iASL. Buildroot has already evaluated the U-Boot
# package rules by the time external.mk is included.
ifeq ($(BR2_x86_64)$(BR2_TARGET_UBOOT),yy)
UBOOT_DEPENDENCIES += host-acpica
$(UBOOT_TARGET_CONFIGURE): | host-acpica
endif

# Both names select the same board. Only the GNS3 profile adds packaging.
ifeq ($(notdir $(call qstrip,$(BR2_DEFCONFIG))),kos_gns3_x86_defconfig)
BR2_ROOTFS_POST_IMAGE_SCRIPT += $(BR2_EXTERNAL_KOS_PATH)/board/gns3/package.py
endif
