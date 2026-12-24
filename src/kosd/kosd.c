#include "kos.h"
#include <errno.h>
#include <limits.h>
#include <signal.h>
#include <stddef.h>
#include <sys/stat.h>
#include <uev/uev.h>

static uev_ctx_t loop;
static uev_t listener, term, timer, startup;
static json_t *context;
static const char *mode;
static int server = -1;
static int stopping;
static struct peer {
	uev_t io;
	int fd;
} peers[8];

static int notify(const char *msg)
{
	const char *path = getenv("NOTIFY_SOCKET");
	struct sockaddr_un addr = { .sun_family = AF_UNIX };
	if (!path || (*path != '@' && *path != '/') || strlen(path) >= sizeof(addr.sun_path))
		return -1;
	size_t len = strlen(path);
	memcpy(addr.sun_path, path, len);
	if (*path == '@')
		addr.sun_path[0] = 0;
	else
		len++;
	int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (fd < 0)
		return -1;
	ssize_t ret = sendto(fd, msg, strlen(msg), 0, (void *)&addr,
			     offsetof(struct sockaddr_un, sun_path) + len);
	int err = errno;
	close(fd);
	return ret < 0 ? -err : 0;
}

static void heartbeat(uev_t *w, void *arg, int events)
{
	(void)w;
	(void)arg;
	if ((events & UEV_ERROR) || notify("WATCHDOG=1"))
		uev_exit(&loop);
}

static json_t *error_reply(json_t *id, int code, const char *msg)
{
	return json_pack("{s:s,s:O,s:{s:i,s:s}}", "jsonrpc", "2.0", "id",
			 id ? id : json_null(), "error", "code", code, "message", msg);
}

static json_t *dispatch(json_t *req)
{
	json_t *id = json_object_get(req, "id");
	json_t *params = json_object_get(req, "params");
	json_t *method = json_object_get(req, "method");
	const char *version = json_string_value(json_object_get(req, "jsonrpc"));

	if (!version || strcmp(version, "2.0") || !json_is_string(method) ||
	    (id && !json_is_null(id) && !json_is_string(id) && !json_is_number(id)))
		return error_reply(NULL, -32600, "Invalid Request");
	if (!id)
		return NULL;
	if (strcmp(json_string_value(method), "status"))
		return error_reply(id, -32601, "Method not found");
	if (params && (!json_is_object(params) || json_object_size(params)))
		return error_reply(id, -32602, "Invalid params");
	if (json_object_get(req, "priority"))
		return error_reply(id, -32001, "Priority is server assigned");
	return json_pack("{s:s,s:O,s:{s:s,s:s,s:s,s:b,s:O}}", "jsonrpc", "2.0", "id", id,
			 "result", "state", "ready", "health", "DEGRADED", "mode", mode,
			 "bootConfirmed", access(CONFIRMED, F_OK) == 0, "boot", context);
}

static void drop(struct peer *p)
{
	uev_io_stop(&p->io);
	close(p->fd);
	p->fd = -1;
}

static void receive(uev_t *w, void *arg, int events)
{
	static char buf[LIMIT];
	struct peer *p = arg;
	(void)w;
	if (events & UEV_ERROR) {
		drop(p);
		return;
	}
	ssize_t n = recv(p->fd, buf, sizeof(buf), MSG_TRUNC);
	if (n <= 0) {
		drop(p);
		return;
	}
	json_t *req = NULL, *resp;
	if (n > LIMIT) {
		resp = error_reply(NULL, -32000, "Message too large");
	} else {
		req = json_loadb(buf, n, JSON_REJECT_DUPLICATES | JSON_DECODE_ANY, NULL);
		resp = req ? dispatch(req) : error_reply(NULL, -32700, "Parse error");
	}
	json_decref(req);
	if (!resp)
		return;
	char *text = json_dumps(resp, JSON_COMPACT);
	json_decref(resp);
	if (text && strlen(text) > LIMIT) {
		free(text);
		text = strdup("{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32000,\"message\":\"Response too large\"}}");
	}
	if (!text || send(p->fd, text, strlen(text), MSG_NOSIGNAL) < 0)
		drop(p);
	free(text);
}

