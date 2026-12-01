
ifeq ($(DEBUG),y)
    DEBFLAGS = -O -g -DSCULL_DEBUG
else
    DEBFLAGS = -O2
endif

EXTRA_CFLAGS += $(DEBFLAGS)

ifneq ($(KERNELRELEASE),)

# Kbuild context: compile only the kernel module.
obj-m := rc522cdev.o
rc522cdev-y := kernel-module/rc522-drive.o

else

# Normal make context: userspace and external module builds.
KERNELDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

.PHONY: all modules userspace clean

all: modules userspace

modules:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules

userspace: rc522-poll

rc522-poll: userspace-application/rc522-poll.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) clean
	rm -f rc522-poll
	rm -f *.o *~ core .depend
	rm -f *.ko *.mod *.mod.c
	rm -f Module.symvers modules.order
	rm -f .*.cmd
	rm -rf .tmp_versions

endif
