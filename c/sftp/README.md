# sftp

An SFTP client on the MEGA65: files to and from an SSH server over the Ethernet port, with `<ssh.h>` (SSH-2,
curve25519, ed25519, chacha20-poly1305) and SFTP version 3, what OpenSSH's `sftp-server` speaks.

```
RUN "SFTP" : REM USER@HOST[:PORT]
```

Or just `RUN "SFTP"`, and it asks. It starts the network (DHCP), looks the host up (a name or `a.b.c.d`), connects and
shows the server's host key (its SHA-256 in hex). It checks the key against `KNOWN_HOSTS` on drive 8 as
[sshterm](../sshterm/README.md) does, and logs in with a private key from drive 8 (RETURN: a password).

| Command | What it does |
|---|---|
| `ls [path]` | The remote directory, as `ls -l` (a pause every screenful; `q` stops it) |
| `cd [path]`, `pwd` | The remote directory (`cd` alone: home) |
| `get remote [local]` | A file from the server to the drive |
| `put local [remote]` | A file from the drive to the server |
| `rm path`, `mkdir path`, `rmdir path`, `rename old new` | As in OpenSSH's sftp |
| `lls`, `lcd [8-11]` | The drive's directory, the drive used |
| `help`, `quit` | |

**Names.** What you type is sent as ASCII by `<ssh.h>`'s rule: unshifted letters are small, shifted ones capitals.
Put a name with spaces in quotes. `get` saves `name.prg` as the PRG file `NAME`, and anything else as a SEQ file
of its whole name (16 characters at most), replacing a file already there. `put` sends a PRG file as `name.prg`
and a SEQ or USR file as `name`. The bytes go as they are: a `.prg` from a PC loads after `get`, and a PRG from
the disk runs in xemu after `put`.

**How SFTP starts.** `<ssh.h>` can only open a shell on a terminal, which changes the bytes that pass through it.
So sftp asks the shell to put the terminal into raw mode (`stty raw -echo -iexten`, every byte through as it is)
and run `sftp-server` in its place, from the usual paths. It waits for a marker the shell prints first, then
speaks SFTP. The server therefore needs a POSIX shell, `stty` and an `sftp-server` binary; a server with only
`internal-sftp` or a restricted shell won't work. M65Compiler
[#1126](https://github.com/CTalkobt/M65Compiler/issues/1126) (`ssh_subsystem`) and
[#1127](https://github.com/CTalkobt/M65Compiler/issues/1127) (stderr kept apart) will remove the workaround.

**Fitting bank 0.** The program is three files: `sftp.c` (the commands), `proto.c` (SFTP's packets, read as they
come, so a long directory or a large file is never held whole) and `connect.c` (connecting, all `__far`). The
library's network and SSH code is moved to bank 5 too (the Makefile's `FAR`) and runs in mapped overlays,
loaded from `SFTP.OV1` at start. `sftp.c` and `proto.c` never run while an overlay is mapped, so ln45 puts them
under the overlay window. sftp uses the CPU's own stack (`no_stack16`) and puts both network frames at `$1600`
(`NET_FRAME_SIZE(1150)`). It returns to BASIC at the end.

```
make              Build sftp.prg and sftp.d81 (SFTP and SFTP.OV1 on it)
make demo         The demo on a MEGA65 (below)
make clean        Remove build artifacts
```

## The demo (checking it on a MEGA65)

`demo.sh` (`make demo`) runs it unattended against OpenSSH in a container on the PC: sshterm's `Dockerfile`, port
2222, user `tester`, password `Secret1`. It needs mega65-tools' `etherload`, and a firewall that lets port 2222
(TCP) and 6666 (UDP) in.

1. `sftp_demo.prg` is built with this PC's address compiled in (`PC_IP`, or the first argument).
2. etherload puts the overlay file into bank 5 (`$50000`), then sends the program and runs it. There's no disk:
   the demo build doesn't load the overlay file itself (`--overlay-no-load`), and it never touches the drive.
   `put` reads a 40000-byte pattern from memory, and `get` checks what comes back against it.
3. It types the commands a user would, through the same command parser, and sends each step's result to UDP
   port 6666: `pwd`, `mkdir`, `cd`, `put` (timed), `ls`, `get` (timed, the bytes checked), `rename`, `ls`, `put`
   and `rm`, `cd ..`, and a `cd` the server refuses.
4. demo.sh compares the file left on the server (`~/sftpdemo/keep.bin`) with the pattern, then removes it.

On a MEGA65 on a home network, every step passes. 40000 bytes go up in about 4.3 s (9 KB/s) and come down in
about 1.8 s (23 KB/s).
