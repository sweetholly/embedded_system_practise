#include <linux/atomic.h>
#include <linux/cdev.h>
#include <linux/delay.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/ioctl.h>
#include <linux/jiffies.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_irq.h>
#include <linux/printk.h>
#include <linux/semaphore.h>
#include <linux/spinlock.h>
#include <linux/types.h>
#include <linux/uaccess.h>
#include <linux/version.h>
#include <linux/irq.h>
#include <linux/irqdomain.h>

static int sseg_open(struct inode *, struct file *);
static int sseg_release(struct inode *, struct file *);
static ssize_t sseg_read(struct file *, char __user *, size_t, loff_t *);
static ssize_t sseg_write(struct file *, const char __user *, size_t, loff_t *);
static long sseg_ioctl(struct file *, unsigned int, unsigned long);

#define SUCCESS 0
#define DEVICE_NAME "button"

/* RPi4B: 0xFE200000, RPi3B+: 0x3F200000 */
#define GPIO_BASE_ADDR 0xFE200000
#define GPIO_MAP_SIZE  0xB4

/* GPIO register offsets */
#define GPFSEL0 0x00
#define GPSET0  0x1C
#define GPCLR0  0x28
#define GPLEV0  0x34
#define GPEDS0  0x40
#define GPFEN0  0x58

/* 7-segment pins. If your lecture circuit uses GPIO28 for SH_CP, change this to 28. */
#define DS_GPIO     17
#define ST_CP_GPIO  18
#define SH_CP_GPIO  27

/* Button pin: pull-up button, pressed = LOW, so falling edge is used. */
#define BUTTON_GPIO 19
#define GPIO_DTS_NAME "brcm,bcm2711-gpio"
#define DEBOUNCE_MS 150

#define SSEG_MAGIC 0xBC
#define SSEG_SET_ALL   _IO(SSEG_MAGIC, 0)
#define SSEG_SET_CLEAR _IO(SSEG_MAGIC, 1)

enum {
    CDEV_NOT_USED = 0,
    CDEV_EXCLUSIVE_OPEN = 1,
};

static atomic_t already_open = ATOMIC_INIT(CDEV_NOT_USED);
static int major;
static struct class *cls;
static void __iomem *gpio_base;

static int virq;
static int irq_cookie;
static struct semaphore button_sem;
static atomic_t current_digit = ATOMIC_INIT(0);
static DEFINE_SPINLOCK(sseg_lock);
static unsigned long last_irq_jiffies;

