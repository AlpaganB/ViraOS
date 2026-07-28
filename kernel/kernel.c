extern void hal_print(const char* message);
extern void hal_clear(void);
extern void hal_delay(unsigned int ms);
extern char hal_get_key(void);
extern void hal_reboot(void);

#ifdef ARCH_X86
extern void gdt_init(void);
#endif

extern void switch_context(void** old_sp, void* new_sp);

extern unsigned char _binary_initrd_tar_start[];
extern unsigned char _binary_initrd_tar_end[];

int strcmp(const char* s1, const char* s2) {
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return *(const unsigned char*)s1 - *(const unsigned char*)s2;
}

void print_hex(unsigned int val) {
    char buf[9];
    buf[8] = '\0';
    for (int i = 7; i >= 0; i--) {
        int digit = val & 0xF;
        if (digit < 10) {
            buf[i] = '0' + digit;
        } else {
            buf[i] = 'a' + (digit - 10);
        }
        val >>= 4;
    }
    hal_print("0x");
    hal_print(buf);
}

void print_dec_helper(unsigned int val) {
    if (val == 0) {
        return;
    }
    print_dec_helper(val / 10);
    char c = (char)('0' + (val % 10));
    char str[2] = {c, '\0'};
    hal_print(str);
}

void print_dec(unsigned int val) {
    if (val == 0) {
        hal_print("0");
    } else {
        print_dec_helper(val);
    }
}

unsigned int parse_octal(const char* str, int size) {
    unsigned int val = 0;
    for (int i = 0; i < size; i++) {
        if (str[i] == '\0' || str[i] == ' ') {
            break;
        }
        val = val * 8 + (str[i] - '0');
    }
    return val;
}

void tar_list(void) {
    unsigned char* ptr = _binary_initrd_tar_start;
    while (ptr < _binary_initrd_tar_end) {
        if (ptr[0] == '\0') {
            break;
        }
        unsigned int size = parse_octal((const char*)(ptr + 124), 12);
        hal_print("  ");
        hal_print((const char*)ptr);
        hal_print(" (");
        print_dec(size);
        hal_print(" bytes)\n");
        ptr += 512 + ((size + 511) & ~511);
    }
}

void tar_read(const char* filename) {
    unsigned char* ptr = _binary_initrd_tar_start;
    while (ptr < _binary_initrd_tar_end) {
        if (ptr[0] == '\0') {
            break;
        }
        unsigned int size = parse_octal((const char*)(ptr + 124), 12);
        if (strcmp((const char*)ptr, filename) == 0) {
            unsigned char* data = ptr + 512;
            for (unsigned int i = 0; i < size; i++) {
                char str[2] = {(char)data[i], '\0'};
                hal_print(str);
            }
            hal_print("\n");
            return;
        }
        ptr += 512 + ((size + 511) & ~511);
    }
    hal_print("File not found.\n");
}

struct heap_block {
    unsigned int size;
    int free;
    struct heap_block* next;
} __attribute__((aligned(16)));

#define HEAP_SIZE 32768
static unsigned char heap_memory[HEAP_SIZE] __attribute__((aligned(16)));
static struct heap_block* free_list = (struct heap_block*)heap_memory;

void heap_init(void) {
    free_list->size = HEAP_SIZE - sizeof(struct heap_block);
    free_list->free = 1;
    free_list->next = 0;
}

void* kmalloc(unsigned int size) {
    size = (size + 15) & ~15;
    struct heap_block* curr = free_list;
    while (curr) {
        if (curr->free && curr->size >= size) {
            if (curr->size > size + sizeof(struct heap_block) + 4) {
                struct heap_block* next_block = (struct heap_block*)((unsigned char*)curr + sizeof(struct heap_block) + size);
                next_block->size = curr->size - size - sizeof(struct heap_block);
                next_block->free = 1;
                next_block->next = curr->next;
                curr->size = size;
                curr->next = next_block;
            }
            curr->free = 0;
            return (void*)((unsigned char*)curr + sizeof(struct heap_block));
        }
        curr = curr->next;
    }
    return 0;
}

void kfree(void* ptr) {
    if (!ptr) return;
    struct heap_block* block = (struct heap_block*)((unsigned char*)ptr - sizeof(struct heap_block));
    if (block->free) return;
    block->free = 1;
    struct heap_block* curr = free_list;
    while (curr) {
        if (curr->free && curr->next && curr->next->free) {
            curr->size += sizeof(struct heap_block) + curr->next->size;
            curr->next = curr->next->next;
        } else {
            curr = curr->next;
        }
    }
}

struct task {
    int id;
    void* stack_ptr;
    int state;
};

#define MAX_TASKS 4
static struct task task_list[MAX_TASKS];
static unsigned char task_stacks[MAX_TASKS][4096] __attribute__((aligned(16)));
static int current_task_id = 0;
static int scheduler_active = 0;

