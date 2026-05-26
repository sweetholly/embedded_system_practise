#include <stdio.h>
#include <string.h>
#include <fcntl.h>    // for open()
#include <unistd.h>   // for read(), write(), close()

int main(int argc, char **argv)
{
    int fd;
    int ret;
    char *msg = "Hello driver test";
    char buf[32] = {0};

    fd = open("/dev/hellodrv", O_RDWR);
    if (fd < 0) {
        printf("Device open error: /dev/hellodrv\n");
        return 1;
    }

    ret = write(fd, msg, strlen(msg) + 1);
    if (ret < 0) {
        printf("Device write error.\n");
        return 1;
    }

    ret = read(fd, buf, sizeof(buf));
    if (ret < 0) {
        printf("Device read error.\n");
        return 1;
    }

    printf("Data from the kernel driver module; %s\n", buf);

    close(fd);

    return 0;
}