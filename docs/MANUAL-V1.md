# Manual de instalacion y uso - candidata 1.0.0-rc1

## Entorno

Windows con Ubuntu en WSL o Linux con QEMU x86. Herramientas: Git, make,
GCC/G++ con soporte i386 freestanding, binutils, GRUB (grub-file y
grub-mkrescue), xorriso, qemu-system-i386 y Python 3. Las pruebas Python usan
solo la biblioteca estandar. El entorno probado esta en VALIDACION-V1.md.

En Ubuntu, los paquetes habituales para preparar el entorno son:

    sudo apt update
    sudo apt install build-essential gcc-multilib g++-multilib binutils git python3 grub-common grub-pc-bin xorriso qemu-system-x86 qemu-system-gui

Esos comandos son instrucciones de preparacion, no una instalacion ejecutada
en esta tarea. Debe validarse la reproduccion en otra instalacion del equipo.

## Obtener la fuente correcta

    git clone https://github.com/Paola0601/ProyectoFinalSistemasOperativos.git
    cd ProyectoFinalSistemasOperativos
    git switch main

Mientras este incremento no este publicado/integrado, la main remota no
contiene estos comandos nuevos. Despues de publicar la rama candidata:

    git fetch origin
    git switch feat/paola-procesos-ipc-v1

Para usar la version estable, el equipo debe fijar el commit aprobado tras
revisar el PR; no se creo una etiqueta estable durante esta implementacion.

## Compilar y arrancar

    make -B
    grub-file --is-x86-multiboot2 build/kernel.elf
    make run

Si WSL no muestra la ventana, ejecutar dentro de Ubuntu/Windows Terminal:

    qemu-system-i386 -accel tcg -cdrom build/miniOS.iso -m 128M -display curses -no-reboot

En el menú inicial de GRUB, elige **Consola VGA (recuperacion)** para usar curses.

Se ejecuta la ISO en QEMU. No se instala el miniOS en el disco real.
Cerrar instancias antiguas antes de probar para no confundir una ISO nueva
con el kernel que una ventana anterior ya cargo en memoria. El prompt del
miniOS es miniOS>; no es la shell de Ubuntu. En QEMU grafico, Ctrl+Alt+G libera
la captura segun la configuracion observada del equipo. En curses se puede
cerrar desde el monitor de QEMU o cerrar su terminal al acabar la prueba.

## Primera prueba (una orden por linea en miniOS)

    help
    apps
    run echo hola equipo
    run threads 3
    spawn clock 2
    spawn cpu 8
    ps
    top
    ps

Antes de top los procesos preparados aparecen Ready. Durante su ejecucion
top muestra capturas reales de estados/ticks/turnos. Despues aparecen Exited.
No es una shell con trabajos de fondo ni un htop completo; ver PROCESOS-IPC.md.

## Programa propio guardado en RAMFS

    touch programa
    write programa print hola;sleep 5;print adios;exit 7
    cat programa
    run script programa

El comando muestra un PID; usar ese numero con wait PID para obtener exit 7.
Los archivos viven en RAM y desaparecen al reiniciar. El lenguaje de scripts
es propio: no interpreta Bash, Python ni archivos ejecutables de Linux.

## Mensajes entre procesos

    spawn receiver 1

Anotar su PID y crear el emisor (reemplazar 100 por el PID real):

    spawn sender 100 hola
    start
    ps

Para observar el bloqueo, preparar otro receiver y ejecutar start sin emisor.
El miniOS devuelve la consola e indica que espera mensajes. Enviar con:

    ipc send PID_REAL respuesta
    start

No escribir PID_REAL literalmente. wait PID consulta salida y kill PID solicita
terminacion de un proceso preparado/bloqueado. Buzones de cuatro mensajes de
hasta 47 bytes; los errores no se solucionan truncando el mensaje.

## Otras comprobaciones del proyecto

    ticks
    framesinfo
    frametest
    paginginfo
    pagingtest
    schedtest
    blocktest
    racetest
    racetest protected
    deadlocktest
    deadlocktest safe

Usar help para archivos y otros comandos. Los resultados PASS indican los
casos comprobados, no que un programa arbitrario pueda ejecutarse sin fallos.

## Validacion automatizada

    make test-procesos
    make test-contexto
    make test-scheduler
    make test-bloqueo
    make test-sincronizacion
    make test-deadlocks

Las pruebas adicionales de RAMFS/IRQ estan en VALIDACION-V1.md.

## Alcance de version 1

Programas del kernel y scripts acotados, PCB/TCB, mensajes y recursos reales.
No hay aplicaciones Linux instalables, carga de ELF, modo usuario, aislamiento
por proceso, persistencia en disco ni interfaz grafica. No se debe presentar
este modelo como procesos pesados aislados. La cobertura educativa esta en
SILABO-COBERTURA.md y las limitaciones tecnicas en PROCESOS-IPC.md.
