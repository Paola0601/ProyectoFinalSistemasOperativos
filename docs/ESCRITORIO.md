# Escritorio de miniOS

## Arranque y demostración

En Ubuntu o WSL 2, desde la copia de trabajo del escritorio:

    cd ~/proyectos/miniOS-escritorio
    make run

La ISO se construye en build/miniOS.iso. Arranca GRUB/Multiboot2 y
muestra la shell en el framebuffer. Escribe **desktop** y pulsa Enter.
En el escritorio, el puntero de la ventana de QEMU señala el punto exacto
del clic. Si el emulador solo ofrece PS/2 relativo, haz clic dentro de la
ventana para capturar el ratón y usa Ctrl+Alt+G para liberarlo.
Esc o el botón TERMINAL recuperan la shell.

1. Abre FILE.TXT. Escribe al final del archivo. Enter añade una línea y
   Retroceso borra el último carácter. Shift y Bloq Mayús cambian las letras.
   Ctrl+S guarda en RAMFS.
2. Cierra la ventana con X y vuelve a abrir el archivo para ver el cambio.
   WTEXT abre el mismo editor con FILE.TXT. FILE2.TXT abre otro archivo.
   El límite de cada archivo es 256 bytes y se pierde al reiniciar.
3. Abre BRICK y SNAKE. Los dos avanzan mientras el escritorio está abierto.
   Selecciona uno con clic. La barra azul identifica el foco y la gris
   identifica las ventanas inactivas. BRICK usa A/D o las flechas laterales.
   SNAKE usa WASD o las cuatro flechas. Tab cambia el foco.
4. Arrastra una barra de título y cierra una ventana con X. Si cierras un
   editor con cambios sin guardar, el escritorio indica que descartó el borrador.
5. Pulsa TERMINAL y ejecuta **cat FILE.TXT** para mostrar que el editor y la
   shell acceden al mismo RAMFS. Vuelve con **desktop** y sal con Esc.
6. Desde la shell puedes demostrar el contador compartido con
   **racetest protected**, el ciclo de dos hilos con **deadlocktest** y el
   caso sin ciclo con **deadlocktest safe**.

La misma ISO incluye **Consola VGA (recuperacion)** en el menú de GRUB.
Si GTK no funciona en WSL, ejecuta **make**, inicia QEMU con el siguiente
comando y elige esa opción antes de que termine la cuenta regresiva:

    qemu-system-i386 -accel tcg -cdrom build/miniOS.iso -m 128M -display curses -no-reboot

## Diagnóstico de los requisitos

Base integrada **9492a4b**, que añadió el PR #16 de procesos e IPC. El árbol
de trabajo del escritorio se creó aparte para conservar cambios locales de
ratón e historial del otro checkout. No se encontró AGENTS.md en la revisión
del repositorio. Validación en QEMU x86 TCG, 128 MiB.

| Función | Evidencia en archivos | Estado | Prueba |
| --- | --- | --- | --- |
| Kernel y arranque | src/boot.S, src/gdt.S, src/idt.c, boot/grub/grub.cfg | Probado | grub-file y arranque en ambos modos desde la misma ISO. Las variantes INT3 y UD2 produjeron diagnóstico serie. |
| Shell propia | src/shell.c, src/commands.c, src/desktop.c | Probado | qemu_smoke.py y retorno a shell en make test-gui. |
| Procesos y PCB | src/tasks.h, src/process.cpp, src/process_ipc.cpp | Parcial | qemu_processes.py pasó 107 comandos. PCB, pilas y buzones administrados dentro del kernel. Faltan procesos aislados de usuario. |
| Planificación | src/scheduler.cpp, src/pit.c | Probado | make test-scheduler verifica Round Robin preventivo y devoluciones de frames. |
| Hilos y sincronización | src/tasks.cpp, src/semaphore.cpp, src/mutex.cpp | Probado | make test-contexto, test-bloqueo y test-sincronizacion. Los dos hilos obtienen 20 incrementos con semáforo frente a 10 sin protección en el caso controlado. |
| Memoria y paginación | src/memory_map.c, src/frames.c, src/paging.c | Probado | meminfo, frametest y pagingtest. El último usa una traducción real de la MMU. Páginas de 4 KiB. |
| E/S | src/irq.c, src/keyboard.c, src/pit.c, src/desktop_mouse.c, src/framebuffer.c | Probado | qemu_irq.py y make test-gui prueban PIT, teclado PS/2, ratón IRQ12 y salida VGA/RGB. |
| Archivos virtuales | src/ramfs.c, src/ramfs_commands.c, src/desktop_apps.c | Parcial | qemu_ramfs_errors.py y edición con relectura desde shell. Existe RAMFS plano. La interfaz VFS por descriptores y directorios está pendiente. |
| Detección y gestión de deadlocks | src/deadlock.cpp, src/mutex.cpp, src/deadlock_demo.cpp | Probado | make test-deadlocks y qemu_deadlock_demo.py verifican ciclo, control sin ciclo y limpieza de pilas y propietarios. |

