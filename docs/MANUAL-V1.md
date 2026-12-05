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

En el equipo de desarrollo, entra en la copia de estabilización:

    cd ~/proyectos/miniOS-estabilizacion
    git status -sb

Para reproducir una entrega publicada, clona el repositorio y selecciona el
commit que el equipo indique en el informe. Comprueba que la rama seleccionada
contenga las funciones que vas a demostrar.

## Compilar y arrancar

    make
    grub-file --is-x86-multiboot2 build/kernel.elf
    make run

Si WSL no muestra la ventana, ejecutar dentro de Ubuntu/Windows Terminal:

    make ramfs-image
    qemu-system-i386 -accel tcg -cdrom build/miniOS.iso -m 128M -boot order=d -drive file=.minios-data.img,format=raw,if=ide,index=1,werror=report -display curses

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
Consulta PROCESOS-IPC.md para los estados, los buzones y las pruebas de procesos.

## Programa propio guardado en RAMFS

    touch programa
    write programa print hola;sleep 5;print adios;exit 7
    cat programa
    run script programa

El comando muestra un PID; usar ese numero con wait PID para obtener exit 7.
El lenguaje de scripts de miniOS usa órdenes como print, sleep y exit.
Guardarlos en un archivo permite editar y repetir el ejemplo.

## Escritorio y disco de datos

Con make run, QEMU abre la ISO y la imagen de datos .minios-data.img.
Escribe desktop para entrar al escritorio. Abre FILES para revisar sus archivos
y TERM para usar la terminal gráfica. En TERM, Inicio y Fin saltan al principio
y al final de la salida. También funcionan la rueda y la barra derecha.

En TERM, run counter 8 inicia un contador cooperativo, imprime su PID y devuelve
el prompt. htop muestra los turnos. kill PID cancela el contador.
Cada turno se despacha mediante la API de contexto del kernel y suma un paso.

En FILES, selecciona una entrada y pulsa F2 para renombrarla o F3 para
moverla. Para mover, escribe la ruta final completa, por ejemplo apuntes/nota.txt.
El explorador maximizado ofrece esos mismos botones. Esc cancela el diálogo.
En la shell, mv origen destino usa la misma operación y sus validaciones.
La imagen V1 mantiene 16 entradas de hasta 256 bytes por archivo. Para
probar 24 entradas de hasta 480 bytes, crea una imagen V2 aparte:

    make run RAMFS_LAYOUT=v2 RAMFS_IMAGE=build/notas-ampliadas.img

El kernel lee ambos formatos. Si la ruta ya contiene una imagen de miniOS,
su formato y contenido se conservan. make test-volume prueba la lectura de
una imagen V1 anterior y la persistencia de V2.

Usa Ctrl+S desde WTEXT o syncfs desde la shell para confirmar el guardado.
Después de reiniciar con reboot save, cat nombre lee la nota guardada.
La misma imagen de disco conserva los datos entre ejecuciones de QEMU.
Para practicar con un disco aparte, usa make run RAMFS_IMAGE=build/demo-entrega.img.
Ante un fallo de escritura, usa diskinfo para comprobar el estado.

## Freedoom

    make run-doom

La primera ejecución prepara el motor y los datos libres de Freedoom. En la
shell escribe doom o abre el icono DOOM desde el escritorio. F10 devuelve
el control a miniOS. Consulta ESTABILIZACION.md para los controles.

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

## Demo ELF32 en modo usuario

    userdemo
    userdemo fallo
    userdemo tiempo

El primer comando carga el ELF de programas/usuario.S en un directorio de
páginas propio y ejecuta write y exit con la puerta 0x80. El segundo provoca
un fallo de página sobre una dirección nula. El tercero comprueba que el PIT
devuelve el control si el programa agota un segundo. Los tres vuelven a la
shell y liberan los frames de la demo.

El ELF se incluye al compilar el kernel y se ejecuta de forma síncrona.
La demo tiene código y pila de usuario, una página de guarda y acceso de
supervisor a los mapeos del kernel. Los demás programas internos conservan
su modelo de PCB y TCB en el kernel.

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

    make test-entrega

Para probar Freedoom por separado, ejecuta make test-doom. La matriz en
VALIDACION-V1.md explica qué prueba cubre cada requisito.

## Alcance

Los programas internos usan PCB y TCB con estados, pilas, IPC y estadísticas
del kernel. Las notas y los ajustes pueden persistir mediante la imagen ATA.
SILABO-COBERTURA.md detalla el alcance académico. ESTABILIZACION.md reúne la
guía del escritorio y de las pruebas de red.
