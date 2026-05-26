CC = $(CROSS_COMPILE)gcc
LD = $(CROSS_COMPILE)ld
KDIR ?= /home/$(USER)/Desktop/raspi/linux
PWD := $(CURDIR)

obj-m += button.o

all : 
	make -C $(KDIR) M=$(PWD) modules

clean :
	make -C $(KDIR) M=$(PWD) clean