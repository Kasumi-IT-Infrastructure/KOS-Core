#include "kos.h"
#include <fcntl.h>
#include <linux/fs.h>
#include <poll.h>
#include <stdint.h>
#include <sys/ioctl.h>
#include <time.h>
#include <zlib.h>

#define READY "/run/finit/cond/service/kosd/ready"
#define WINDOW_MS 120000
#define MAX_GAP_MS 3000
#define ENV_DEVICE "/dev/vda1"

struct environment {
	uint32_t crc; /* x86 little endian, U-Boot env export -c -s 1000 */
	char data[4092];
};
_Static_assert(sizeof(struct environment) == 4096, "environment size");

static long long now_ms(void)
{
	struct timespec t;
	if (clock_gettime(CLOCK_MONOTONIC, &t))
		exit(1);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static int pending_attempt(void)
{
	char cmd[4096], *save = NULL;
	int attempt = 0;
	FILE *fp = fopen("/proc/cmdline", "r");
	if (!fp)
		return -1;
	if (!fgets(cmd, sizeof(cmd), fp) || !strchr(cmd, '\n')) {
		fclose(fp);
		return -1;
	}
	fclose(fp);
	for (char *p = strtok_r(cmd, " \n", &save); p; p = strtok_r(NULL, " \n", &save)) {
		if (strncmp(p, "kos.attempt=", 12))
			continue;
		if (attempt || p[12] < '1' || p[12] > '3' || p[13])
			return -1;
		attempt = p[12] - '0';
	}
	return attempt;
}

struct observation {
	pid_t owner;
	json_t *context;
	const char *mode;
};

static int probe(struct observation *obs)
{
	static const char req[] = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"status\"}";
	struct sockaddr_un addr = { .sun_family = AF_UNIX, .sun_path = ENDPOINT };
	struct ucred peer;
	socklen_t len = sizeof(peer);
	char buf[4096];
	struct pollfd p = { .events = POLLIN };
	int ok = 0;

	p.fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	if (p.fd < 0)
		return 0;
	if (access(READY, F_OK) || connect(p.fd, (void *)&addr, sizeof(addr)) ||
	    getsockopt(p.fd, SOL_SOCKET, SO_PEERCRED, &peer, &len) ||
	    peer.uid || peer.pid <= 1 || (obs->owner && peer.pid != obs->owner) ||
	    send(p.fd, req, sizeof(req) - 1, MSG_NOSIGNAL) != sizeof(req) - 1 ||
	    poll(&p, 1, 1500) != 1)
		goto out;
	ssize_t n = recv(p.fd, buf, sizeof(buf), MSG_TRUNC);
	if (n < 1 || n > (ssize_t)sizeof(buf))
		goto out;
	json_t *reply = json_loadb(buf, n, JSON_REJECT_DUPLICATES, NULL);
	const char *version, *state, *mode, *health;
	json_t *boot;
	int id;
	if (!json_unpack(reply, "{s:s,s:i,s:{s:s,s:s,s:s,s:o}}", "jsonrpc", &version,
			 "id", &id, "result", "state", &state, "mode", &mode,
			 "health", &health, "boot", &boot) &&
	    !strcmp(version, "2.0") && id == 1 && !strcmp(state, "ready") &&
	    !json_object_get(reply, "error") && json_equal(boot, obs->context) &&
	    !strcmp(mode, obs->mode) && !strcmp(health, "DEGRADED") &&
	    mode_usable(mode)) {
		obs->owner = peer.pid;
		ok = 1;
	}
	json_decref(reply);
out:
	close(p.fd);
	return ok;
}

/* The Environment is private to the counter. Refuse to overwrite unknown data. */
static int clear_attempt(int attempt, long long start, struct observation *obs)
{
	struct environment env, verify;
	char expected[] = "bootcount=0\0";
	int ok = 0, fd = open(ENV_DEVICE, O_RDWR | O_SYNC | O_CLOEXEC);
	if (fd < 0)
		return 0;
	expected[10] += attempt;
	if (pread(fd, &env, sizeof(env), 0) != sizeof(env) ||
	    env.crc != crc32(0, (void *)env.data, sizeof(env.data)) ||
	    memcmp(env.data, expected, sizeof(expected)))
		goto out;
	env.data[10] = '0';
	env.crc = crc32(0, (void *)env.data, sizeof(env.data));
	if (!probe(obs) || now_ms() - start > WINDOW_MS + MAX_GAP_MS ||
	    access(READY, F_OK))
		goto out;
	ok = pwrite(fd, &env, sizeof(env), 0) == sizeof(env) && !fsync(fd) &&
	     !ioctl(fd, BLKFLSBUF) && pread(fd, &verify, sizeof(verify), 0) == sizeof(verify) &&
	     !memcmp(&env, &verify, sizeof(env));
out:
	close(fd);
	return ok;
}

int confirm_boot(void)
{
	int attempt = pending_attempt();
	struct observation obs = {0};
	FILE *log = fopen("/dev/console", "w");
	if (!log || attempt < 0)
		return 1;
	setbuf(log, NULL);
	if (!attempt) {
		fprintf(log, "KOS debug boot: no counter update\n");
		return 0;
	}
	obs.context = json_load_file(CONTEXT, JSON_REJECT_DUPLICATES, NULL);
	obs.mode = boot_mode(obs.context);
	if (!obs.mode)
		return 1;
	const char *fault = json_string_value(json_object_get(obs.context, "dataFault"));
	if (!probe(&obs))
		goto veto;
	fprintf(log, "KOS active mode=%s health=DEGRADED dataFault=%s\n",
		obs.mode, fault ? fault : "none");
	fprintf(log, "KOS observing attempt %d for 120 seconds\n", attempt);
	long long start = now_ms(), last = start;
	do {
		sleep(1);
		if (!probe(&obs) || now_ms() - last > MAX_GAP_MS)
			goto veto;
		last = now_ms();
	} while (last - start < WINDOW_MS);
	if (!clear_attempt(attempt, start, &obs)) {
		fprintf(log, "KOS confirmation failed: pending attempt not verified\n");
		return 1;
	}
	int fd = open(CONFIRMED, O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (fd < 0)
		return 1;
	close(fd);
	json_decref(obs.context);
	fprintf(log, "KOS confirmed attempt %d: Boot Count 0\n", attempt);
	return 0;

veto:
	fprintf(log, "KOS confirmation withheld: IPC, mode or readiness lost\n");
	/* Let the shorter Finit heartbeat deadline own a blocked loop. */
	sleep(34);
	return 1;
}
