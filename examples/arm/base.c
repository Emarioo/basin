
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

// extern size_t write(int fd, void* buf, size_t count);

char* my_var;

int main() {
    my_var = "Hello!\n";
    printf("Hello!\n");
    // write(1, "Hello", 5);
    return 0;
}
