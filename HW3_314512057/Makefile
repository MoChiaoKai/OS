obj-m += kfetch_mod_314512057.o

KDIR ?= $(PWD)/linux-v6.8-devkit

ARCH = riscv

CROSS_COMPILE = riscv64-linux-gnu-

all:
        $(MAKE) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) -C $(KDIR) M=$(PWD) modules

        riscv64-linux-gnu-gcc kfetch.c -o kfetch -static
clean:
        $(MAKE) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) -C $(KDIR) M=$(PWD) clean

