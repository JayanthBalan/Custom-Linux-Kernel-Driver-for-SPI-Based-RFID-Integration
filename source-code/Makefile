
ifeq ($(DEBUG),y)
    DEBFLAGS = -O -g -DRC522_DEBUG
else
    DEBFLAGS = -O2
endif

EXTRA_CFLAGS += $(DEBFLAGS)

ifneq ($(KERNELRELEASE),)

# Kbuild context: compile only the kernel module.
obj-m := rc522cdev.o
rc522cdev-y := kernel-module/rc522-drive.o

else

# Normal make context.
KERNELDIR ?= $(KERNEL_SRC)
KERNELDIR ?= /lib/modules/$(shell uname -r)/build

PWD := $(CURDIR)

.PHONY: all modules modules_install userspace clean

# Default target for Yocto's module class.
all: modules

modules:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules

modules_install:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules_install

# Optional standalone userspace build.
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
