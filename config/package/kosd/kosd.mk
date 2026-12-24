################################################################################
#
# kosd
#
################################################################################

KOSD_VERSION = 0.1.0-dev
KOSD_SITE = $(abspath $(BR2_EXTERNAL_KOS_PATH)/../src/kosd)
KOSD_SITE_METHOD = local
KOSD_LICENSE = MIT
KOSD_LICENSE_FILES = LICENSE
KOSD_DEPENDENCIES = finit libuev jansson dtc zlib openssh

define KOSD_BUILD_CMDS
	$(TARGET_MAKE_ENV) $(MAKE) $(TARGET_CONFIGURE_OPTS) -C $(@D)
endef

define KOSD_INSTALL_TARGET_CMDS
	$(foreach name,kos-init kosd kos-status,\
		$(INSTALL) -D -m 0755 $(@D)/$(name) $(TARGET_DIR)/usr/sbin/$(name)$(sep))
	$(INSTALL) -D -m 0644 $(@D)/kosd.conf $(TARGET_DIR)/etc/finit.d/kosd.conf
endef

$(eval $(generic-package))
