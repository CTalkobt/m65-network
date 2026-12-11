# m65-network

Network tools for the [MEGA65](https://mega65.org), on its Ethernet port. They're written in C with
[cc45](https://github.com/CTalkobt/M65Compiler) and its libraries: `<net.h>` (UDP, TCP, DHCP, DNS, ICMP),
`<http.h>`, `<tls.h>` (TLS 1.3) and `<ssh.h>` (SSH-2).

They were the network examples of [m65compiler-examples](https://github.com/CTalkobt/m65compiler-examples) and are
now a project of their own. Their history came with them.

## The tools

Every tool runs DHCP first, so the MEGA65 only needs a cable to a network with a DHCP server. Most take their
arguments from the BASIC line after `:REM`, which keeps BASIC from turning words such as `TO` in a host name into
keywords:

```
RUN "PING" : REM WWW.CNN.COM
```

| Tool | What it does | Run it |
|---|---|---|
| [ping](c/ping/README.md) | Sends ICMP echo requests to a host and shows each reply's time, then the statistics, like the `ping` command. | `RUN "PING" : REM host [, count]` |
| [traceroute](c/traceroute/README.md) | Lists the routers on the way to a host, hop by hop, like the `traceroute` command. | `RUN "TRACEROUTE" : REM host [, hops]` |
| [ntptime](c/ntptime/README.md) | Gets the time from a network time server (SNTP), shows it beside the MEGA65's real-time clock, and sets the clock from it. | `RUN "NTPTIME" : REM [server] [, time zone]` |
| [chat](c/chat/README.md) | Sends typed lines as UDP messages to a PC or another MEGA65, and shows the messages that come back. | `RUN "CHAT" : REM peer [, port]` |
| [fortune](c/fortune/README.md) | A small TCP server: greets each connection with a fortune, then echoes each line until `quit`. Try it with `telnet` from a PC. | `RUN "FORTUNE" : REM [port]` |
| [wget](c/wget/README.md) | Fetches a page over HTTP or HTTPS (redirects followed) and shows it, or saves it to a file on drive 8. | `RUN "WGET" : REM url [, file]` |
| [weather](c/weather/README.md) | The weather for a place in one line, from [wttr.in](https://wttr.in). | `RUN "WEATHER" : REM place` |
| [https_get](c/https_get/README.md) | Fetches a page over HTTPS using the TLS client directly on a TCP connection (TLS 1.3, ChaCha20-Poly1305, X25519). | `RUN "HTTPSGET" : REM host/path` |
| [sshterm](c/sshterm/README.md) | An SSH terminal: logs in to a server with a key or a password and gives you its shell in an 80 x 25 xterm-compatible terminal. It checks the server's key against `KNOWN_HOSTS`. Give the server's address, not its name. | `RUN "SSHTERM"` (it asks) |
| [sshkeygen](c/sshkeys/README.md) | Makes an Ed25519 key pair and saves both files to the disk in OpenSSH's format, like `ssh-keygen`. | `RUN "SSHKEYGEN"` |
| [sshcopyid](c/sshkeys/README.md) | Adds your public key to a server's `~/.ssh/authorized_keys`, like `ssh-copy-id`, so sshterm and sftp can log in with the key. | `RUN "SSHCOPYID"` (it asks) |
| [sftp](c/sftp/README.md) | Copies files between the drive and an SSH server, and lists and manages the server's files: `ls`, `cd`, `get`, `put`, `rm`, `mkdir`, `rename`. It logs in with a key or a password and checks `KNOWN_HOSTS`. | `RUN "SFTP" : REM user@host[:port]` |

Each tool's folder has a README with the details: its arguments, keys and limits.

### Notes

- **SSH:** sshterm and sftp keep known server keys in `KNOWN_HOSTS` on drive 8, in OpenSSH's `known_hosts`
  format. A server they haven't seen is added after you answer `y`. A server whose key has changed is refused.
  sshcopyid shows the server key's SHA-256 fingerprint for you to compare.
- **Keys:** a private key on the disk must be Ed25519 without a passphrase. sshkeygen makes one; so does
  `ssh-keygen -t ed25519 -N ''` on a PC, which you then copy to the disk.
- **sftp's server:** sftp needs a server with a POSIX shell, `stty` and an `sftp-server` program. A server that
  offers only `internal-sftp` won't work.
- **HTTPS:** wget and https_get don't check the server's certificate.

## The disk

`make` builds every tool and puts them all on one disk image, **`nettools.d81`** ("NET TOOLS"). It holds the 12
programs plus sshterm's and sftp's overlay files (`SSHTERM.OV1`, `SFTP.OV1`), which those two load at start.
Copy the image to the MEGA65's SD card, mount it, and `RUN` any tool by the name in the table. Each tool's folder
also builds a disk of its own.

A release's `nettools.d81` is on the [releases page](https://github.com/CTalkobt/m65-network/releases).

## Building

You need cc45's toolchain (cc45, ln45, disk45 and its library). The Makefiles use, first found:

1. `M65_BIN` (a directory ending in `/`) and `M65_LIB`, if you set them.
2. A built checkout of [M65Compiler](https://github.com/CTalkobt/M65Compiler) next to this one, as
   `../m65compiler`.
3. An installed toolchain on your `PATH` (M65Compiler's `make install`).

```
make              Build every tool and nettools.d81
make clean        Remove everything built
make -C c/sftp    Build one tool (and its own disk)
```

## Testing on a MEGA65

xemu's Ethernet isn't enough for most of these, so they're tested on a real MEGA65.

- chat, fortune, sshterm, sshkeys and sftp each have a `demo.sh` (`make demo` in their folder). It sends a
  self-running build to a MEGA65 on the local network with mega65-tools' `etherload`, and collects the results
  over UDP.
- The SSH demos run against OpenSSH in a Docker container on the PC, built from `c/sshterm/Dockerfile` (port
  2222, user `tester`).
