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
