# sshterm — an SSH terminal (<ssh.h> and <vt100.h>, bank 0 and an overlay file)
#
# Usage:
#   make              Build sshterm.prg and sshterm.d81 (SSHTERM on it)
#   make demo-prg     Build sshterm_demo.prg, the automatic run (PC_IP=a.b.c.d:
#                     the PC with the OpenSSH container, given the results)
#   make demo         Run the demo on a MEGA65 (demo.sh: the container, the
#                     build, etherload, the results checked)
#   make clean        Remove build artifacts
#
# On a MEGA65 with the disk mounted:  RUN "SSHTERM"

ROOT = ../../../m65compiler
include ../../tools.mk
PC_IP ?= 192.168.1.96

TARGET = sshterm.prg

.PHONY: all clean demo demo-prg

all: $(TARGET) sshterm.d81

sshterm.o45: sshterm.c
	$(CC45) -O2 -ffunction-sections $(INCLUDES) -c sshterm.c -o sshterm.o45

# The code used only before the shell, kept in far memory (ln45 --far-object):
# the known-hosts file, the key file's reader, Ed25519 signing; with known(),
# a __far function, in SSHTERM.OV1 (on the disk with the program)
FAR = --far-object=_ssh_known_host,___ssh_kd_begin,_ed25519_sign

$(TARGET): sshterm.o45 $(STDLIB)
	$(LN45) -basic $(FAR) -o $(TARGET) sshterm.o45 $(STDLIB)

sshterm.d81: $(TARGET)
	rm -f sshterm.d81
	$(DISK45) create sshterm.d81 -n "SSH TERMINAL" -i "45"
	$(DISK45) add sshterm.d81 $(TARGET) "SSHTERM"
	$(DISK45) add sshterm.d81 sshterm.ov1 "SSHTERM.OV1"

# (always rebuilt: PC_IP is compiled in)
demo-prg:
	rm -f sshterm_demo.o45 sshterm_demo.prg
	$(CC45) -O2 $(INCLUDES) -DDEMO '-DPC_IP="$(PC_IP)"' -c sshterm.c -o sshterm_demo.o45
	$(LN45) -basic -o sshterm_demo.prg sshterm_demo.o45 $(STDLIB)

demo:
	./demo.sh

clean:
	rm -f sshterm.o45 sshterm_demo.o45 *.o45.s45 $(TARGET) sshterm_demo.prg sshterm.d81 sshterm.ov1 sshterm.ovd
