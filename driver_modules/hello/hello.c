/*
* hello.c – The simplest kernel module.
*/
#include <linux/module.h> /* Needed by all modules */
#include <linux/printk.h> /* Needed for pr_info() */


/*
    - 커널 모듈(드라이버 등)이 커널에 적재될 때 가장 먼저 실행되는 초기화 함수
    - insmod 명령 등으로 모듈을 로드하면 자동으로 호출되어 모듈을 등록하고 
      초기 설정(메모리 할당, 디바이스 등록 등)을 수행
*/
int init_module(void) // 실행 시 자동 실행
{
    pr_info("Hello World!\n");
    /* A non-0 return means init_module() failed */
    return 0;
}

void cleanup_module(void)
{
    pr_info("Goodbye World!\n");    //로그 메시지 생성
}


MODULE_LICENSE("GPL");