static void connect_peer(uev_t *w, void *arg, int events)
{
	(void)w;
	(void)arg;
	if (events & UEV_ERROR) {
		uev_exit(&loop);
		return;
	}
	int fd = accept4(server, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
	if (fd < 0)
		return;
	struct ucred cred;
	socklen_t size = sizeof(cred);
	if (!getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &size) && cred.uid == 0) {
		for (size_t i = 0; i < sizeof(peers)/sizeof(*peers); i++) {
			struct peer *p = &peers[i];
			if (p->fd < 0 && !uev_io_init(&loop, &p->io, receive, p, fd, UEV_READ)) {
				p->fd = fd;
				return;
			}
		}
	}
	close(fd);
}

static int ipc_init(void)
{
	struct sockaddr_un addr = { .sun_family = AF_UNIX, .sun_path = ENDPOINT };
	for (size_t i = 0; i < sizeof(peers)/sizeof(*peers); i++)
		peers[i].fd = -1;
	umask(0077);
	server = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
	return server < 0 || bind(server, (void *)&addr, sizeof(addr)) || listen(server, 8);
}

static int ipc_start(void)
{
	return uev_io_init(&loop, &listener, connect_peer, NULL, server, UEV_READ);
}

static void ipc_stop(void)
{
	uev_io_stop(&listener);
	for (size_t i = 0; i < sizeof(peers)/sizeof(*peers); i++)
		if (peers[i].fd >= 0)
			drop(&peers[i]);
}

static void ipc_cleanup(void)
{
	close(server);
	unlink(ENDPOINT);
}

static const struct module {
	int (*init)(void);
	int (*start)(void);
	void (*stop)(void);
	void (*cleanup)(void);
} modules[] = {
	{ ipc_init, ipc_start, ipc_stop, ipc_cleanup },
};

static void shutdown_request(uev_t *w, void *arg, int events)
{
	(void)w;
	(void)arg;
	stopping = !(events & UEV_ERROR);
	uev_exit(&loop);
}

static int watchdog_start(void)
{
	const char *usec = getenv("WATCHDOG_USEC"), *pid = getenv("WATCHDOG_PID");
	if (!usec || (pid && strtol(pid, NULL, 10) != getpid()))
		return 0;
	char *end;
	long long ms = strtoll(usec, &end, 10) / 2000;
	if (*end || ms < 1 || ms > INT_MAX)
		return -1;
	if (ms > 5000)
		ms = 5000;
	return uev_timer_init(&loop, &timer, heartbeat, NULL, ms, ms);
}

/* Finit 4.17 binds its per-PID socket in the parent after fork.
 * Retry only transient delivery errors, without blocking the event loop. */
static void announce(uev_t *w, void *arg, int events)
{
	static unsigned attempts;
	(void)arg;
	int rc = notify("READY=1");
	if (!(events & UEV_ERROR) && !rc) {
		uev_timer_stop(w);
		if (watchdog_start())
			uev_exit(&loop);
		return;
	}
	if ((events & UEV_ERROR) || ++attempts >= 100 ||
	    (rc != -ECONNREFUSED && rc != -ENOENT && rc != -EAGAIN)) {
		fprintf(stderr, "kosd: readiness delivery failed (%d)\n", rc);
		uev_exit(&loop);
	}
}

int main(void)
{
	size_t initialized = 0, started = 0;
	context = json_load_file(CONTEXT, JSON_REJECT_DUPLICATES, NULL);
	mode = boot_mode(context);
	if (!mode || !json_is_object(json_object_get(context, "ports")) ||
	    (!strcmp(mode, SAFE_MODE) && !apply_safe_config()) || !mode_usable(mode) ||
	    uev_init(&loop) || uev_signal_init(&loop, &term, shutdown_request, NULL, SIGTERM))
		return 1;
	for (; initialized < sizeof(modules)/sizeof(*modules); initialized++)
		if (modules[initialized].init())
			goto out;
	for (; started < initialized; started++)
		if (modules[started].start())
			goto out;
	if (!uev_timer_init(&loop, &startup, announce, NULL, 1, 10))
		uev_run(&loop, 0);
out:
	while (started)
		modules[--started].stop();
	while (initialized)
		modules[--initialized].cleanup();
	json_decref(context);
	return !stopping;
}
