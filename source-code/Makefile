
ifeq ($(DEBUG),y)
  DEBFLAGS = -O -g -DSCULL_DEBUG
else
  DEBFLAGS = -O2
endif

EXTRA_CFLAGS += $(DEBFLAGS)

ifneq ($(KERNELRELEASE),)
	obj-m := rc522cdev.o
	rc522cdev-y := kernel-module/rc522-drive.o
else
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
endif

clean:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) clean
	rm -f rc522-poll
	rm -rf *.o *~ core .depend .*.cmd *.ko *.mod.c .tmp_versions
