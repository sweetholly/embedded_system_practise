#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdint.h>

#include <sys/ioctl.h>

#define LCD_MAGIC 0xBD
#define LCD_CLEAR _IO(LCD_MAGIC, 0)

static inline void remove_newline(char *str)
{
    int i;
    for (i = 0; i < strlen(str); i++) {
        if (str[i] == '\n') {
            str[i] = 0;
        }
    }
}

int main(void)
{
    char sbuf[33] = {0,};
    int fd, res;

    fd = open("/dev/lcd", O_WRONLY);
    if (fd < 0) {
        printf("Failed to open the device, /dev/lcd \n");
        return 1;
    }

    while (1) {
        printf("Enter text to display on LCD1602, "
               "or 'clear' to clear lcd, or 'exit' to terminate.\n");
        fgets(sbuf, sizeof(sbuf), stdin);

        remove_newline(sbuf);

        if (strcmp(sbuf, "exit") == 0) {
            break;
        } else if (strcmp(sbuf, "clear") == 0) {
            res = ioctl(fd, LCD_CLEAR, NULL);
            if (res != 0) {
                printf("Failed to clear LCD1602\n");
                break;
            }
        } else {
            res = write(fd, sbuf, strlen(sbuf));
            if (res < 0) {
                printf("Failed to write the text to LCD1602\n");
            }
        }
    }

    close(fd);

    return 0;
}
