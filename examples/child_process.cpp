#include <unistd.h>

int main() {
    pid_t child = fork();

    if (child == -1) {
        return 1;
    }

    if (child == 0) {
        while (true) {
            sleep(1);
        }
    }

    // The parent exits, but the child keeps the output pipe open.
    return 0;
}
