static unsigned short* const vga_buffer = (unsigned short*)0xB8000;
static int cursor_x = 0;
static int cursor_y = 0;

static inline unsigned char inb(unsigned short port) {
#if defined(__i386__) || defined(__x86_64__)
    unsigned char result;
    __asm__ volatile("inb %1, %0" : "=a"(result) : "Nd"(port));
    return result;
#else
    (void)port;
    return 0;
#endif
}

static inline void outb(unsigned short port, unsigned char data) {
#if defined(__i386__) || defined(__x86_64__)
    __asm__ volatile("outb %0, %1" : : "a"(data), "Nd"(port));
#else
    (void)port;
    (void)data;
#endif
}

static const char scancode_table[128] = {
    0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0,
    '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' '
};

void hal_clear(void) {
    for (int i = 0; i < 80 * 25; i++) {
        vga_buffer[i] = (unsigned short)(' ' | (0x07 << 8));
    }
    cursor_x = 0;
    cursor_y = 0;
}

void hal_print(const char* message) {
    while (*message) {
        if (*message == '\n') {
            cursor_x = 0;
            cursor_y++;
        } else if (*message == '\b') {
            if (cursor_x > 0) {
                cursor_x--;
            }
        } else {
            int index = cursor_y * 80 + cursor_x;
            vga_buffer[index] = (unsigned short)((*message) | (0x07 << 8));
            cursor_x++;
            if (cursor_x >= 80) {
                cursor_x = 0;
                cursor_y++;
            }
        }
        if (cursor_y >= 25) {
            for (int y = 0; y < 24; y++) {
                for (int x = 0; x < 80; x++) {
                    vga_buffer[y * 80 + x] = vga_buffer[(y + 1) * 80 + x];
                }
            }
            for (int x = 0; x < 80; x++) {
                vga_buffer[24 * 80 + x] = (unsigned short)(' ' | (0x07 << 8));
            }
            cursor_y = 24;
        }
        message++;
    }
}

void hal_delay(unsigned int ms) {
    for (volatile unsigned int i = 0; i < ms * 100000; i++);
}

extern void task_yield(void);

char hal_get_key(void) {
    while (1) {
        task_yield();
        if (inb(0x64) & 1) {
            unsigned char scancode = inb(0x60);
            if (!(scancode & 0x80)) {
                if (scancode < 128) {
                    char c = scancode_table[scancode];
                    if (c) {
                        return c;
                    }
                }
            }
        }
    }
}

void hal_reboot(void) {
    outb(0x64, 0xFE);
}

struct gdt_entry {
    unsigned short limit_low;
    unsigned short base_low;
    unsigned char base_middle;
    unsigned char access;
    unsigned char granularity;
    unsigned char base_high;
} __attribute__((packed));

struct gdt_ptr {
    unsigned short limit;
    unsigned int base;
} __attribute__((packed));

static struct gdt_entry gdt[3];
static struct gdt_ptr gp;

static void gdt_set_gate(int num, unsigned int base, unsigned int limit, unsigned char access, unsigned char gran) {
    gdt[num].base_low = (unsigned short)(base & 0xFFFF);
    gdt[num].base_middle = (unsigned char)((base >> 16) & 0xFF);
    gdt[num].base_high = (unsigned char)((base >> 24) & 0xFF);
    gdt[num].limit_low = (unsigned short)(limit & 0xFFFF);
    gdt[num].granularity = (unsigned char)((limit >> 16) & 0x0F);
    gdt[num].granularity |= (unsigned char)(gran & 0xF0);
    gdt[num].access = access;
}

static void gdt_flush(void) {
#if defined(__i386__) || defined(__x86_64__)
    __asm__ volatile(
        "mov $0x10, %ax\n"
        "mov %ax, %ds\n"
        "mov %ax, %es\n"
        "mov %ax, %fs\n"
        "mov %ax, %gs\n"
        "mov %ax, %ss\n"
        "ljmp $0x08, $.reload_cs\n"
        ".reload_cs:\n"
    );
#endif
}

void gdt_init(void) {
    gp.limit = (sizeof(struct gdt_entry) * 3) - 1;
    gp.base = (unsigned int)(unsigned long)gdt;
    gdt_set_gate(0, 0, 0, 0, 0);
    gdt_set_gate(1, 0, 0xFFFFFFFF, 0x9A, 0xCF);
    gdt_set_gate(2, 0, 0xFFFFFFFF, 0x92, 0xCF);
#if defined(__i386__) || defined(__x86_64__)
    __asm__ volatile("lgdt %0" : : "m"(gp));
#endif
    gdt_flush();
}
