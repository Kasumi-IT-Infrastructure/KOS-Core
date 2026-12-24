#include "kos.h"
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

#define FACTORY "/dev/vda2"
#define SLOT 4096
#define FACTORY_SIZE (1024 * 1024)

static const char seed[SLOT] = "{\"version\":1,\"state\":\"unprovisioned\"}\n";
static const char empty[SLOT];

/* The x86 v1 disk format uses canonical, zero-padded JSON. A valid
 * staging slot survives an interruption before primary publication. */
static void encode(char *record, const char *serial)
{
	memset(record, 0, SLOT);
	snprintf(record, SLOT, "{\"version\":1,\"state\":\"provisioned\","
		 "\"serialNumber\":\"%s\"}\n", serial);
}

static int decode(const char *record, char *serial)
{
	char canonical[SLOT];
	const char *s;
	json_t *doc = json_loadb(record, strnlen(record, SLOT), JSON_REJECT_DUPLICATES, NULL);
	int ok = !json_unpack(doc, "{s:s}", "serialNumber", &s) &&
		 strlen(s) == SERIAL_LEN && strspn(s, "0123456789abcdef") == SERIAL_LEN;
	if (ok) {
		encode(canonical, s);
		ok = !memcmp(canonical, record, SLOT);
		if (ok)
			memcpy(serial, s, SERIAL_LEN + 1);
	}
	json_decref(doc);
	return ok;
}

static int publish(int fd, const char *record, off_t offset)
{
	char check[SLOT];
	return pwrite(fd, record, SLOT, offset) == SLOT && !fsync(fd) &&
	       pread(fd, check, SLOT, offset) == SLOT && !memcmp(check, record, SLOT);
}

static int provision_record(int fd, int allow_write, char *serial)
{
	char primary[SLOT], stage[SLOT];
	if (pread(fd, primary, SLOT, 0) != SLOT || pread(fd, stage, SLOT, SLOT) != SLOT)
		return -1;
	if (memcmp(primary, seed, SLOT))
		return !memcmp(primary, stage, SLOT) && decode(primary, serial) ? 0 : -1;

	/* Only the explicit seed authorizes first use. Never adopt a blank,
	 * ambiguous or partially overwritten factory partition. */
	for (off_t pos = 2 * SLOT; pos < FACTORY_SIZE; pos += SLOT) {
		char block[SLOT];
		if (pread(fd, block, SLOT, pos) != SLOT || memcmp(block, empty, SLOT))
			return -1;
	}
	if (memcmp(stage, empty, SLOT)) {
		if (!decode(stage, serial))
			return -1;
	} else {
		if (!allow_write)
			return 0;
		unsigned char random[SERIAL_LEN / 2];
		if (getrandom(random, sizeof(random), 0) != sizeof(random))
			return -1;
		for (size_t i = 0; i < sizeof(random); i++)
			snprintf(serial + 2 * i, 3, "%02x", random[i]);
		encode(stage, serial);
		if (!publish(fd, stage, SLOT))
			return -1;
	}
	return !allow_write || publish(fd, stage, 0) ? 0 : -1;
}

int factory_identity(int provision, char serial[SERIAL_LEN + 1])
{
	unsigned int maj, min;
	struct stat st;
	unsigned long long bytes;
	serial[0] = '\0';
	FILE *dev = fopen("/sys/class/block/vda2/dev", "r");
	if (!dev)
		return -1;
	int ok = fscanf(dev, "%u:%u", &maj, &min) == 2;
	fclose(dev);
	int fd = open(FACTORY, (provision ? O_RDWR | O_EXCL : O_RDONLY) |
		      O_CLOEXEC | O_NOFOLLOW);
	if (fd < 0)
		return -1;
	ok = ok && !fstat(fd, &st) && S_ISBLK(st.st_mode) && st.st_rdev == makedev(maj, min) &&
	     !ioctl(fd, BLKGETSIZE64, &bytes) && bytes == FACTORY_SIZE &&
	     !provision_record(fd, provision, serial);
	return close(fd) || !ok ? -1 : 0;
}