## Decisiones de la implementación

- boot/grub/grub.cfg carga el mismo kernel en el arranque normal y en el de
  recuperación. El encabezado Multiboot2 de src/boot.S admite framebuffer RGB
  y GRUB elige el modo según la entrada de su menú.
  src/framebuffer.c valida el tag 8 de Multiboot2, usa dirección física,
  dimensiones, pitch y canales de color y mapea sus páginas por encima de
  1 GiB con la interfaz de Romina. Admite RGB 24/32 bits con canales de 8 bits.
  QEMU se validó con una salida real de 640 × 480.
- src/vga.c conserva las celdas de la shell y las dibuja en RGB en esa ISO.
  src/desktop_draw.c contiene las primitivas recortadas y la fuente propia.
- src/desktop.c compone un fondo original, iconos, barra, ventanas y cursor.
  src/desktop_mouse.c usa src/vmmouse.c para recibir coordenadas absolutas
  en QEMU y conserva PS/2 como respaldo. La presentación se refresca
  cada cuatro ticks del PIT. Cada aplicación tiene estado y superficie
  independientes y solo la ventana con foco recibe las teclas.
- El editor y los juegos son aplicaciones internas, ejecutadas por turnos
  en el bucle del escritorio, en anillo 0. El planificador general conserva
  su política. La demo de ventanas ilustra concurrencia cooperativa sin
  afirmar aislamiento, ejecución en paralelo ni multitarea de usuario.
- La interfaz se inspira en la composición de la captura. Mantiene 4:3,
  azul petróleo, iconos de aplicación y documento arriba, barra oscura
  inferior y títulos azul/gris. El fondo original es un paisaje pixelado
  de montañas y un planeta. DOOM y FLAP muestran su estado pendiente.

## Orden de ampliación

| Orden | Funciones del video | Estado y dependencia |
| --- | --- | --- |
| 1 | Heap, reserva de varias páginas y permisos de usuario. Evaluar tablas recursivas. | Pendiente. El mapeo recursivo puede simplificar la edición de tablas virtuales cuando haya espacios de direcciones separados. El kernel actual usa acceso a sus tablas mediante identidad y puede mantenerlo mientras solo exista un directorio activo. |
| 2 | VFS con open/read/write/seek/close, directorios y FAT32 de solo lectura. | Parcial por RAMFS. Empezar por descriptores sobre RAMFS y después integrar un dispositivo de bloques en QEMU. |
| 3 | Ring 3, llamadas al sistema y cargador ELF32. Información de sistema ampliada. | Pendiente. Después de definir las páginas de usuario y la ABI. Empezar con una biblioteca C mínima para las apps propias y evaluar Newlib tras disponer de syscalls de archivos, memoria y consola. La shell actual ofrece info, meminfo y ps. |
| 4 | Pipes anónimas, FIFO con nombre y memoria compartida acotada. | Parcial por los buzones FIFO y las colas de espera existentes. El VFS y los espacios de usuario definen el ciclo de vida y los permisos. |
| 5 | FLAP, CHIP-8 y BASIC. | Pendiente. FLAP puede reutilizar superficies y eventos. CHIP-8 necesita ROMs autorizadas. BASIC queda con líneas numeradas, A–Z, LET, PRINT, GOTO, IF, INPUT y END, además de NEW, RUN, HELP y EXIT. El script actual admite print/sleep/send/recv/exit. |
| 6 | Port de DOOM y dos instancias. | Pendiente. Evaluar reproducibilidad de doomgeneric, licencia y datos permitidos, recursos por instancia y adaptación a la interfaz de tiempo, entrada, archivos y dibujo. |
| 7 | PCI/BAR, red, ICMP y eco UDP local; bocina y audio. | Pendiente. Elegir un dispositivo de red emulado y probar contra un entorno local. Bocina con melodía breve. AC’97 y depuración remota quedan como experimentos opcionales. |

## Evidencia

**make test-gui** arranca la ISO con salida gráfica en el dispositivo VGA
emulado y captura el framebuffer mediante QMP. Verifica movimiento y clic,
arrastre, cierre, barras de foco, entrada a la aplicación enfocada,
actualización de ambos juegos, guardado y reapertura, salida a shell por
botón y por Esc, y pruebas de memoria y deadlocks. Una segunda ejecución
selecciona recuperación VGA y comprueba que la shell sigue operativa.
Capturas y salida serie
quedan en build/test-results/. La captura manual de ratón en la ventana
GTK de WSLg se puede verificar con **make run**.
