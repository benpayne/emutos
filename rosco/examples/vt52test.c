/* Exercises the console: colours, editing, scrolling, wrapping, Vsync() */
#include <osbind.h>
#include <stdio.h>

static long ticks(void) { return *(volatile long *)0x4ba; }

int main(void)
{
    long t, n;
    int i;

    printf("\033E\033v");
    for (i = 0; i < 16; i++)
        printf("\033b%c colour %2d \033p reverse \033q\033b%c \033c%c   \033c%c\r\n",
               32 + i, i, 32 + 15, 32 + i, 32);
    printf("line A\r\nline B\r\nline C\r\n\033A\033A\033L<inserted>\r\n\033M\033B");
    printf("12345678\033D\033D\033D\033Kxy\r\n");
    for (i = 0; i < 125; i++)
        (void)putchar('0' + i % 10);
    printf("\r\n");
    fflush(stdout);
    t = Supexec(ticks);
    for (i = 0; i < 50; i++)
        Vsync();
    t = Supexec(ticks) - t;
    printf("50 Vsyncs: %ld ms (should be 1000)\r\n", t * 5);
    fflush(stdout);
    printf("Press a key for the scroll test");
    fflush(stdout);
    Cnecin();
    printf("\r\n");
    fflush(stdout);
    t = Supexec(ticks);
    for (n = 0; n < 40; n++)
        Cconws("scroll test\r\n");
    t = Supexec(ticks) - t;
    printf("40 lines: %ld ms\r\n", t * 5);
    return 0;
}
