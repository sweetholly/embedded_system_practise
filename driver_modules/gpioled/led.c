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

/* Prototypes */
static int led_open(struct inode *, struct file *);
static int led_release(struct inode *, struct file *);
static ssize_t led_write(struct file *, const char __user *, size_t, loff_t *);

/* */
#define SUCCESS 0
#define DEVICE_NAME "led"

enum {
    CDEV_NOT_USED = 0,
    CDEV_EXCLUSIVE_OPEN = 1,
};

/* check tthe device is open. prevent multiple opens by atomic variables*/
static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

/* major value assigned to device*/
static int major;

static struct class *cls;

// define GPIO_BASE_ADRRESS 
#define GPIO_BASE_ADDR 0xFE200000 /* raspi4 */

/* GPIO pin 18 settings*/
static volatile uint32_t *gpio_base;
static volatile uint32_t *gpfsel1;
static volatile uint32_t *gpset0;
static volatile uint32_t *gpclr0;

static struct file_operations chardev_fops = {
    .write = led_write,
    .open = led_open,
    .release = led_release,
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

static ssize_t led_write(struct file *filp,
                           const char __user *buffer,
                           size_t len,
                           loff_t *off)
{
    uint8_t byteval;
    if(get_user(byteval, buffer) != 0) {
        pr_alert("Failed to get user data\n");
        return -EFAULT;
    }

    pr_info("led_write called: byteval=%d\n", byteval);
    if(byteval == 0){
        pr_info("LED OFF\n");
        *gpclr0 = (1 << 18); // Clear GPIO pin 18
    } else{
        pr_info("LED ON\n");
        *gpset0 = (1 << 18); // Set GPIO pin 18 
    }
    return len;
}

static int __init led_init(void)
{
    pr_info("Initializing the LED driver\n");

    /* Register character device */
    major = register_chrdev(0, DEVICE_NAME, &chardev_fops);
    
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

    /* Initialize GPIO */
    gpio_base = (uint32_t*)ioremap(GPIO_BASE_ADDR, 4);
    gpfsel1 = (uint32_t*)ioremap(GPIO_BASE_ADDR | 0x04, 4);
    gpset0 = (uint32_t*)ioremap(GPIO_BASE_ADDR | 0x1C, 4);
    gpclr0 = (uint32_t*)ioremap(GPIO_BASE_ADDR | 0x28, 4);

    *gpfsel1 = (*gpfsel1 & ~(0x7 << 24)) | (1 << 24);
    *gpclr0 = (1 << 18);

    return SUCCESS;
}

static void __exit led_exit(void){
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);

    unregister_chrdev(major, DEVICE_NAME);

    iounmap(gpio_base);
    iounmap(gpfsel1);
    iounmap(gpset0);
    iounmap(gpclr0);
}

module_init(led_init);
module_exit(led_exit);
MODULE_LICENSE("GPL");