static const u8 dec_to_segs[] = {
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

static struct file_operations chardev_fops = {
    .owner = THIS_MODULE,
    .read = sseg_read,
    .write = sseg_write,
    .unlocked_ioctl = sseg_ioctl,
    .open = sseg_open,
    .release = sseg_release,
};

static inline void gpio_set(int gpio)
{
    writel(1u << gpio, gpio_base + GPSET0);
}

static inline void gpio_clear(int gpio)
{
    writel(1u << gpio, gpio_base + GPCLR0);
}

static void gpio_set_func(int gpio, int func)
{
    u32 off = GPFSEL0 + (gpio / 10) * 4;
    u32 shift = (gpio % 10) * 3;
    u32 val = readl(gpio_base + off);

    val &= ~(0x7u << shift);
    val |= ((u32)func & 0x7u) << shift;
    writel(val, gpio_base + off);
}

static void sseg_shift_byte_locked(u8 segval)
{
    int i;
    u8 bitval;

    for (i = 0; i < 8; i++) {
        /* Same bit order as the original 7-segment code: MSB first. */
        bitval = (0x80 & (segval << i)) >> 7;

        if (bitval)
            gpio_set(DS_GPIO);
        else
            gpio_clear(DS_GPIO);

        gpio_set(SH_CP_GPIO);
        udelay(1);
        gpio_clear(SH_CP_GPIO);

        gpio_set(ST_CP_GPIO);
        udelay(1);
        gpio_clear(ST_CP_GPIO);
    }
}

static void sseg_display_digit(u8 digit)
{
    unsigned long flags;

    if (digit > 9)
        return;

    spin_lock_irqsave(&sseg_lock, flags);
    sseg_shift_byte_locked(dec_to_segs[digit]);
    spin_unlock_irqrestore(&sseg_lock, flags);
}

static void sseg_set_all(unsigned int onoff)
{
    unsigned long flags;
    int i;

    spin_lock_irqsave(&sseg_lock, flags);
    for (i = 0; i < 8; i++) {
        if (onoff)
            gpio_set(DS_GPIO);
        else
            gpio_clear(DS_GPIO);

        gpio_set(SH_CP_GPIO);
        udelay(1);
        gpio_clear(SH_CP_GPIO);

        gpio_set(ST_CP_GPIO);
        udelay(1);
        gpio_clear(ST_CP_GPIO);
    }
    spin_unlock_irqrestore(&sseg_lock, flags);
}

static irqreturn_t button_irq_handler(int irq, void *dev_id)
{
    int digit;

    /* GPEDS0 read/clear 제거 — irqchip이 ack 처리함 */

    if (time_before(jiffies,
                    last_irq_jiffies + msecs_to_jiffies(DEBOUNCE_MS)))
        return IRQ_HANDLED;
    last_irq_jiffies = jiffies;

    digit = (atomic_read(&current_digit) + 1) % 10;
    atomic_set(&current_digit, digit);

    sseg_display_digit((u8)digit);
    up(&button_sem);

    return IRQ_HANDLED;
}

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

/* read() blocks until the button is pressed, then returns the current digit. */
static ssize_t sseg_read(struct file *filp, char __user *buff, size_t len, loff_t *off)
{
    u8 digit;

    if (len < sizeof(digit))
        return -EINVAL;

    if (down_interruptible(&button_sem))
        return -ERESTARTSYS;

    digit = (u8)atomic_read(&current_digit);
    if (copy_to_user(buff, &digit, sizeof(digit)))
        return -EFAULT;

    return sizeof(digit);
}

/* write() manually displays 0~9. */
static ssize_t sseg_write(struct file *filp, const char __user *buff, size_t len, loff_t *off)
{
    u8 digit;

    if (len < sizeof(digit))
        return -EINVAL;

    if (copy_from_user(&digit, buff, sizeof(digit)))
        return -EFAULT;

    if (digit > 9)
        return -EINVAL;

    atomic_set(&current_digit, digit);
    sseg_display_digit(digit);

    return sizeof(digit);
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

static int setup_button_irq(void)
{
    struct device_node *gpio_node;
    struct of_phandle_args oirq;
    int ret;

    gpio_node = of_find_compatible_node(NULL, NULL, GPIO_DTS_NAME);
    if (!gpio_node) {
        pr_err("failed to find %s node\n", GPIO_DTS_NAME);
        return -ENODEV;
    }

    /*
     * gpio 노드의 #interrupt-cells = <2> (gpio offset, trigger flags).
     * 즉 'interrupts-extended = <&gpio 19 IRQ_TYPE_EDGE_FALLING>'을
     * 코드로 그대로 표현.
     */
    oirq.np = gpio_node;
    oirq.args_count = 2;
    oirq.args[0] = BUTTON_GPIO;            /* hwirq = pin offset */
    oirq.args[1] = IRQ_TYPE_EDGE_FALLING;

    virq = irq_create_of_mapping(&oirq);
    of_node_put(gpio_node);

    if (!virq) {
        pr_err("irq_create_of_mapping failed for GPIO%d\n", BUTTON_GPIO);
        return -EINVAL;
    }

    /* 입력 모드 (function 0). pull-up은 외부 회로가 담당. */
    gpio_set_func(BUTTON_GPIO, 0);

    ret = request_irq(virq, button_irq_handler, 0,
                      DEVICE_NAME, &irq_cookie);
    if (ret) {
        pr_err("request_irq virq=%d failed: %d\n", virq, ret);
        irq_dispose_mapping(virq);
        virq = 0;
        return ret;
    }

    pr_info("GPIO%d button irq mapped to virq=%d\n",
            BUTTON_GPIO, virq);
    return 0;
}

static void cleanup_button_irq(void)
{
    if (virq > 0) {
        free_irq(virq, &irq_cookie);
        irq_dispose_mapping(virq);
        virq = 0;
    }
    /* GPFEN0/GPEDS0를 건드린 적 없으니 복원할 것도 없음 */
}

static int __init sseg_init(void)
{
    struct device *dev_ret;
    int ret;

    sema_init(&button_sem, 0);

    major = register_chrdev(0, DEVICE_NAME, &chardev_fops);
    if (major < 0) {
        pr_alert("Registering char device failed with %d\n", major);
        return major;
    }

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 4, 0)
    cls = class_create(DEVICE_NAME);
#else
    cls = class_create(THIS_MODULE, DEVICE_NAME);
#endif
    if (IS_ERR(cls)) {
        ret = PTR_ERR(cls);
        unregister_chrdev(major, DEVICE_NAME);
        return ret;
    }

    dev_ret = device_create(cls, NULL, MKDEV(major, 0), NULL, DEVICE_NAME);
    if (IS_ERR(dev_ret)) {
        ret = PTR_ERR(dev_ret);
        class_destroy(cls);
        unregister_chrdev(major, DEVICE_NAME);
        return ret;
    }

    gpio_base = ioremap(GPIO_BASE_ADDR, GPIO_MAP_SIZE);
    if (!gpio_base) {
        device_destroy(cls, MKDEV(major, 0));
        class_destroy(cls);
        unregister_chrdev(major, DEVICE_NAME);
        return -ENOMEM;
    }

    /* 7-segment output pins */
    gpio_set_func(DS_GPIO, 1);
    gpio_set_func(ST_CP_GPIO, 1);
    gpio_set_func(SH_CP_GPIO, 1);
    gpio_clear(DS_GPIO);
    gpio_clear(ST_CP_GPIO);
    gpio_clear(SH_CP_GPIO);

    atomic_set(&current_digit, 0);
    sseg_display_digit(0);

    ret = setup_button_irq();
    if (ret) {
        sseg_set_all(0);
        iounmap(gpio_base);
        gpio_base = NULL;
        device_destroy(cls, MKDEV(major, 0));
        class_destroy(cls);
        unregister_chrdev(major, DEVICE_NAME);
        return ret;
    }

    pr_info("Device created on /dev/%s, major=%d\n", DEVICE_NAME, major);
    return SUCCESS;
}

static void __exit sseg_exit(void)
{
    cleanup_button_irq();

    if (gpio_base) {
        sseg_set_all(0);
        iounmap(gpio_base);
        gpio_base = NULL;
    }

    device_destroy(cls, MKDEV(major, 0));
    class_destroy(cls);
    unregister_chrdev(major, DEVICE_NAME);

    pr_info("%s removed\n", DEVICE_NAME);
}

module_init(sseg_init);
module_exit(sseg_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Jinsung Kim lecture code + merged 7segment/button version");
MODULE_DESCRIPTION("7-segment driver merged with GPIO19 interrupt button control");
