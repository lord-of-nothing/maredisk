KERNELDIR ?= /lib/modules/$(shell uname -r)/build
#KERNELDIR = $(HOME)/Documents/HSSE/blockstory/root/lib/modules/7.0.10/build

obj-m += maredisk.o

PWD = $(shell pwd)

all:
	make -C $(KERNELDIR) M=$(PWD) modules
clean:
	make -C $(KERNELDIR) M=$(PWD) clean
