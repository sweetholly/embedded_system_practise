#include<stdio.h>
#include<stdlib.h>
#include <unistd.h>
#include <fcntl.h>

#define print_usage() printf("usage: %s(0,1)\n", argv[0]);

int main(int argc, char **argv){
    int fd, ret;
    unsigned char bytedata;

    if(argc != 2){
        print_usage();
        return -1;
    }
    bytedata = atoi(argv[1]);
    if (bytedata != 0 && bytedata != 1){
        print_usage();
        return -1;
    }

    fd = open("/dev/led", O_WRONLY);
    if(fd < 0){
        perror("Failed to open device file");
        return -1;
    }

    ret = write(fd, &bytedata, sizeof(bytedata));
    if(ret < 0){
        perror("Failed to write to device file");
        close(fd);
        return -1;
    }

    close(fd);
    return 0;
}