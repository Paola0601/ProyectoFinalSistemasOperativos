# miniOS educativo

Base x86 de 32 bits en C + Assembly, cargada por GRUB/Multiboot2.

## Compilar y ejecutar en Ubuntu / WSL

Herramientas: GCC con soporte -m32, binutils, make, grub-mkrescue,
xorriso y qemu-system-i386. El arranque actual usa GAS (boot.S), no NASM.

```sh
make -B
grub-file --is-x86-multiboot2 build/kernel.elf
make run
```

Si la ventana grafica no funciona en WSL:

```sh
qemu-system-i386 -accel tcg -cdrom build/miniOS.iso -m 128M -display curses -no-reboot
```

`make run-nox` muestra salida serie, pero por ahora NO recibe entrada serie:
la shell lee el teclado PS/2 emulado. No instalar el miniOS en el disco real.

Comandos: `help`, `info`, `echo texto`, `clear`. Lineas de hasta 127
caracteres; si se excede el limite, se rechaza toda la orden. Retroceso permite editar.
Espacios y tabulaciones separan comando y argumentos; distingue mayusculas.

La base no implementa todavia procesos, planificacion, paginacion, archivos
ni deadlocks. Ver `docs/CONSOLA.md` para integrar nuevos comandos.
