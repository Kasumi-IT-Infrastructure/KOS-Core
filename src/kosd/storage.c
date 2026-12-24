#include "kos.h"
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

#define DATA_FLAGS (MS_NOSUID | MS_NODEV | MS_NOEXEC)

/* Wait up to eight seconds inside Finit's independent 20 s setup deadline.
 * A missing device or an I/O failure is not evidence of ext4 corruption. */
static int open_data(FILE *log)
{
	for (int i = 0; i <= 80; i++) {
		int fd = open(DATA_DEVICE, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
		if (fd >= 0) {
			struct stat st;
			unsigned int maj, min;
			FILE *dev = fopen("/sys/class/block/vda6/dev", "r");
			int ok = dev && fscanf(dev, "%u:%u", &maj, &min) == 2 &&
				!fstat(fd, &st) && S_ISBLK(st.st_mode) &&
				st.st_rdev == makedev(maj, min);
			if (dev)
				fclose(dev);
			if (ok)
				return fd;
			close(fd);
			errno = ENODEV;
			return -1;
		}
		if (errno != ENOENT && errno != ENXIO && errno != ENODEV)
			return -1;
		if (!i)
			fprintf(log, "KOS data pending: waiting for " DATA_DEVICE "\n");
		if (i < 80)
			usleep(100000);
	}
	errno = ETIMEDOUT;
	return -1;
}

static const char *damage(int err, int bad_magic)
{
	if (err == EBADMSG)
		return FAULT_CHECKSUM;
	if (err == EUCLEAN)
		return FAULT_METADATA;
	/* On this board vda6 is always shipped as formatted ext4.
	 * EINVAL by itself also covers unsupported mount options/features. */
	if (err == EINVAL && bad_magic)
		return FAULT_MAGIC;
	return NULL;
}

static int mount_data(int fd, const char **fault)
{
	unsigned char sb[1024];
	int ro;
	if (ioctl(fd, BLKROGET, &ro))
		return -1;
	if (ro) {
		errno = EROFS;
		return -1;
	}
	if (pread(fd, sb, sizeof(sb), 1024) != sizeof(sb)) {
		errno = EIO;
		return -1;
	}

	/* Protect only vda6, never the disk containing Boot State. A read-only
	 * ext4 mount alone may still replay the journal or clean up orphans. */
	ro = 1;
	if (ioctl(fd, BLKROSET, &ro))
		return -1;
	if (mount(DATA_DEVICE, "/data", "ext4", DATA_FLAGS | MS_RDONLY, "noload")) {
		*fault = damage(errno, sb[0x38] != 0x53 || sb[0x39] != 0xef);
		return *fault ? 0 : -1;
	}
	ro = 0;
	if (umount("/data") || ioctl(fd, BLKROSET, &ro))
		return -1;
	if (mount(DATA_DEVICE, "/data", "ext4", DATA_FLAGS, NULL)) {
		int err = errno;
		ro = 1;
		if (ioctl(fd, BLKROSET, &ro))
			return -1;
		*fault = damage(err, 0);
		errno = err;
		return *fault ? 0 : -1;
	}
	return 0;
}

int prepare_data(FILE *log, const char **fault)
{
	*fault = NULL;
	int fd = open_data(log);
	if (fd < 0)
		return -1;
	int rc = mount_data(fd, fault);
	int err = errno;
	close(fd);
	errno = err;
	return rc;
}
