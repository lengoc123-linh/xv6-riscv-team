#include "kernel/types.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
    printf("[USER] Request to start Guest\n");

    int ret = vmrun();

    if(ret == -2)
    {
        printf("[USER] Guest is busy\n");
        exit(1);
    }

    if(ret < 0)
    {
        printf("[USER] Guest execution FAILED\n");
        exit(1);
    }

    printf("[USER] Guest execution PASS\n");

    exit(0);
}