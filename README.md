# miniOS educativo

Base x86 de 32 bits en C, C++ y Assembly, cargada por GRUB/Multiboot2.

## Compilar y ejecutar en Ubuntu / WSL

Herramientas: GCC y G++ con soporte -m32, binutils, make, grub-mkrescue,
xorriso, Python 3 y qemu-system-i386. El arranque actual usa GAS (boot.S), no NASM.

```sh
make -B
grub-file --is-x86-multiboot2 build/kernel.elf
make run
```

Si la ventana gráfica no funciona en WSL, abre la misma ISO con curses y elige
**Consola VGA (recuperacion)** en GRUB antes de que termine la cuenta regresiva:

```sh
qemu-system-i386 -accel tcg -cdrom build/miniOS.iso -m 128M -display curses -no-reboot
```

`make run-nox` muestra salida serie, pero por ahora NO recibe entrada serie:
la shell lee el teclado PS/2 emulado. No instalar el miniOS en el disco real.

Comandos: `help`, `info`, `echo texto`, `clear`. Lineas de hasta 127
caracteres; si se excede el limite, se rechaza toda la orden. Retroceso permite editar.
Espacios y tabulaciones separan comando y argumentos; distingue mayusculas.

Ver `docs/CONSOLA.md` para integrar nuevos comandos. La [guía de estabilización](docs/ESTABILIZACION.md)
incluye la demo del escritorio, guardado, energía y TFTP local.
La [guía del navegador](docs/NAVEGADOR.md) explica cómo abrir páginas HTTP y seguir enlaces desde miniOS.

## Probar el cambio de contexto cooperativo

En Ubuntu/WSL, con Python 3 y las herramientas anteriores, ejecutar `make test-contexto`.
El objetivo genera una ISO de prueba en `build/contexto/` y verifica en QEMU que la
salida serie contenga `A1`, `B1`, `A2`, `B2`, `PASS contexto` y el prompt de la consola.

Los dos hilos comparten un PCB del kernel y cada TCB tiene su propia pila de 4 KiB.
Cada hilo llama a `tasks::yield()` para devolver el control al kernel. La demo decide
el siguiente hilo y comprueba que los contadores locales conservan su valor. Al
terminar cada hilo se marca como `Finished` y devuelve el control al kernel.

Cuando un hilo cede, `task_context_switch` guarda `EBX`, `ESI`, `EDI` y `EBP` en
su pila y conserva su `ESP` en el TCB. El cambio a la otra pila permite restaurar
sus registros. La instrucción `ret` toma de esa pila la dirección donde debe continuar.
La primera vez, esa dirección lleva a la función que inicia el hilo.

La demo comprueba cada registro con valores distintos por hilo, verifica que cada
contador está dentro de la pila de su TCB y recorre los estados `Ready`, `Running`
y `Finished`. También verifica el rechazo de una inicialización duplicada y de
reanudaciones dentro de un hilo o después de que termine. Las pilas están reservadas
en el kernel y los hilos comparten su espacio de direcciones.

## Planificación Round Robin

La consola normal incluye `schedtest` para ejecutar tres hilos con un quantum
de tres ticks del PIT y `tasks` para consultar sus estados y turnos. Las pilas
se obtienen del gestor de frames y se devuelven al terminar. `framesinfo` permite
comprobar la recuperación de memoria. La orden `make test-scheduler` comprueba
el planificador en QEMU desde Linux. La explicación
del contexto interrumpido, los comandos y las pruebas están en `docs/SCHEDULER.md`.

## Bloqueo y despertar

La consola incluye `blocktest`: dos hilos comprueban el bloqueo, el despertar y
el reposo por ticks conservando el contexto. La salida esperada es
`Secuencia: WSRT` y `PASS blocktest`. Las pilas se devuelven al terminar.
En Linux, `make test-bloqueo` ejecuta las comprobaciones automáticas en QEMU.
La interfaz, los estados y las pruebas están explicados en `docs/BLOQUEO.md`.

## Sincronización de hilos

En la consola de MiniOS, `racetest` reproduce una actualización perdida entre
dos hilos y obtiene 10 de los 20 incrementos esperados. `racetest protected`
repite el experimento con un semáforo de un permiso, obtiene 20 y muestra los
bloqueos observados. En Linux, `make test-sincronizacion` prueba ambos casos
en QEMU. La interfaz y las instrucciones están en `docs/EXPERIMENTOS-SYNC.md`.

## Detección de deadlocks

`make test-deadlocks` verifica en QEMU que el kernel distinga una espera normal
de un ciclo entre hilos que poseen y esperan mutexes. La interfaz para integrar
el ejemplo con la consola está en `docs/DEADLOCKS.md`.

## Caso reproducible de deadlock en consola

deadlocktest reproduce dos hilos bloqueados por mutexes tomados en orden
inverso y muestra el reporte real del detector de Leon. Cancela su grupo para
recuperar propietarios y pilas. deadlocktest safe usa el mismo orden y
comprueba ausencia de ciclo. Ver docs/DEMO-DEADLOCKS.md.

## Version de terminal: programas, procesos e IPC

Consulta apps y prueba run echo hola, run threads 3 y run script archivo.
spawn prepara un proceso; start o top ejecutan el grupo; ps muestra sus PCB.
Los procesos poseen PID, estado, datos, hilos y buzon FIFO de mensajes. Son
procesos administrados del kernel con memoria compartida, no programas Linux
aislados ni ejecutables ELF. La consola vuelve al terminar o esperar mensajes.

Manual: docs/PROCESOS-IPC.md. Cobertura del curso: docs/SILABO-COBERTURA.md.
Validacion: make test-procesos. El estado de version 1 debe confirmarse despues
de la revision del PR y la demostracion del equipo.

## Archivos entre reinicios

Con **make run** se crea un disco local **.minios-data.img** si aún no
existe. Guarda con **Ctrl+S** en el editor o con **syncfs** desde la consola
para recuperar los archivos tras apagar. Prueba automatizada:
**make test-storage**.

## Escritorio en QEMU

Desde Ubuntu o WSL 2, ejecuta **make run** y escribe **desktop** en la
shell del miniOS. La consola y el escritorio se incluyen en **build/miniOS.iso**. Con el raton puedes abrir iconos, elegir ventanas, arrastrar
sus barras y cerrarlas. **Esc** o el boton **TERMINAL** vuelven a la shell.
**make test-gui** comprueba el escritorio y guarda capturas reales en
build/test-results/. El menú de GRUB incluye una opción de recuperación VGA.
Consulta [la guia de demostracion y el diagnostico](docs/ESCRITORIO.md).
