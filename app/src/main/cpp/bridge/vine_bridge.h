/*
 * vine_bridge.h — Unified host-bridge wire protocol (v1) for anYemu.
 *
 * Replaces per-subsystem bespoke sockets/protocols (vine_wl, vine_pulse,
 * vine_kumquat, and upcoming camera/sensors/flash/haptics) with one framed
 * Unix-domain control + buffer transport supporting SCM_RIGHTS fd passing
 * (memfd, AHardwareBuffer/gralloc dma_buf, sync_file).
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VINE_BRIDGE_MAGIC   0x56425247u /* "VBRG" */
#define VINE_BRIDGE_VERSION 1u
#define VINE_BRIDGE_MAX_FDS 4u
#define VINE_BRIDGE_MAX_PAYLOAD (1u << 20) /* 1 MiB control payload; bulk data via fd */

typedef enum vine_bridge_subsys {
    VINE_SUBSYS_CTRL    = 0, /* hello, caps negotiation, ping/pong, error */
    VINE_SUBSYS_DISPLAY = 1, /* present, vsync, mode, gpu_resource/AHB handle */
    VINE_SUBSYS_INPUT   = 2, /* touch, key, text, pointer, gamepad */
    VINE_SUBSYS_AUDIO   = 3, /* open_stream, pcm_ring fd, volume, mute */
    VINE_SUBSYS_CAMERA  = 4, /* list_devices, open, configure, capture (RAW/YUV/JPEG) */
    VINE_SUBSYS_SENSORS = 5, /* accel, gyro, mag, light, prox */
    VINE_SUBSYS_FLASH   = 6, /* torch on/off, level */
    VINE_SUBSYS_HAPTICS = 7, /* vibrate duration/amplitude/effect */
} vine_bridge_subsys_t;

typedef struct __attribute__((packed)) vine_bridge_hdr {
    uint32_t magic;       /* VINE_BRIDGE_MAGIC */
    uint16_t version;     /* VINE_BRIDGE_VERSION */
    uint16_t subsys;      /* vine_bridge_subsys_t */
    uint16_t opcode;      /* subsystem-specific opcode */
    uint16_t flags;       /* bit0: response, bit1: error, bit2: async event */
    uint32_t seq;         /* request/response correlation id */
    uint32_t payload_len; /* bytes immediately following header */
    uint16_t fd_count;    /* SCM_RIGHTS fds attached to this message (<= 4) */
    uint16_t reserved;    /* must be 0 */
} vine_bridge_hdr_t;

#define VINE_FLAG_RESPONSE (1u << 0)
#define VINE_FLAG_ERROR    (1u << 1)
#define VINE_FLAG_EVENT    (1u << 2)

/* Common CTRL opcodes (VINE_SUBSYS_CTRL) */
enum {
    VINE_CTRL_HELLO = 1, /* payload: uint32_t subsys_bitmask */
    VINE_CTRL_PING  = 2,
    VINE_CTRL_ERROR = 3, /* payload: int32_t neg_errno + utf8 message */
};

/* CAMERA opcodes (VINE_SUBSYS_CAMERA) — dynamic, zero hardcoded device specs */
enum {
    VINE_CAM_LIST      = 1, /* resp: JSON/blob of host CameraCharacteristics[] */
    VINE_CAM_OPEN      = 2, /* req:  utf8 camera_id */
    VINE_CAM_CONFIGURE = 3, /* req:  width, height, format (RAW_SENSOR/YUV/JPEG), fps */
    VINE_CAM_CAPTURE   = 4, /* req:  capture settings; resp+fd: frame buffer + metadata */
    VINE_CAM_CLOSE     = 5,
};

/* Socket helpers for the framed transport. All return 0 on success or -1. */
int vine_bridge_listen(const char *path, unsigned mode);
int vine_bridge_accept(int listen_fd);
int vine_bridge_connect(const char *path);
int vine_bridge_send(int fd, unsigned short subsys, unsigned short opcode,
                     unsigned short flags, unsigned int seq,
                     const void *payload, unsigned int payload_len,
                     const int *fds, unsigned short nfds);
int vine_bridge_recv(int fd, vine_bridge_hdr_t *hdr, void *payload,
                     unsigned int payload_cap, int *fds, unsigned short fd_cap);
void vine_bridge_close_fds(int *fds, unsigned short nfds);

#ifdef __cplusplus
}
#endif
