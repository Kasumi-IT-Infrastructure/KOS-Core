override CFLAGS += -Wall -Wextra -Werror -std=gnu11
all: kos-init kosd kos-status

kos-init: LDLIBS += -lfdt -ljansson
kosd: LDLIBS += -luev -ljansson
kos-status: LDLIBS += -ljansson
kos-init kosd kos-status: %: %.c kos.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)
