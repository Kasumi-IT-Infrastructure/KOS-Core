#pragma once
#define _GNU_SOURCE
#include <jansson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define RUNDIR "/run/kos"
#define CONTEXT RUNDIR "/boot-context.json"
#define ENDPOINT RUNDIR "/status.sock"
#define LIMIT 65536
#define PLATFORM "kos,virtual-router-v1"
#define CONFIRMED RUNDIR "/confirmed"
int confirm_boot(void);

#define DATA_DEVICE "/dev/vda6"
#define FAULT_MAGIC "ext4-invalid-magic"
#define FAULT_CHECKSUM "ext4-bad-checksum"
#define FAULT_METADATA "ext4-corrupt-metadata"
#define SAFE_MODE "safe-config"
#define NORMAL_MODE "unconfigured"

int prepare_data(FILE *log, const char **fault);
const char *boot_mode(json_t *context);
int apply_safe_config(void);
int mode_usable(const char *mode);

#define SERIAL_LEN 32
int factory_identity(int provision, char serial[SERIAL_LEN + 1]);
const char *prepare_host_key(int persistent);
