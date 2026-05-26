#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/printk.h>
#include <linux/types.h>
#include <linux/version.h>

#include <linux/io.h>
#include <asm/errno.h>
#include <asm/uaccess.h>

/* Prototypes - this would normally go in a .h file */
static int sseg_open(struct inode *, struct file *);
static int sseg_release(struct inode *, struct file *);
static ssize_t sseg_write(struct file *, const char __user *, size_t, loff_t *);
static long sseg_ioctl(struct file *, unsigned int, unsigned long);

#define SUCCESS 0
#define DEVICE_NAME "7segment"

enum {
    CDEV_NOT_USED = 0,
    CDEV_EXCLUSIVE_OPEN = 1,
};

/* Is device open? Used to prevent multiple access to device */
static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);

/* major number assigned to our device driver */
static int major;

static struct class *cls;

/* Use one of the following GPIO base addresses. */
/* #define GPIO_BASE_ADDR 0x3F200000 */ /* For RPI 3B+ */
#define GPIO_BASE_ADDR 0xFE200000       /* For RPI 4B */

/* Covers GPIO pin 17, 18, 27 */
static volatile uint32_t *gpfsel1;
static volatile uint32_t *gpfsel2;
static volatile uint32_t *gpset0;
static volatile uint32_t *gpclr0;

#define SSEG_MAGIC 0xBC
#define SSEG_SET_ALL   _IO(SSEG_MAGIC, 0)
#define SSEG_SET_CLEAR _IO(SSEG_MAGIC, 1)

static struct file_operations chardev_fops = {
    .owner = THIS_MODULE,
    .write = sseg_write,
    .unlocked_ioctl = sseg_ioctl,
    .open = sseg_open,
    .release = sseg_release,
};

static int sseg_open(struct inode *inode, struct file *file)
{
    if (atomic_cmpxchg(&already_open, CDEV_NOT_USED, CDEV_EXCLUSIVE_OPEN))
        return -EBUSY;

    try_module_get(THIS_MODULE);
    return SUCCESS;
}

static int sseg_release(struct inode *inode, struct file *file)
{
    atomic_set(&already_open, CDEV_NOT_USED);
    module_put(THIS_MODULE);
    return SUCCESS;
}

static ssize_t sseg_write(struct file *filp, const char __user *buff,
                          size_t len, loff_t *off)
{
    int i, res;
    uint8_t byteval, segval, gp17val;

    /*
     * Q0~Q7 = a, b, c, d, e, f, g, dp
     * Common cathode 기준: 켤 세그먼트 비트를 1로 둔다.
     */
    static uint8_t dec_to_segs[] = {
        0x3f, /* 0: a,b,c,d,e,f */
        0x06, /* 1: b,c */
        0x5b, /* 2: a,b,d,e,g */
        0x4f, /* 3: a,b,c,d,g */
        0x66, /* 4: b,c,f,g */
        0x6d, /* 5: a,c,d,f,g */
        0x7d, /* 6: a,c,d,e,f,g */
        0x07, /* 7: a,b,c */
        0x7f, /* 8: a,b,c,d,e,f,g */
        0x6f, /* 9: a,b,c,d,f,g */
    };

    if (len < sizeof(byteval))
        return -EINVAL;

    res = copy_from_user(&byteval, buff, sizeof(byteval));
    if (res > 0)
        return -EFAULT;

    if (byteval > 9)
        return -EINVAL;

    segval = dec_to_segs[byteval];

    for (i = 0; i < 8; i++) {
        /* DS(GPIO17)에 현재 전송할 bit를 출력 */
        gp17val = (0x80 & (segval << i)) >> 7;

        if (gp17val)
            *gpset0 = 1 << 17;
        else
            *gpclr0 = 1 << 17;

        /* SH_CP(GPIO27): shift clock */
        *gpset0 = 1 << 27;
        udelay(1);
        *gpclr0 = 1 << 27;

        /* ST_CP(GPIO18): storage/latch clock */
        *gpset0 = 1 << 18;
        udelay(1);
        *gpclr0 = 1 << 18;
    }

    return len;
}

