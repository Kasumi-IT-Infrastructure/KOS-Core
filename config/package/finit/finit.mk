################################################################################
#
# finit
#
################################################################################

FINIT_VERSION = 4.17
FINIT_SITE = https://github.com/finit-project/finit/releases/download/$(FINIT_VERSION)
FINIT_LICENSE = MIT
FINIT_LICENSE_FILES = LICENSE
FINIT_DEPENDENCIES = host-pkgconf libite libuev busybox
FINIT_CONF_OPTS = --sbindir=/sbin --disable-doc --disable-libcap --disable-contrib
FINIT_CONF_OPTS += --with-heading="KOS 0.1.0"

$(eval $(autotools-package))
