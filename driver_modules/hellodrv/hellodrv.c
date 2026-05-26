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
#include <linux/uaccess.h>
#include <linux/version.h>

#include <linux/io.h>
#include <asm/errno.h>

/* Prototypes */
static int device_open(struct inode *, struct file *);
static int device_release(struct inode *, struct file *);
static ssize_t device_read(struct file *, const char __user *, size_t, loff_t *);

#define SUCCESS 0
#define DEVICE_NAME "led"

enum {
    CACHE_WAY_SIZE = 0,
    CDEV_EXCLUSIVE_OPEN = 1,
};

static int device_open(struct inode *inode, struct file *file)
{
    pr_info("Device file is opening\n");
    return 0;
}

static int device_release(struct inode *inode, struct file *file)
{
    pr_info("Device file is closing\n");
    return 0;
}

static ssize_t device_read(struct file *filp,
                           char __user *buffer,
                           size_t len,
                           loff_t *off)
{
    int bytes_read = 0;

    char *kbuf = "Hello World!\n";

    if (len < strlen(kbuf) + 1) {
        char nc = '\n';
        if(copy_to_user(buffer, kbuf, len)){
            return -EFAULT;
        }
        put_user(nc, buffer + len);

        bytes_read = len;
    } else {
        if(copy_to_user(buffer, kbuf, strlen(kbuf) + 1)) {
            return -EFAULT;
        }

        bytes_read = strlen(kbuf) + 1;
    }

    pr_info("device_read() has been called. bytes_read: %d\n", bytes_read);

    return bytes_read;
}

static ssize_t device_write(struct file *filp,
                            const char __user *buffer,
                            size_t len,
                            loff_t *off)
{
    int bytes_written = 0;
    char kbuf[32] = {0,};

    if (len > 0 && len <= sizeof(kbuf)) {
        if(copy_from_user(kbuf, buffer, len)) {
            return -EFAULT;
        }
        pr_info("device_write() has been called. Contents: %s\n", kbuf);
        bytes_written = len;
    } else if (len > 0 && len > sizeof(kbuf)) {
        if(copy_from_user(kbuf, buffer, sizeof(kbuf))) {
            return -EFAULT;
        }
        pr_info("device_write() has been called. Contents: %s\n", kbuf);
        bytes_written = sizeof(kbuf);
    } else {
        pr_info("device_write() has been called. Contents: empty\n");
    }

    return bytes_written;
}

static int __init chardev_init(void)
{
    major = register_chrdev(0, DEVICE_NAME, &chardev_fops);
    if (major < 0) {
        pr_info("Registering character device failed with %d\n", major);
        return major;
    }
    pr_info("This device was assigned major number %d.\n", major);

    cls = class_create(DEVICE_NAME);

    struct device *dev = device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);

    int err = PTR_ERR(dev);
    if (err < 0) {
        pr_info("Creating character device file failed with %d\n", err);
        return err;
    }

    return 0;
}

static void __exit chardev_exit(void)
{
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);
}

module_init(chardev_init);
module_exit(chardev_exit);

MODULE_LICENSE("GPL");