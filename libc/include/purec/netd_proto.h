#pragma once

#include <stdint.h>
#include <stddef.h>

#define NETD_SOCKET_PATH "/run/netd.sock"
#define NETD_MAGIC 0x4e455444u
#define NETD_MAX_PAYLOAD 4096u
#define NETD_REPLY_TIMEOUT_MS 40000

#define NETD_TRANSPORT_ERROR ((int32_t)0x80000000)
#define NETD_OP_STATUS 1u
#define NETD_OP_SCAN 2u
#define NETD_OP_LIST 3u
#define NETD_OP_CONNECT 4u
#define NETD_OP_DISCONNECT 5u
#define NETD_OP_IFLIST 6u

struct netd_header {
    uint32_t magic;
    uint32_t op;
    int32_t result;
    uint32_t length;
};

int32_t pc_netd_call(uint32_t op, const void *request, uint32_t request_length,
                     void *reply, uint32_t reply_capacity, uint32_t *reply_length);
