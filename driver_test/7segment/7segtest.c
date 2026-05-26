#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>
#include <sys/ioctl.h>

#define SSEG_MAGIC 0xBC
#define SSEG_SET_ALL   _IO(SSEG_MAGIC, 0)
#define SSEG_SET_CLEAR _IO(SSEG_MAGIC, 1)

#define print_usage() \
    printf("usage: %s (0-9, -1:ON_ALL, -2:OFF_ALL) \n", argv[0])

int main(int argc, char **argv)
{
    int ret;
    int fd;
    int8_t bval;

    if (argc != 2) {
        print_usage();
        return 1;
    }

    bval = (int8_t)atoi(argv[1]);
    if (bval < -2 || bval > 9) {
        print_usage();
        return 1;
    }

    fd = open("/dev/7segment", O_WRONLY);
    if (fd < 0) {
        printf("error: open /dev/7segment\n");
        return 1;
    }

    if (bval == -1) {
        ioctl(fd, SSEG_SET_ALL, 0);
    } else if (bval == -2) {
        ioctl(fd, SSEG_SET_CLEAR, 0);
    } else {
        ret = write(fd, &bval, sizeof(bval));
        if (ret < 0) {
            printf("error: write to /dev/7segment\n");
            close(fd);
            return 1;
        }
    }

    close(fd);
    return 0;
}
