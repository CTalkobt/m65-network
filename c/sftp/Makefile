# sftp — an SFTP client on the MEGA65 (<ssh.h>, SFTP version 3)
#
# Usage:
#   make              Build sftp.prg and sftp.d81 (SFTP and SFTP.OV1 on it)
#   make demo-prg     Build sftp_demo.prg and sftp_demo.ov1: the automatic run (PC_IP=a.b.c.d: the PC
#                     with the OpenSSH container of ../sshterm, given the results)
#   make demo         Run the demo on a MEGA65 (demo.sh)
#   make clean        Remove build artifacts
#
# On a MEGA65 with the disk mounted:  RUN "SFTP" : REM USER@HOST[:PORT]

ROOT = ../../../m65compiler
include ../../tools.mk
PC_IP ?= 192.168.1.96
TARGET = sftp.prg

.PHONY: all clean demo demo-prg

all: $(TARGET) sftp.d81

OBJS = sftp.o45 proto.o45 connect.o45

%.o45: %.c sftp.h
	$(CC45) -O2 -ffunction-sections $(INCLUDES) -c $< -o $@

# Fitting bank 0: code kept in bank 5 and run in mapped overlays (SFTP.OV1).
# --far-object moves the whole object that defines each symbol, so besides
# what only connecting uses (DHCP, DNS, the key exchange's X25519, Ed25519
# and SHA-512, the known-hosts file, the key file reader and signing, the far
# heap, connect.c's own __far functions) the network's and SSH's objects go
# too: a call into them during a transfer is a MAP change, no copy. Their
# data stays resident and their code holds no tables, so nothing reads code
# bytes across overlays. sftp.c and proto.c, never run while an overlay is
# mapped, are placed under the window.
FAR_NET = _net_init,_net_dhcp,_gethostbyname,_socket,_connect,___net_tcp_connect
FAR_SSH = _ssh_connect,_ssh_fingerprint,_ssh_known_host,_ssh_auth_password,_ssh_auth_publickey,_ssh_shell
FAR_KEY = ___ssh_kd_begin,_ed25519_sign,asm_ed25519.o45,asm_fe25519.o45,asm_sha512_core.o45
FAR = --far-object=$(FAR_NET),$(FAR_SSH),$(FAR_KEY),asm_far_heap.o45
# (the demo checks no host key and reads no key file)
FAR_DEMO = --far-object=$(FAR_NET),_ssh_connect,_ssh_auth_password,_ssh_auth_publickey,_ssh_shell,_ed25519_sign,asm_ed25519.o45,asm_fe25519.o45,asm_sha512_core.o45,asm_far_heap.o45

$(TARGET): $(OBJS) $(STDLIB)
	$(LN45) -basic $(FAR) -M sftp.map -o $(TARGET) $(OBJS) $(STDLIB)

sftp.d81: $(TARGET)
	rm -f sftp.d81
	$(DISK45) create sftp.d81 -n "SFTP" -i "45"
	$(DISK45) add sftp.d81 $(TARGET) "SFTP"
	$(DISK45) add sftp.d81 sftp.ov1 "SFTP.OV1"

# (always rebuilt: PC_IP is compiled in). No disk: demo.sh sends the overlay
# file to bank 5 itself, so the program does not load it (--overlay-no-load).
demo-prg:
	rm -f *_demo.o45 sftp_demo.prg
	for f in sftp proto connect; do \
	    $(CC45) -O2 -ffunction-sections $(INCLUDES) -DDEMO '-DPC_IP="$(PC_IP)"' -c $$f.c -o $${f}_demo.o45 || exit 1; \
	done
	$(LN45) -basic $(FAR_DEMO) --overlay-no-load -M sftp_demo.map -o sftp_demo.prg sftp_demo.o45 proto_demo.o45 connect_demo.o45 $(STDLIB)

demo:
	./demo.sh

clean:
	rm -f *.o45 *.o45.s45 $(TARGET) sftp.d81 sftp.ov1 sftp.ovd sftp.map sftp_demo.* *.ovb
