# Escritorio de miniOS

## Arranque y demostración

En Ubuntu o WSL 2, desde la copia de trabajo del escritorio:

    cd ~/proyectos/miniOS
    make run

La ISO se construye en build/miniOS.iso. Arranca GRUB/Multiboot2 y
abre el escritorio. Desde Consola, escribe **desktop** para volver.
En el escritorio, el puntero de la ventana de QEMU señala el punto exacto
del clic. Si el emulador solo ofrece PS/2 relativo, haz clic dentro de la
ventana para capturar el ratón y usa Ctrl+Alt+G para liberarlo.
Esc o el botón **CONSOLA** abren la consola de texto.

1. Abre FILE.TXT. Escribe al final del archivo. Enter añade una línea y
   Retroceso borra el último carácter. Shift y Bloq Mayús cambian las letras.
   Ctrl+S guarda el archivo y sincroniza RAMFS si hay un disco dedicado.
2. Cierra la ventana con X y vuelve a abrir el archivo para ver el cambio.
   **Bloc de notas** abre el editor con FILE.TXT. FILE2.TXT abre otro archivo.
   Cada archivo admite hasta 256 bytes en V1 o 480 en V2.
3. Abre BRICK y SNAKE. Los dos avanzan mientras el escritorio está abierto.
   Selecciona uno con clic. La barra azul identifica el foco y la gris
   identifica las ventanas inactivas. BRICK usa A/D o las flechas laterales.
   SNAKE usa WASD o las cuatro flechas. Tab cambia el foco.
4. Escribe **start snake** en la shell para abrir el juego directamente.
   Dentro de **TERM** puedes lanzar **start flap** o **start brick** si hay una
   ventana libre. Flap se controla con Espacio o Flecha arriba.
5. Arrastra una barra de título y cierra una ventana con X. Si cierras un
   editor con cambios sin guardar, el escritorio indica que descartó el borrador.
6. Pulsa **CONSOLA** y ejecuta **cat FILE.TXT** para mostrar que el editor y la
   shell acceden al mismo RAMFS. Vuelve con **desktop** y sal con Esc.
7. Desde la shell puedes demostrar el contador compartido con
   **racetest protected**, el ciclo de dos hilos con **deadlocktest** y el
   caso sin ciclo con **deadlocktest safe**.

La misma ISO incluye **Consola VGA (recuperacion)** en el menú de GRUB.
Si GTK no funciona en WSL, ejecuta **make**, inicia QEMU con el siguiente
comando, pulsa **Esc** durante la espera de GRUB y elige la opción de recuperación.

    qemu-system-i386 -accel tcg -cdrom build/miniOS.iso -m 128M -display curses -no-reboot

## Herramientas de la sesión

- En la shell, **history** muestra hasta 16 comandos recientes. Flecha arriba
  recupera un comando y flecha abajo vuelve al borrador. El historial también
  registra los comandos ejecutados en TERM y vive en RAM.
- **FILES** muestra el contenido de la carpeta actual. **Nueva** crea un
  archivo de texto y **Carpeta** crea un directorio. Clic o Enter abre una
  entrada, y Retroceso sube un nivel. **Recientes** muestra hasta cinco
  archivos abiertos en esta sesión. RAMFS admite hasta 16 entradas en V1 y 24 en V2 entre
  carpetas y archivos, rutas relativas de hasta 31 caracteres y archivos
  de hasta 256 o 480 bytes según el volumen. Se pueden usar extensiones como .txt, .md y .mini.
- **TERM** y **TERM2** tienen ventanas y entradas independientes. Comparten
  los archivos y los comandos breves del miniOS. Para ejecutar programas de
  consola con **run** o **start**, vuelve a la shell principal. En una
  ventana, **start snake**, **start brick** y **start flap** abren juegos.
- **MONITOR** muestra PID, estados y ticks reales de los PCB. Cada juego
  abierto tiene un proceso del kernel con PCB, hilo y pila propios. En el
  escritorio los juegos ceden cooperativamente después de actualizarse.
  Al cerrar un juego aparece como Exited en **ps** y se libera su pila.
