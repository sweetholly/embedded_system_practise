#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define DEV_PATH "/dev/button"

int main(void)
{
    int fd;
    uint8_t digit = 0;

    fd = open(DEV_PATH, O_RDWR);
    if (fd < 0) {
        perror("open");
        return 1;
    }

    if (write(fd, &digit, sizeof(digit)) < 0) {
        perror("write");
        close(fd);
        return 1;
    }

    printf("Button test started. Press GPIO19 button. Ctrl+C to exit.\n");

    while (1) {
        if (read(fd, &digit, sizeof(digit)) < 0) {
            perror("read");
            close(fd);
            return 1;
        }
        printf("button pressed -> digit %u\n", digit);
        fflush(stdout);
    }

    close(fd);
    return 0;
}
