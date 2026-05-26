#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/version.h>

#include <linux/io.h>
#include <asm/errno.h>
#include <asm/uaccess.h>

static int led_open(struct inode *inode, struct file *);
static int led_release(struct inode *inode, struct file *);
static ssize_t led_write(struct file *, const char __user *, size_t, loff_t *);

#define SUCCESS 0
#define DEVICE_NAME "8leds"

enum {
    CDEV_NOT_USED = 0,
    CDEV_EXCLUSIVE_OPEN = 1,
};

static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

static int major;

static struct class *cls;

#define GPIO_BASE_ADDR 0xFE200000

static volatile uint32_t *gpfsel1;
static volatile uint32_t *gpfsel2;
static volatile uint32_t *gpset0;
static volatile uint32_t *gpclr0;

static struct file_operations fops = {
    .open = led_open,
    .release = led_release,
    .write = led_write,
};

static int led_open(struct inode *inode, struct file *file)
{
    pr_info("Device file is opening\n");

    if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN)) {
        pr_info("Device is already open by another process\n");
        return -EBUSY;
    }
    try_module_get(THIS_MODULE);
    return SUCCESS;
}

static int led_release(struct inode *inode, struct file *file){
    atomic_set(&already_open, CDEV_NOT_USED);
    module_put(THIS_MODULE);
    pr_info("Device file is closing\n");
    return SUCCESS;
}

static ssize_t led_write(struct file *flip, 
                            const char __user *buff, 
                            size_t len, 
                            loff_t *off
                        )
{
    int i;
    uint8_t byteval, gp17val;

    if(get_user(byteval, buff) != 0) {
        pr_alert("Copy from user failed \n");
        return -EFAULT;
    }

    pr_info("user input: 0x%X\n", byteval);

    for(i = 0; i < 8; i++) {
        gp17val = (0x80 & (byteval << i)) >> 7;
        *gpset0 = gp17val << 17;
        *gpclr0 = (0x1 & !gp17val) << 17;

        *gpset0 = 1 << 27;
        udelay(1);
        *gpclr0 = 1 << 27;
        *gpset0 = 1 << 18;
        udelay(1);
        *gpclr0 = 1 << 18;
    }
    return len;
}

static int __init led_init(void){
        pr_info("Initializing the 8LED driver\n");

    /* Register character device */
    major = register_chrdev(0, DEVICE_NAME, &fops);
    
    if (major < 0) {
        pr_alert("Failed to register character device\n");
        return major;
    }

    pr_info("I was assigned major number %d. To interact with the device, create a device file with:\n", major);

    #if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
        cls = class_create(DEVICE_NAME);
    #else
        cls = class_create(THIS_MODULE, DEVICE_NAME);
    #endif
        device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);
    pr_info("Device created on /dev/%s\n", DEVICE_NAME);

    gpfsel1 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x04, 4);
    gpfsel2 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x08, 4);
    gpset0 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x1C, 4);
    gpclr0 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x28, 4);

    *gpfsel1 = (*gpfsel1 & ~(0x7 << 21)) | (1 << 21);
    *gpfsel1 = (*gpfsel1 & ~(0x7 << 24)) | (1 << 24);
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 21)) | (1 << 21);

    *gpclr0 = (1 << 17) | (1 << 18) | (1 << 27);

    return SUCCESS;
}

static void __exit led_exit(void) {
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);

    unregister_chrdev(major, DEVICE_NAME);

    iounmap(gpfsel1);
    iounmap(gpfsel2);
    iounmap(gpset0);
    iounmap(gpclr0);
}

module_init(led_init);
module_exit(led_exit);
MODULE_LICENSE("GPL");