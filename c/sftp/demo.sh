#!/usr/bin/env bash
# sftp's demo: the client checked on a MEGA65 against OpenSSH, unattended.
#
#   ./demo.sh [PC_IP]          (or: make demo)
#
# 1. OpenSSH in a container on this PC, port 2222 (../sshterm's Dockerfile:
#    user "tester", password "Secret1"; started unless something already
#    listens on 2222; docker needed).
# 2. sftp_demo.prg and sftp_demo.ov1 built with this PC's address (the first
#    argument, else the source address of the default route).
# 3. Sent to the MEGA65 with mega65-tools' etherload: the overlay file into
#    bank 5 ($50000) first (no disk), then the program, run.
# 4. Its reports to UDP port 6666 shown until "--END--"; a firewall must let
#    port 2222 (TCP) and 6666 (UDP) in.
# 5. The file it uploaded (~/sftpdemo/keep.bin in the container) compared
#    with the pattern it was made of, then ~/sftpdemo removed.
# Exit status 0 when every step passed.
set -euo pipefail
cd "$(dirname "$0")"
PC_IP="${1:-$(ip -4 route get 1.1.1.1 | sed -n 's/.* src \([0-9.]*\).*/\1/p')}"
ETHERLOAD="${ETHERLOAD:-etherload}"
[ -n "$PC_IP" ] || { echo "demo.sh: no address for this PC: give it, ./demo.sh a.b.c.d" >&2; exit 2; }
command -v "$ETHERLOAD" >/dev/null || { echo "demo.sh: etherload not found (mega65-tools; ETHERLOAD=path)" >&2; exit 2; }

if ! (exec 3<>/dev/tcp/127.0.0.1/2222) 2>/dev/null; then
    command -v docker >/dev/null || { echo "demo.sh: docker not found (or start an sshd on port 2222)" >&2; exit 2; }
    docker build -q -t cc45-sshd-test ../sshterm >/dev/null
    docker rm -f cc45-sshd >/dev/null 2>&1 || true
    docker run -d --name cc45-sshd -p 2222:22 cc45-sshd-test >/dev/null
    sleep 1
fi
docker exec cc45-sshd rm -rf /home/tester/sftpdemo 2>/dev/null || true

make -s demo-prg PC_IP="$PC_IP" >/dev/null
LOG=$(mktemp)
trap 'rm -f "$LOG"' EXIT
python3 -u - "$LOG" <<'PY' &
import socket, sys
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(("0.0.0.0", 6666))
s.settimeout(180)
with open(sys.argv[1], "w") as f:
    try:
        while True:
            d, a = s.recvfrom(512)
            d = d.decode("latin1")
            if not d.isprintable():     # (other devices' broadcasts)
                continue
            print(d, flush=True)
            f.write(d + "\n"); f.flush()
            if d == "--END--":
                break
    except socket.timeout:
        print("demo.sh: no --END-- within 180 s", flush=True)
PY
LISTENER=$!
sleep 1
# (the overlay file without its 2-byte load address: etherload's -o does not
# skip them with -b)
tail -c +3 sftp_demo.ov1 > sftp_demo.ovb
"$ETHERLOAD" --halt -b 50000 sftp_demo.ovb >/dev/null
"$ETHERLOAD" -r sftp_demo.prg >/dev/null
wait "$LISTENER" || true

ok=1
grep -q ' FAIL$' "$LOG" && { echo "demo.sh: failed:"; grep ' FAIL$' "$LOG"; ok=0; }
for want in "handshake OK" "6. get bytes match OK" "12. still connected OK" "--END--"; do
    grep -qxF -e "$want" "$LOG" || { echo "demo.sh: missing: $want"; ok=0; }
done
# the uploaded file, byte for byte: the pattern i*7 + (i>>8) of sftp.c's demo
if python3 -c 'import sys; sys.stdout.buffer.write(bytes(((i * 7) + (i >> 8)) & 255 for i in range(40000)))' |
    docker exec -i cc45-sshd cmp -s /home/tester/sftpdemo/keep.bin -; then
    echo "server: keep.bin is the 40000 bytes sent"
else
    echo "demo.sh: server: keep.bin is not what was sent"; ok=0
fi
docker exec cc45-sshd rm -rf /home/tester/sftpdemo 2>/dev/null || true
[ "$ok" = 1 ] && echo "demo.sh: all passed" || exit 1