- La shell ofrece **help procesos** y **help archivos**. **spawn counter 5**
  asigna el PID automáticamente, **start** ejecuta lo preparado y **wait PID**
  consulta la salida. **start** sin argumentos ejecuta el grupo preparado.
- Se pueden abrir hasta tres ventanas simultáneas.


Con **make run**, QEMU abre el disco virtual dedicado **.minios-data.img**.
**Ctrl+S** en el editor guarda allí los archivos. Después de usar **write**,
**touch**, **append** o **rm** en la shell o TERM, ejecuta **syncfs** para
guardar los cambios. El siguiente arranque carga la última copia válida.
Sin el disco, la consola y RAMFS funcionan durante la sesión.

El disco queda junto al Makefile y se conserva tras **make clean**. Mantén
el archivo **.minios-data.img** para recuperar tus datos. **make test-storage**
prueba el reinicio, la recuperación de la copia anterior cuando la más
reciente tiene fallos y el rechazo de un disco sin la firma de miniOS.

Los scripts actuales se pueden escribir en el editor y ejecutar con
**run script nombre** desde la shell. Admiten **print**, **sleep**, **send**, **recv** y **exit**.

## Leer la salida anterior

Usa **RePág / AvPág** o la rueda para recorrer la salida y **Fin** para
volver abajo. **Shift + ↑ / ↓** mueve una línea en la shell. En **TERM** y
**TERM2**, también puedes usar las flechas solas. En la shell, las flechas
solas siguen recuperando comandos. La shell conserva hasta 128 líneas.
Cada ventana TERM conserva hasta 4 KiB de salida. Escribir vuelve a la salida
actual y **clear** borra el historial.

## Ventanas y barra inferior

- El botón **+** en el título maximiza la ventana. Pulsa **=** para recuperar
  su tamaño y posición anteriores. **-** la minimiza sin perder su estado.
- La barra inferior incluye accesos a **TERM** y **FILES** y un botón por
  ventana abierta. Pulsa ese botón para enfocarla o recuperar una minimizada.
  **SHELL** vuelve a la consola principal.
- **F11** muestra la aplicación enfocada en pantalla completa. F11 o Esc
  vuelven a la vista anterior. En un juego se conserva la proporción al ampliar.
  TERM y TERM2 mantienen el tamaño de letra y ajustan las filas y columnas al
  espacio disponible.
- Al maximizar **FILES**, el panel lateral presenta **Raíz**, **Recientes**
  y **Subir un nivel**. La ruta aparece arriba. La lista muestra nombre,
  tipo y tamaño en bytes y conserva los controles **Nueva nota** y **Carpeta**.

## Diagnóstico de los requisitos

Base integrada **9492a4b**, que añadió el PR #16 de procesos e IPC. El árbol
de trabajo del escritorio se creó aparte para conservar cambios locales de
ratón e historial del otro checkout. No se encontró AGENTS.md en la revisión
del repositorio. Validación en QEMU x86 TCG, 128 MiB.

| Función | Evidencia en archivos | Estado | Prueba |
| --- | --- | --- | --- |
| Kernel y arranque | src/boot.S, src/gdt.S, src/idt.c, boot/grub/grub.cfg | Probado | grub-file y arranque en ambos modos desde la misma ISO. Las variantes INT3 y UD2 produjeron diagnóstico serie. |
| Shell propia | src/shell.c, src/commands.c, src/desktop.c | Probado | qemu_smoke.py y retorno a shell en make test-gui. |
| Procesos y PCB | src/tasks.h, src/process.cpp, src/process_ipc.cpp | Parcial | qemu_processes.py pasó 107 comandos. PCB, pilas y buzones administrados dentro del kernel. También se ven juegos con PID y pila. Faltan procesos aislados de usuario. |
| Planificación | src/scheduler.cpp, src/pit.c | Probado | make test-scheduler verifica Round Robin preventivo y devoluciones de frames. |
| Hilos y sincronización | src/tasks.cpp, src/semaphore.cpp, src/mutex.cpp | Probado | make test-contexto, test-bloqueo y test-sincronizacion. Los dos hilos obtienen 20 incrementos con semáforo frente a 10 sin protección en el caso controlado. |
| Memoria y paginación | src/memory_map.c, src/frames.c, src/paging.c | Probado | meminfo, frametest y pagingtest. El último usa una traducción real de la MMU. Páginas de 4 KiB. |
| E/S | src/irq.c, src/keyboard.c, src/pit.c, src/desktop_mouse.c, src/framebuffer.c | Probado | qemu_irq.py y make test-gui prueban PIT, teclado PS/2, ratón IRQ12 y salida VGA/RGB. |
| Archivos virtuales | src/ramfs.c, src/ramfs_commands.c, src/desktop_apps.c | Parcial | qemu_ramfs_errors.py y edición con relectura desde shell. RAMFS ofrece carpetas y disco dedicado. La VFS general por descriptores queda pendiente. |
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
  en anillo 0. Los juegos tienen PCB, TCB y pila dinámica propios. El
  escritorio los despacha mediante cambio de contexto y los juegos ceden
  al acabar cada actualización. El planificador general conserva su
  política Round Robin. Las ventanas del editor, explorador y terminal
  permanecen en el contexto del escritorio.