static void sseg_set_all(unsigned int onoff)
{
    int i;

    for (i = 0; i < 8; i++) {
        if (onoff)
            *gpset0 = 1 << 17;
        else
            *gpclr0 = 1 << 17;

        /* SH_CP(GPIO27): shift clock */
        *gpset0 = 1 << 27;
        udelay(1);
        *gpclr0 = 1 << 27;

        /* ST_CP(GPIO18): storage/latch clock */
        *gpset0 = 1 << 18;
        udelay(1);
        *gpclr0 = 1 << 18;
    }
}

static long sseg_ioctl(struct file *filp, unsigned int cmd, unsigned long data)
{
    switch (cmd) {
    case SSEG_SET_CLEAR:
        sseg_set_all(0);
        break;
    case SSEG_SET_ALL:
        sseg_set_all(1);
        break;
    default:
        return -EINVAL;
    }

    return SUCCESS;
}

static int __init sseg_init(void)
{
    struct device *dev_ret;

    /* Device file creation code */
    major = register_chrdev(0, DEVICE_NAME, &chardev_fops);
    if (major < 0) {
        pr_alert("Registering char device failed with %d\n", major);
        return major;
    }

    pr_info("I was assigned major number %d.\n", major);

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
    cls = class_create(DEVICE_NAME);
#else
    cls = class_create(THIS_MODULE, DEVICE_NAME);
#endif
    if (IS_ERR(cls)) {
        unregister_chrdev(major, DEVICE_NAME);
        return PTR_ERR(cls);
    }

    dev_ret = device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);
    if (IS_ERR(dev_ret)) {
        class_destroy(cls);
        unregister_chrdev(major, DEVICE_NAME);
        return PTR_ERR(dev_ret);
    }

    pr_info("Device created on /dev/%s\n", DEVICE_NAME);

    /* GPIO register mapping */
    gpfsel1 = (uint32_t *)ioremap(GPIO_BASE_ADDR | 0x04, 4);
    gpfsel2 = (uint32_t *)ioremap(GPIO_BASE_ADDR | 0x08, 4);
    gpset0 = (uint32_t *)ioremap(GPIO_BASE_ADDR | 0x1C, 4);
    gpclr0 = (uint32_t *)ioremap(GPIO_BASE_ADDR | 0x28, 4);

    if (!gpfsel1 || !gpfsel2 || !gpset0 || !gpclr0) {
        if (gpfsel1) iounmap(gpfsel1);
        if (gpfsel2) iounmap(gpfsel2);
        if (gpset0) iounmap(gpset0);
        if (gpclr0) iounmap(gpclr0);
        device_destroy(cls, MKDEV(major, 0));
        class_destroy(cls);
        unregister_chrdev(major, DEVICE_NAME);
        return -ENOMEM;
    }

    /* FSEL17, FSEL18, FSEL27 set to OUTPUT */
    *gpfsel1 = (*gpfsel1 & ~(0x7 << 21)) | (1 << 21); /* GPIO17 */
    *gpfsel1 = (*gpfsel1 & ~(0x7 << 24)) | (1 << 24); /* GPIO18 */
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 21)) | (1 << 21); /* GPIO27 */

    /* reset output status */
    *gpclr0 = (1 << 17) | (1 << 18) | (1 << 27);

    return SUCCESS;
}

static void __exit sseg_exit(void)
{
    sseg_set_all(0);

    /* clear I/O mappings */
    iounmap(gpfsel1);
    iounmap(gpfsel2);
    iounmap(gpset0);
    iounmap(gpclr0);

    /* remove device file */
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);

    /* unregister the device */
    unregister_chrdev(major, DEVICE_NAME);
}

module_init(sseg_init);
module_exit(sseg_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Jinsung Kim / lecture code completed");
MODULE_DESCRIPTION("7-segment character device driver using ioctl");
