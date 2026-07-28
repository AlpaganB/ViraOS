CC_X86 = x86_64-elf-gcc
AS_X86 = nasm
QEMU_X86 = qemu-system-i386

CC_ARM = aarch64-elf-gcc
QEMU_ARM = qemu-system-aarch64

OBJCOPY_X86 = x86_64-elf-objcopy
OBJCOPY_ARM = aarch64-elf-objcopy

CFLAGS = -std=gnu99 -ffreestanding -O2 -Wall -Wextra

.PHONY: all run-x86 run-arm clean

all:
	@echo "make run-x86 | make run-arm | make clean"

initrd.tar:
	mkdir -p files
	echo "Welcome to ViraOS Ramfs!" > files/welcome.txt
	echo "Developed by Alpagan Barut." > files/credits.txt
	cd files && COPYFILE_DISABLE=1 tar --format ustar -cf ../initrd.tar welcome.txt credits.txt

initrd_x86.o: initrd.tar
	$(OBJCOPY_X86) -I binary -O elf32-i386 -B i386 initrd.tar initrd_x86.o

initrd_arm.o: initrd.tar
	$(OBJCOPY_ARM) -I binary -O elf64-littleaarch64 -B aarch64 initrd.tar initrd_arm.o

boot_x86.o: x86/boot.asm
	$(AS_X86) -f elf32 x86/boot.asm -o boot_x86.o

hal_x86.o: x86/hal.c
	$(CC_X86) -m32 $(CFLAGS) -c x86/hal.c -o hal_x86.o

kernel_x86.o: kernel/kernel.c
	$(CC_X86) -m32 $(CFLAGS) -DARCH_X86 -c kernel/kernel.c -o kernel_x86.o

kernel_x86.bin: boot_x86.o hal_x86.o kernel_x86.o initrd_x86.o
	$(CC_X86) -m32 -T x86/linker.ld -o kernel_x86.bin -ffreestanding -O2 -nostdlib boot_x86.o kernel_x86.o hal_x86.o initrd_x86.o -Wl,-m,elf_i386

run-x86: kernel_x86.bin
	$(QEMU_X86) -kernel kernel_x86.bin

boot_arm.o: arm/boot.s
	$(CC_ARM) $(CFLAGS) -c arm/boot.s -o boot_arm.o

hal_arm.o: arm/hal.c
	$(CC_ARM) $(CFLAGS) -mgeneral-regs-only -c arm/hal.c -o hal_arm.o

kernel_arm.o: kernel/kernel.c
	$(CC_ARM) $(CFLAGS) -DARCH_ARM -mgeneral-regs-only -c kernel/kernel.c -o kernel_arm.o

kernel_arm.bin: boot_arm.o hal_arm.o kernel_arm.o initrd_arm.o
	$(CC_ARM) -T arm/linker.ld -o kernel_arm.bin -ffreestanding -O2 -nostdlib boot_arm.o kernel_arm.o hal_arm.o initrd_arm.o

run-arm: kernel_arm.bin
	$(QEMU_ARM) -machine virt -cpu cortex-a57 -nographic -kernel kernel_arm.bin

clean:
	rm -rf *.o *.bin initrd.tar files