- La interfaz se inspira en la composición de la captura. Mantiene 4:3,
  azul petróleo, iconos de aplicación y documento arriba, barra oscura
  inferior y títulos azul/gris. El fondo original es un paisaje pixelado
  de montañas y un planeta. El icono DOOM abre Freedoom al arrancar con
  `make run`. FLAP es un juego pequeño propio.

## Orden de ampliación

| Orden | Funciones del video | Estado y dependencia |
| --- | --- | --- |
| 1 | Heap, reserva de varias páginas y permisos de usuario. Evaluar tablas recursivas. | Pendiente. El mapeo recursivo puede simplificar la edición de tablas virtuales cuando haya espacios de direcciones separados. El kernel actual usa acceso a sus tablas mediante identidad y puede mantenerlo mientras solo exista un directorio activo. |
| 2 | VFS con open/read/write/seek/close, directorios y FAT32 de solo lectura. | Parcial por RAMFS. Empezar por descriptores sobre RAMFS y después integrar un dispositivo de bloques en QEMU. |
| 3 | Ring 3, llamadas al sistema y cargador ELF32. Información de sistema ampliada. | Pendiente. Después de definir las páginas de usuario y la ABI. Empezar con una biblioteca C mínima para las apps propias y evaluar Newlib tras disponer de syscalls de archivos, memoria y consola. La shell actual ofrece info, meminfo y ps. |
| 4 | Pipes anónimas, FIFO con nombre y memoria compartida acotada. | Parcial por los buzones FIFO y las colas de espera existentes. El VFS y los espacios de usuario definen el ciclo de vida y los permisos. |
| 5 | CHIP-8 y BASIC. | Pendiente. FLAP ya usa las ventanas del escritorio. CHIP-8 necesita ROMs autorizadas. BASIC queda con líneas numeradas, A–Z, LET, PRINT, GOTO, IF, INPUT y END, además de NEW, RUN, HELP y EXIT. El script actual admite print/sleep/send/recv/exit. |
| 6 | Freedoom Phase 2. | Probado con PureDOOM en modo exclusivo. Una partida por sesión y regreso al escritorio con F10. |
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


## Edición y temas

El Bloc, la barra de direcciones y los nombres de archivos usan **Ctrl+A**,
**Ctrl+C**, **Ctrl+X**, **Ctrl+V**, **Ctrl+Z** y **Ctrl+Y**. Usa **Mayús+←/→**
para extender la selección o **Ctrl+B** para retroceder un carácter en una línea.
El historial conserva ocho cambios y el portapapeles vive en miniOS. Solo
**Ctrl+S** guarda la nota.

En **TERM**, arrastra sobre una salida para seleccionarla o usa **Ctrl+A** en el
borrador. **Ctrl+Mayús+C/V** copian o pegan una línea. **Ctrl+C** cancela el
borrador actual. `kill PID` permite cancelar las tareas de fondo que admite TERM.

En **AJUSTE → Tema** elige celeste, morado, rosado o verde. Vuelve y pulsa
**Guardar ajustes** para recuperarlo al reiniciar. La barra muestra la fecha y
hora del RTC virtual. Los temas usan la ilustración original del escritorio.
