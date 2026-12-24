override CFLAGS += -Wall -Wextra -Werror -std=gnu11
all: kos-init kosd kos-status

kos-init: kos-init.c confirm.c kos.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ kos-init.c confirm.c -lfdt -ljansson -lz
kosd: LDLIBS += -luev -ljansson
kos-status: LDLIBS += -ljansson
kosd kos-status: %: %.c kos.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
