#include "kos.h"
#include <fcntl.h>
#include <errno.h>
#include <linux/fs.h>
#include <mntent.h>
#include <net/if.h>
#include <sys/ioctl.h>

/* Reject incomplete handoffs. In particular, an absent mount never
 * authorizes safe-config on its own. */
const char *boot_mode(json_t *context)
{
	const char *platform, *state;
	json_t *fault;
	int mounted;
	if (json_unpack(context, "{s:s,s:b,s:s,s:o}", "platform", &platform,
			"dataMounted", &mounted, "dataState", &state, "dataFault", &fault) ||
	    strcmp(platform, PLATFORM))
		return NULL;
	if (mounted && !strcmp(state, "mounted") && json_is_null(fault))
		return NORMAL_MODE;
	if (mounted || strcmp(state, "corrupt") || !json_is_string(fault))
		return NULL;
	const char *reason = json_string_value(fault);
	return !strcmp(reason, FAULT_MAGIC) || !strcmp(reason, FAULT_CHECKSUM) ||
	       !strcmp(reason, FAULT_METADATA) ? SAFE_MODE : NULL;
}

static int storage_matches(int safe)
{
	int fd = open(DATA_DEVICE, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	if (fd < 0)
		return 0;
	int ro;
	int matches = !ioctl(fd, BLKROGET, &ro) && !!ro == safe;
	close(fd);
	if (!matches)
		return 0;

	FILE *fp = setmntent("/proc/mounts", "r");
	struct mntent *m;
	int found = 0;
	if (!fp)
		return 0;
	while ((m = getmntent(fp))) {
		if (strcmp(m->mnt_dir, "/data") && strcmp(m->mnt_fsname, DATA_DEVICE))
			continue;
		if (found || safe || strcmp(m->mnt_dir, "/data") ||
		    strcmp(m->mnt_fsname, DATA_DEVICE) || strcmp(m->mnt_type, "ext4") ||
		    !hasmntopt(m, "rw")) {
			endmntent(fp);
			return 0;
		}
		found = 1;
	}
	int ok = feof(fp) && !ferror(fp) && found == !safe;
	endmntent(fp);
	return ok;
}

static int failure(const char *what)
{
	int err = errno;
	FILE *log = fopen("/dev/console", "w");
	if (log) {
		fprintf(log, "KOS safe-config failed: %s (%s)\n", what, strerror(err));
		fclose(log);
	}
	return 0;
}

static int forwarding_off(const char *path, int apply)
{
	if (apply) {
		int fd = open(path, O_WRONLY | O_CLOEXEC);
		if (fd < 0)
			return failure(path);
		ssize_t n = write(fd, "0", 1);
		close(fd);
		if (n < 0)
			return failure(path);
	}
	FILE *fp = fopen(path, "r");
	if (!fp)
		return failure(path);
	int value;
	int ok = fscanf(fp, "%d", &value) == 1 && !value;
	fclose(fp);
	if (!ok) {
		errno = EINVAL;
		return failure(path);
	}
	return 1;
}

/* The 0.1.0 repair path is local serial only. Keep all external links
 * down, including WAN. Never wait for a terminal or a network carrier. */
static int isolated(int apply)
{
	if (!forwarding_off("/proc/sys/net/ipv4/ip_forward", apply) ||
	    !forwarding_off("/proc/sys/net/ipv6/conf/all/forwarding", apply))
		return 0;
	int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	if (fd < 0)
		return failure("socket");
	struct if_nameindex *links = if_nameindex();
	int ok = links != NULL || failure("if_nameindex");
	for (struct if_nameindex *p = links; ok && p->if_index; p++) {
		struct ifreq req = {0};
		snprintf(req.ifr_name, sizeof(req.ifr_name), "%s", p->if_name);
		if (ioctl(fd, SIOCGIFFLAGS, &req)) {
			ok = failure(req.ifr_name);
			break;
		}
		if ((req.ifr_flags & IFF_LOOPBACK) || !(req.ifr_flags & IFF_UP))
			continue;
		req.ifr_flags &= ~IFF_UP;
		ok = apply && !ioctl(fd, SIOCSIFFLAGS, &req);
	}
	if (links)
		if_freenameindex(links);
	close(fd);
	return ok;
}

int apply_safe_config(void)
{
	return isolated(1);
}

int mode_usable(const char *mode)
{
	int safe = !strcmp(mode, SAFE_MODE);
	return storage_matches(safe) && (!safe || isolated(0));
}
