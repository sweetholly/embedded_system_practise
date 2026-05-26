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

#define DEVICE_NAME "lcd"

//#define GPIO_BASE_ADDR 0x3F200000 /* For RPI3B+ */
#define GPIO_BASE_ADDR 0xFE200000 /* For RPI4B */

static int major;
static struct class *cls;

/* Covers GPIO
 * D7(18) D6(23) D5(24) D4(25) E(22), RS(27)
 */
static volatile uint32_t *gpfsel1;
static volatile uint32_t *gpfsel2;
static volatile uint32_t *gpset0;
static volatile uint32_t *gpclr0;

static int lcd_open(struct inode*, struct file*);
static int lcd_release(struct inode*, struct file*);
static ssize_t lcd_write(struct file*, const char __user*, size_t, loff_t*);
static long lcd_ioctl(struct file*, unsigned int, unsigned long);

static struct file_operations lcd_fops = {
    .open = lcd_open,
    .release = lcd_release,
    .write = lcd_write,
    .unlocked_ioctl = lcd_ioctl,
};

#define LCD_MAGIC 0xBD
#define LCD_CLEAR _IO(LCD_MAGIC, 0)

static inline void __write_1bit(uint8_t b, int gpio_pin)
{
    *gpset0 = (0x1 & b) << gpio_pin;
    *gpclr0 = (0x1 & !b) << gpio_pin;
}

static void __write_low_4bits(uint8_t d)
{
    // E(22): Enable set
    __write_1bit(1, 22);
    udelay(1);

    // Clear high 4bits
    d = 0x0F & d;

    // D4
    __write_1bit(0x1 & d, 25);
    // D5
    __write_1bit(0x1 & (d >> 1), 24);
    // D6
    __write_1bit(0x1 & (d >> 2), 23);
    // D7
    __write_1bit(0x1 & (d >> 3), 18);

    udelay(1);

    // Enable clear
    __write_1bit(0, 22);

    udelay(100);
}

static void send_cmd(uint8_t cmd)
{
    // RS(27): Register select 0(Instruction)
    __write_1bit(0, 27);

    // IR7-4
    __write_low_4bits(cmd >> 4);

    // IR3-0
    __write_low_4bits(cmd);
}

static void send_data(uint8_t cmd)
{
    // RS(27): Register select 1(Data)
    __write_1bit(1, 27);

    // DR7-4
    __write_low_4bits(cmd >> 4);

    // DR3-0
    __write_low_4bits(cmd);
}

static int lcd_open(struct inode *inode, struct file *filp)
{
    return 0;
}

static int lcd_release(struct inode *inode, struct file *filp)
{
    return 0;
}

static ssize_t lcd_write(struct file *filp, const char __user *bbuf, size_t len, loff_t *off)
{
    int i, res, len_to_copy;

    // higher, lower 16 chars
    uint8_t sbuf[32] = {0,};

    len_to_copy = min(sizeof(sbuf), len);
    res = copy_from_user(&sbuf, bbuf, len_to_copy);
    if (res > 0) {
        return -EINVAL;
    }

    // Cursor to pos 0x00 IR(1000 0000)
    send_cmd(0x80);
    msleep(1);

    // Write upper 16 chars
    for (i = 0; i < 16; i++) {
        send_data(sbuf[i]);
    }

    // Cursor to pos 0x40 IR(1100 0000)
    send_cmd(0xC0);
    msleep(1);

    // Write lower 16 chars
    for (i = 16; i < 32; i++) {
        send_data(sbuf[i]);
    }

    return len;
}

static long lcd_ioctl(struct file *filep, unsigned int cmd, unsigned long arg)
{
    switch (cmd) {
    case LCD_CLEAR:
        // Clear display IR(0000 0001)
        send_cmd(0x01);
        msleep(1);
        break;
    }

    return 0;
}

static void __lcd_init(void)
{
    msleep(10);

    // function set: force 8bits mode by sending high 4bits 0011
    send_cmd(0x03);
    msleep(10);

    // function set: switch to 4bits mode by sending 0010
    send_cmd(0x02);
    msleep(10);

    // function set: 4bits mode, 2lines, 5x8
    send_cmd(0x28);

    // display control: display on, cursor on, blink on
    send_cmd(0x0F);

    // entry mode set: increment cursor, no display shift
    send_cmd(0x06);

    // clear display
    send_cmd(0x01);
    msleep(1);
}

static int __init lcd_init(void)
{
    major = register_chrdev(0, DEVICE_NAME, &lcd_fops);
    if (major < 0) {
        pr_info("Registering led device failed with %d\n", major);
        return major;
    }

    pr_info("This device was assigned major number %d.\n", major);

    cls = class_create(DEVICE_NAME);

    device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);

    pr_info("Device created on /dev/%s \n", DEVICE_NAME);

    /* GPIO address mapping */
    gpfsel1 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x04, 4);
    gpfsel2 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x08, 4);
    gpset0 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x1C, 4);
    gpclr0 = (uint32_t*)ioremap(GPIO_BASE_ADDR + 0x28, 4);

    /* FSEL D4(18) D5(23) D6(24) D7(25) E(22), RS(27) */
    *gpfsel1 = (*gpfsel1 & ~(0x7 << 24)) | (0x1 << 24);
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 6)) | (0x1 << 6);
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 9)) | (0x1 << 9);
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 12)) | (0x1 << 12);
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 15)) | (0x1 << 15);
    *gpfsel2 = (*gpfsel2 & ~(0x7 << 21)) | (0x1 << 21);

    /* GPFSEL1 setting FSEL18 bits 26-24 to 001 */
    *gpclr0 = (1 << 18) | (1 << 22) | (1 << 23) |
              (1 << 24) | (1 << 25) | (1 << 27);

    __lcd_init();

    return 0;
}

static void __exit lcd_exit(void)
{
    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);

    iounmap(gpfsel1);
    iounmap(gpfsel2);
    iounmap(gpset0);
    iounmap(gpclr0);
}

module_init(lcd_init);
module_exit(lcd_exit);

MODULE_LICENSE("GPL");
