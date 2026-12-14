ifneq ($(KERNELRELEASE),)
obj-m := lab4.o
else
RELEASE := $(shell uname -r)
KDIR ?= /lib/modules/$(RELEASE)/build
ifeq ($(wildcard $(KDIR)/Makefile),)
WSL_RELEASE := $(shell grep -lFx "$(RELEASE)" $(HOME)/tsulab-kernel-*/kbuild/include/config/kernel.release 2>/dev/null | head -n 1)
ifneq ($(WSL_RELEASE),)
KDIR := $(patsubst %/include/config/kernel.release,%,$(WSL_RELEASE))
endif
endif

.PHONY: all clean
all:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)" modules

clean:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)" clean
endif
