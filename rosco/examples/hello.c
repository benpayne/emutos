/* Example program for EmuTOS: prints its arguments and some system facts,
 * then reads a line and writes a file. Build with: rosco/dk make -C rosco/examples
 */
#include <stdio.h>
#include <stdlib.h>
#include <osbind.h>

int main(int argc, char **argv)
{
    char name[40];
    FILE *f;
    int i;

    printf("Hello from a cross-compiled program!\n");
    for (i = 1; i < argc; i++)
        printf("  argument %d: %s\n", i, argv[i]);
    printf("Largest free block: %ld bytes\n", Malloc(-1L));
    printf("What is your name? ");
    fflush(stdout);
    if (!fgets(name, sizeof name, stdin))
        return 1;
    printf("Hi, %s", name);
    if ((f = fopen("name.txt", "w")) == NULL) {
        perror("name.txt");
        return 1;
    }
    fprintf(f, "%s", name);
    fclose(f);
    return 0;
}
