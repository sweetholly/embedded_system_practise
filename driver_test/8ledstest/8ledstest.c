#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#define print_usage() printf("usage: ./%s 32 (0 – 255) \n", argv[0]) 

int main(int argc, char **argv)
{
    int fd, ret;
    unsigned char bytedata;

    if (argc != 2) {
        print_usage();
        return -1;
    }
    if (atoi(argv[1]) < 0 || atoi(argv[1]) > 255) {
        print_usage();
        return -1;
    }
        
    bytedata = atoi(argv[1]);
    fd = open("/dev/8leds", O_WRONLY);
    
    if (fd < 0) {
        printf("dev open error: /dev/8leds\n");
        return -1;
    }
    
    ret = write(fd, &bytedata, sizeof(bytedata));
        
    if (ret < 0) {
        printf("dev write error \n");
        return -1;    
    }

}
