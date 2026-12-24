#include "kos.h"
#include <errno.h>
#include <libfdt.h>
#include <mntent.h>
#include <sys/stat.h>

/* Stage 1 mounts /data via fstab. Never infer provisioning from absence. */
static int data_mounted(void)
{
	FILE *fp = setmntent("/proc/mounts", "r");
	struct mntent *m;
	int ok = 0;

	if (!fp)
		return 0;
	while ((m = getmntent(fp)))
		if (!strcmp(m->mnt_dir, "/data") && !strcmp(m->mnt_fsname, "/dev/vda6") &&
		    !strcmp(m->mnt_type, "ext4") && hasmntopt(m, "rw"))
			ok = 1;
	endmntent(fp);
	return ok;
}

static int discover(json_t *ports)
{
	static unsigned char dtb[16384] __attribute__((aligned(8)));
	FILE *fp = fopen("/usr/share/kos/platform.dtb", "rb");
	if (!fp)
		return -1;
	size_t size = fread(dtb, 1, sizeof(dtb), fp);
	fclose(fp);
	if (fdt_check_full(dtb, size))
		return -1;
	const char *id = fdt_stringlist_get(dtb, 0, "compatible", 0, NULL);
	int parent = fdt_path_offset(dtb, "/kos/ports");
	if (!id || strcmp(id, PLATFORM) || parent < 0 ||
	    fdt_node_check_compatible(dtb, parent, "kos,virtio-pci-ports-v1"))
		return -1;

	int node;
	fdt_for_each_subnode(node, dtb, parent) {
		const char *name = fdt_stringlist_get(dtb, node, "label", 0, NULL);
		const char *pci = fdt_stringlist_get(dtb, node, "kos,pci-location", 0, NULL);
		char path[128], vendor[16], device[16];
		if (!name || !pci || json_object_get(ports, name))
			return -1;
		const char *key;
		json_t *v;
		json_object_foreach(ports, key, v)
			if (!strcmp(pci, json_string_value(v)))
				return -1;
		if (strlen(pci) != 12 || strspn(pci, "0123456789abcdef:.") != 12)
			return -1;
		snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/vendor", pci);
		fp = fopen(path, "r");
		if (!fp)
			return -1;
		int ok = fscanf(fp, "%15s", vendor) == 1 && !strcmp(vendor, "0x1af4");
		fclose(fp);
		snprintf(path, sizeof(path), "/sys/bus/pci/devices/%s/device", pci);
		fp = fopen(path, "r");
		if (!fp)
			return -1;
		ok = ok && fscanf(fp, "%15s", device) == 1 &&
		     (!strcmp(device, "0x1000") || !strcmp(device, "0x1041"));
		fclose(fp);
		if (!ok || json_object_set_new(ports, name, json_string(pci)))
			return -1;
	}
	const char *names[] = { "wan", "lan1", "lan2", "lan3", "lan4" };
	for (size_t i = 0; i < 5; i++)
		if (!json_object_get(ports, names[i]))
			return -1;
	return json_object_size(ports) == 5 ? 0 : -1;
}

int main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "--confirm-boot"))
		return confirm_boot();
	if (argc != 1 || (mkdir(RUNDIR, 0700) && errno != EEXIST))
		return 1;
	unlink(CONTEXT);
	json_t *ports = json_object();
	if (!ports || discover(ports))
		return 1;
	json_t *ctx = json_pack("{s:s,s:o,s:b,s:b,s:s,s:s}",
		"platform", PLATFORM, "ports", ports, "dataMounted", data_mounted(),
		"credentialsReady", 0, "provisioning", "pending", "bootRequest", "unknown");
	if (!ctx || json_dump_file(ctx, CONTEXT ".tmp", JSON_COMPACT) ||
	    rename(CONTEXT ".tmp", CONTEXT))
		return 1;
	json_decref(ctx);
	return 0;
}
