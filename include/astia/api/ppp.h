#pragma once

/*
 * astia/api/ppp.h - userspace ABI for the PPP control messages carried over
 * the Astia netlink socket.
 *
 * Like astia/api/netlink.h this is not a Linux wire-compatibility promise:
 * the framing is netlink-shaped, the message set is Astia-specific.  The
 * header is shared verbatim by the kernel, libc and the tools so both sides
 * agree on layout.
 */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ASTIA_PPP_IFNAME_MAX 16
#define ASTIA_PPP_TTY_MAX 16

/* Message types.  The kernel dispatches this range to the PPP module. */
enum {
    /* Request: start a session, body astia_ppp_up. */
    ASTIA_NL_PPP_UP = 80,
    /* Request: stop a session, body astia_ppp_down. */
    ASTIA_NL_PPP_DOWN = 81,
    /* Dump: one astia_ppp_status row per running session. */
    ASTIA_NL_PPP_GET = 82,
    /* Event group: a session changed state, payload astia_ppp_status. */
    ASTIA_NL_PPP_EVENT = 83,
};

/* Bit index in nl_groups for ASTIA_NL_PPP_EVENT subscribers. */
#define ASTIA_PPP_EVENT_GROUP 2

/* astia_ppp_up.flags */
enum {
    /* Install a default route through the peer once IPCP is up. */
    ASTIA_PPP_FLAG_DEFAULT_ROUTE = 1u << 0,
    /* Do not send the first Configure-Request; wait for the peer. */
    ASTIA_PPP_FLAG_PASSIVE = 1u << 1,
};

/* ASTIA_NL_PPP_UP request body. */
typedef struct astia_ppp_up {
    char     tty[ASTIA_PPP_TTY_MAX]; /* device node name, e.g. "tts0" */
    uint32_t local_address;          /* network order; 0 asks the peer */
    uint32_t peer_address;           /* network order; 0 accepts the peer's */
    uint32_t flags;                  /* ASTIA_PPP_FLAG_* */
    uint32_t reserved;
} astia_ppp_up;

/* ASTIA_NL_PPP_DOWN request body.  An empty name stops the only session. */
typedef struct astia_ppp_down {
    char ifname[ASTIA_PPP_IFNAME_MAX];
} astia_ppp_down;

/* Session phase, reported in astia_ppp_status.state. */
enum {
    ASTIA_PPP_STATE_DOWN   = 0,
    ASTIA_PPP_STATE_LCP    = 1, /* negotiating LCP */
    ASTIA_PPP_STATE_IPCP   = 2, /* negotiating IPCP */
    ASTIA_PPP_STATE_OPENED = 3, /* IP is usable */
    ASTIA_PPP_STATE_FAILED = 4,
};

/* One ASTIA_NL_PPP_GET dump row and the ASTIA_NL_PPP_EVENT payload. */
typedef struct astia_ppp_status {
    char     ifname[ASTIA_PPP_IFNAME_MAX];
    char     tty[ASTIA_PPP_TTY_MAX];
    uint32_t state;         /* ASTIA_PPP_STATE_* */
    uint32_t local_address; /* network order, 0 until IPCP */
    uint32_t peer_address;
    uint32_t primary_dns;
    uint32_t secondary_dns;
} astia_ppp_status;

#ifdef __cplusplus
}
#endif
