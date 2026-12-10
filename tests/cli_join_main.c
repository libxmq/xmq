// Test driver for xmq_cli_join_argv: prints the joined command line.
#include <stdio.h>
#include "../src/main/c/xmq-cli-join.h"
int main(int argc, const char **argv)
{
    char error[1024];
    char *line = xmq_cli_join_argv(argc, argv, error, sizeof(error));
    if (!line)
    {
        printf("error: %s\n", error);
        return 1;
    }
    printf("%s\n", line);
    free(line);
    return 0;
}
