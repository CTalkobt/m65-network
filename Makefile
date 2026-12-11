# Build all network examples
#
# Usage:
#   make              Build all examples and nettools.d81 (all of them on one disk)
#   make clean        Clean all examples and the disk

SUBDIRS = \
	c/ping \
	c/ntptime \
	c/traceroute \
	c/chat \
	c/fortune \
	c/https_get \
	c/wget \
	c/weather \
	c/sshterm \
	c/sshkeys \
	c/sftp

# nettools.d81: each file as "path:NAME ON THE DISK" (the names the examples'
# own disks use; the overlay files beside their programs, where those load
# them from)
ROOT = ../m65compiler
include tools.mk
DISK_FILES = \
	c/ping/ping.prg:PING \
	c/traceroute/traceroute.prg:TRACEROUTE \
	c/ntptime/ntptime.prg:NTPTIME \
	c/chat/chat.prg:CHAT \
	c/fortune/fortune.prg:FORTUNE \
	c/wget/wget.prg:WGET \
	c/weather/weather.prg:WEATHER \
	c/https_get/https_get.prg:HTTPSGET \
	c/sshterm/sshterm.prg:SSHTERM \
	c/sshterm/sshterm.ov1:SSHTERM.OV1 \
	c/sshkeys/sshkeygen.prg:SSHKEYGEN \
	c/sshkeys/sshcopyid.prg:SSHCOPYID \
	c/sftp/sftp.prg:SFTP \
	c/sftp/sftp.ov1:SFTP.OV1

.PHONY: all clean $(SUBDIRS)

all: nettools.d81

$(SUBDIRS):
	@echo "--- Building $@ ---"
	@$(MAKE) -C $@

nettools.d81: $(SUBDIRS)
	@echo "--- Building $@ ---"
	rm -f $@
	$(DISK45) create $@ -n "NET TOOLS" -i "45"
	@for f in $(DISK_FILES); do \
	    echo "$(DISK45) add $@ $${f%%:*} \"$${f#*:}\""; \
	    $(DISK45) add $@ "$${f%%:*}" "$${f#*:}" || exit 1; \
	done
	$(DISK45) validate $@

clean:
	@for dir in $(SUBDIRS); do $(MAKE) -C $$dir clean; done
	rm -f nettools.d81