void task_create(int id, void (*entry)(void)) {
    unsigned char* stack_base = task_stacks[id];
    unsigned int stack_size = 4096;
#ifdef ARCH_X86
    unsigned int* stack = (unsigned int*)(stack_base + stack_size);
    stack--;
    *stack = (unsigned int)entry;
    stack--;
    *stack = 0;
    stack--;
    *stack = 0;
    stack--;
    *stack = 0;
    stack--;
    *stack = 0;
    task_list[id].stack_ptr = (void*)stack;
#else
    unsigned long long* stack = (unsigned long long*)(stack_base + stack_size);
    stack -= 12;
    stack[0] = 0;
    stack[1] = 0;
    stack[2] = 0;
    stack[3] = 0;
    stack[4] = 0;
    stack[5] = 0;
    stack[6] = 0;
    stack[7] = 0;
    stack[8] = 0;
    stack[9] = 0;
    stack[10] = 0;
    stack[11] = (unsigned long long)entry;
    task_list[id].stack_ptr = (void*)stack;
#endif
    task_list[id].id = id;
    task_list[id].state = 1;
}

void task_yield(void) {
    if (!scheduler_active) return;
    int prev_id = current_task_id;
    int next_id = (current_task_id + 1) % MAX_TASKS;
    while (task_list[next_id].state != 1) {
        next_id = (next_id + 1) % MAX_TASKS;
        if (next_id == current_task_id) return;
    }
    current_task_id = next_id;
    switch_context(&task_list[prev_id].stack_ptr, task_list[next_id].stack_ptr);
}

void run_shell(void) {
    char cmd[64];
    int len = 0;
    hal_print("ViraOS Interactive Shell\n");
    hal_print("Commands: help, version, clear, heap, ls, cat <file>, reboot\n\n");
    hal_print("> ");
    while (1) {
        char c = hal_get_key();
        if (c == '\n') {
            hal_print("\n");
            cmd[len] = '\0';
            if (len > 0) {
                char* arg = 0;
                for (int i = 0; i < len; i++) {
                    if (cmd[i] == ' ') {
                        cmd[i] = '\0';
                        arg = &cmd[i + 1];
                        break;
                    }
                }
                if (strcmp(cmd, "help") == 0) {
                    hal_print("Available commands:\n");
                    hal_print("  help    - Show this help message\n");
                    hal_print("  version - Print OS version\n");
                    hal_print("  clear   - Clear screen\n");
                    hal_print("  heap    - Show heap stats\n");
                    hal_print("  ls      - List files in Ramfs\n");
                    hal_print("  cat     - Print file content\n");
                    hal_print("  reboot  - Reboot the system\n");
                } else if (strcmp(cmd, "version") == 0) {
                    hal_print("ViraOS v0.1.0\n");
                } else if (strcmp(cmd, "clear") == 0) {
                    hal_clear();
                } else if (strcmp(cmd, "ls") == 0) {
                    tar_list();
                } else if (strcmp(cmd, "cat") == 0) {
                    if (arg) {
                        tar_read(arg);
                    } else {
                        hal_print("Usage: cat <filename>\n");
                    }
                } else if (strcmp(cmd, "heap") == 0) {
                    unsigned int free_count = 0;
                    unsigned int free_size = 0;
                    struct heap_block* curr = free_list;
                    while (curr) {
                        if (curr->free) {
                            free_count++;
                            free_size += curr->size;
                        }
                        curr = curr->next;
                    }
                    hal_print("Heap Status:\n");
                    hal_print("  Total size: ");
                    print_dec(HEAP_SIZE);
                    hal_print(" bytes\n  Free blocks: ");
                    print_dec(free_count);
                    hal_print("\n  Free memory: ");
                    print_dec(free_size);
                    hal_print(" bytes\n");
                } else if (strcmp(cmd, "reboot") == 0) {
                    hal_print("Initiating reboot...\n");
                    hal_delay(50);
                    hal_reboot();
                } else {
                    hal_print("Unknown command: ");
                    hal_print(cmd);
                    hal_print("\n");
                }
            }
            len = 0;
            hal_print("> ");
        } else if (c == '\b') {
            if (len > 0) {
                len--;
                hal_print("\b \b");
            }
        } else if (len < 63) {
            cmd[len++] = c;
            char echo[2] = {c, '\0'};
            hal_print(echo);
        }
    }
}

static void background_task(void) {
    while (1) {
        void* temp = kmalloc(32);
        kfree(temp);
        task_yield();
    }
}

void kernel_main(void) {
#ifdef ARCH_X86
    gdt_init();
#endif
    hal_clear();
    hal_print("========================================\n");
    hal_print("  ViraOS Kernel Booting...\n");
    hal_print("========================================\n\n");
    hal_print("Initializing system modules...\n");
    hal_delay(15);
    heap_init();
    hal_print("Heap memory manager initialized.\n");
#ifdef ARCH_X86
    hal_print("Platform detected: x86 (32-bit Multiboot)\n");
#elif defined(ARCH_ARM)
    hal_print("Platform detected: ARM64 (AArch64)\n");
#endif
    hal_print("Kernel load address: ");
#ifdef ARCH_X86
    print_hex(0x100000);
#else
    print_hex(0x40000000);
#endif
    hal_print("\n");
    hal_print("System status: Ready.\n\n");
    hal_delay(15);
    task_create(0, run_shell);
    task_create(1, background_task);
    scheduler_active = 1;
    run_shell();
}
