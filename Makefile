# Build all network examples
#
# Usage:
#   make              Build all examples
#   make clean        Clean all examples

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
	c/sshkeys

.PHONY: all clean $(SUBDIRS)

all: $(SUBDIRS)

$(SUBDIRS):
	@echo "--- Building $@ ---"
	@$(MAKE) -C $@

clean:
	@for dir in $(SUBDIRS); do $(MAKE) -C $$dir clean; done
