#include "kos.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define KEY "ssh_host_ed25519_key"
#define NEXT ".pending"
#define KEYGEN "/usr/bin/ssh-keygen"

/* Use OpenSSH's private key reader without prompting or writing key
 * material to the console. Only an Ed25519 public key is accepted. */
static int keygen(const char *file, int create)
{
	int out[2];
	if (pipe2(out, O_CLOEXEC))
		return -1;
	pid_t child = fork();
	if (!child) {
		int null = open("/dev/null", O_RDWR);
		if (null < 0 || dup2(null, STDIN_FILENO) < 0 ||
		    dup2(out[1], STDOUT_FILENO) < 0 || dup2(null, STDERR_FILENO) < 0)
			_exit(126);
		if (create)
			execl(KEYGEN, KEYGEN, "-q", "-t", "ed25519", "-N", "",
			      "-C", "", "-f", file, (char *)NULL);
		else
			execl(KEYGEN, KEYGEN, "-y", "-P", "", "-f", file, (char *)NULL);
		_exit(127);
	}
	close(out[1]);
	char buf[256];
	ssize_t n = read(out[0], buf, sizeof(buf));
	close(out[0]);
	int status;
	if (child < 0 || waitpid(child, &status, 0) != child ||
	    !WIFEXITED(status) || WEXITSTATUS(status))
		return -1;
	return create || (n >= 12 && !memcmp(buf, "ssh-ed25519 ", 12)) ? 0 : -1;
}

/* Return 1 only for proven absence. Preserve anything we cannot load. */
static int validate(const char *name)
{
	struct stat st;
	if (lstat(name, &st))
		return errno == ENOENT ? 1 : -1;
	if (!S_ISREG(st.st_mode) || st.st_uid || st.st_nlink != 1 ||
	    (st.st_mode & 0777) != 0600 || st.st_size > 8192)
		return -1;
	return keygen(name, 0);
}

static int ensure_key(int dir)
{
	int rc = validate(KEY);
	if (rc <= 0)
		return rc;

	/* Reuse a complete pending private key after an interrupted boot.
	 * The .pub companion is disposable and never authoritative. */
	rc = validate(NEXT);
	/* Never let ssh-keygen follow a stale public companion symlink. */
	if (rc < 0 || (unlink(NEXT ".pub") && errno != ENOENT))
		return -1;
	if (rc && (keygen(NEXT, 1) || validate(NEXT) || unlink(NEXT ".pub")))
		return -1;
	int fd = open(NEXT, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	if (fd < 0)
		return -1;
	rc = fsync(fd);
	if (close(fd) || rc || renameat2(dir, NEXT, dir, KEY, RENAME_NOREPLACE) ||
	    fsync(dir))
		return -1;
	return validate(KEY);
}

static int in_directory(const char *path)
{
	int created = !mkdir(path, 0700);
	if (!created && errno != EEXIST)
		return -1;
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0)
		return -1;
	struct stat st;
	int ok = !fstat(fd, &st) && !st.st_uid && (st.st_mode & 0777) == 0700 &&
		 !fchdir(fd) && !ensure_key(fd);
	if (ok && created) {
		int parent = openat(fd, "..", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		ok = parent >= 0 && !fsync(parent);
		if (parent >= 0)
			close(parent);
	}
	close(fd);
	return ok ? 0 : -1;
}

const char *prepare_host_key(int persistent)
{
	mode_t old = umask(077);
	const char *result = NULL;
	if (persistent && !in_directory("/data/ssh"))
		result = "persistent";
	else if (!in_directory(RUNDIR "/ssh"))
		result = "temporary";
	umask(old);
	return chdir("/") ? NULL : result;
}
