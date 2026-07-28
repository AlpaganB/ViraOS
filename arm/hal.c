void hal_print(const char* message) {
    volatile unsigned int* uart = (volatile unsigned int*)0x09000000;
    while (*message) {
        if (*message == '\n') {
            *uart = '\r';
        }
        *uart = *message;
        message++;
    }
}

void hal_clear(void) {
    hal_print("\033[2J\033[H");
}

void hal_delay(unsigned int ms) {
    for (volatile unsigned int i = 0; i < ms * 100000; i++);
}

extern void task_yield(void);

char hal_get_key(void) {
    volatile unsigned int* uart_dr = (volatile unsigned int*)0x09000000;
    volatile unsigned int* uart_fr = (volatile unsigned int*)0x09000018;
    while (*uart_fr & (1 << 4)) {
        task_yield();
    }
    return (char)(*uart_dr & 0xFF);
}

void hal_reboot(void) {
    hal_print("Reboot not supported on ARM. Hanging...\n");
    while (1);
}
