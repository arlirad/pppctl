# pppctl

Configure PPP interfaces on Astia over the netlink control socket.

The PPP kernel module registers `ASTIA_NL_PPP_*` message types
(`astia/api/ppp.h`): this tool is the userspace side.

```
pppctl up <tty> [local=A.B.C.D] [peer=A.B.C.D] [default] [passive]
pppctl down [ifname]
pppctl status [ifname]
```

- `up` starts a session on a tty device node (e.g. `tts0`); `local=auto`
  (the default) lets IPCP assign the address, `default` installs a default
  route through the peer once the link is up.
- `down` stops the running session.
- `status` prints the session phase and the negotiated addresses/DNS.

## Build

`build.sh` cross-builds against a libc package sysroot:

```
ASTIA_SYSROOT=/path/to/sysroot ./build.sh
```

CI builds the sysroot from the Astia integration tree and then runs the
same command, so the tool is always compiled against the headers the
kernel ships.
