override CFLAGS += -Wall -Wextra -Werror -std=gnu11
all: kos-init kosd kos-status

kos-init: kos-init.o confirm.o identity.o host-key.o storage.o boot-mode.o
kos-init: LDLIBS += -lfdt -ljansson -lz
kosd: kosd.o boot-mode.o
kosd: LDLIBS += -luev -ljansson
kos-status: kos-status.o
kos-status: LDLIBS += -ljansson
kos-init.o confirm.o identity.o host-key.o storage.o boot-mode.o kosd.o kos-status.o: kos.h
