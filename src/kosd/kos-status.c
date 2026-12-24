#include "kos.h"

int main(int argc, char **argv)
{
	struct sockaddr_un addr = { .sun_family = AF_UNIX, .sun_path = ENDPOINT };
	const char *query = argc == 2 ? argv[1] :
		"{\"jsonrpc\":\"2.0\",\"method\":\"status\",\"id\":1}";
	static char buf[LIMIT + 1];

	alarm(3);
	int fd = socket(AF_UNIX, SOCK_SEQPACKET, 0);
	if (fd < 0 || connect(fd, (void *)&addr, sizeof(addr)) ||
	    send(fd, query, strlen(query), MSG_NOSIGNAL) < 0)
		return 1;
	ssize_t n = recv(fd, buf, LIMIT, MSG_TRUNC);
	if (n < 1 || n > LIMIT)
		return 1;
	puts(buf);
	json_t *reply = json_loadb(buf, n, 0, NULL);
	int ok = json_object_get(reply, "result") != NULL;
	json_decref(reply);
	return !ok;
}
