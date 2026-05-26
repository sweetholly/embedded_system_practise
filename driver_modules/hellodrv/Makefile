CC = $(CROSS_COMPILE)gcc
LD = $(CROSS_COMPILE)ld
KDIR := ~/Desktop/raspi/linux/
PWD := $(CURDIR)

obj-m := hellodrv.o

all : 
	make -C $(KDIR) M=$(PWD) modules

clean :
	make -C $(KDIR) M=$(PWD) clean