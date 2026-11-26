# Procesos, programas e IPC de la version 1

## Modelo implementado

Los programas se ejecutan como procesos administrados del kernel: cada uno
tiene un PCB, PID monotono desde 100, PPID 0 (creado por la consola), nombre,
estado, cantidad de hilos, codigo de salida, tiempos de creacion/finalizacion,
pagina privada de datos y buzon. Cada TCB apunta a su PCB, conserva contexto
y tiene una pila de un frame. El programa threads tiene dos TCB sobre un PCB
y comparte su contador mediante un semaforo.

La tabla admite seis procesos; cada uno tiene uno o dos hilos. Los datos
se reservan al crear; las pilas al iniciar. Al terminar se liberan las pilas
y, cuando el despachador devuelve el control, las paginas de datos. Los PCB
terminados quedan como historial hasta reutilizar un slot. El PID no se
reutiliza aunque el slot si; wait de un PID antiguo puede dejar de encontrarlo
despues de suficientes creaciones. No hay un proceso que represente la shell
en esta tabla: PPID 0 identifica el origen kernel/consola.

Los estados se obtienen de los TCB reales: Ready, Running, Blocked, Exited y
Killed. El codigo de salida normal es 0; kill solicita -9. Esto no implementa
las senales POSIX. Durante top, el monitor ocupa la CPU al tomar la captura;
es normal observar otros procesos Ready/Blocked y no Running en ese instante.
Los ticks y turnos se consultan del scheduler, no de una simulacion.

Todos los procesos ejecutan en anillo 0 y comparten el mismo CR3/espacio de
direcciones del kernel. Las paginas de datos distintas NO estan aisladas por
hardware: un fallo de un programa puede afectar a todo el miniOS. No hay modo
usuario, exec de ELF, fork, syscalls con cambio de privilegio ni procesos
pesados aislados. El nombre proceso aqui designa una unidad administrada de
recursos y ejecucion; los hilos son los contextos de CPU de esa unidad.
Debe declararse este alcance al docente. No afirmar que hay aislamiento.

## Comandos y programas

apps muestra los programas disponibles. Ejemplos, una orden por linea:

    run echo hola equipo
    run counter 5
    run cpu 5
    run threads 3
    spawn clock 2
    spawn counter 10
    ps
    top
    ps

counter aumenta un contador con pausas; cpu consume CPU y permite observar
ticks/preempcion; clock muestra segundos transcurridos desde su inicio con
el PIT; threads usa dos hilos y un contador compartido (3 por hilo produce 6).
clock acepta 1..5 segundos; counter/cpu/threads aceptan 1..20 pasos.

spawn prepara el proceso y devuelve su PID. start ejecuta todos los preparados
o despertados. run crea uno y ejecuta el grupo, incluidos los que ya estuvieran
preparados. top ejecuta el grupo con capturas periodicas y devuelve la consola
al terminar. No se admite crear procesos mientras hay un grupo pendiente: se
despierta/termina primero. top sobre un grupo que ya estaba pendiente puede
mostrar solo la captura final. La consola no acepta nuevas ordenes mientras
el grupo esta ejecutando; la entrada PS/2 que llegue queda en su cola.

ps consulta PCB/estados/hilos/ticks/turnos/mensajes/codigo de salida.
tasks sigue siendo la consulta de hilos de las demos antiguas; el gestor de
procesos reinicia su grupo al completarlo y conserva su propio historial en
ps. wait PID intenta ejecutar el grupo si falta terminar y muestra su salida.
Si aun espera mensajes, lo indica: no finge una finalizacion.

kill PID cancela un proceso preparado o solicita la salida cooperativa de uno
bloqueado en IPC. Despierta sus hilos para que salgan por una ruta normal y
recuperen recursos. No interrumpe por la fuerza una funcion arbitraria en
anillo 0 ni permite escribir kill durante una ejecucion en primer plano.
Los programas incluidos son acotados; un receptor sin mensajes devuelve el
control a la consola con su contexto conservado.

## IPC real por mensajes

Cada proceso tiene una cola FIFO de cuatro mensajes, hasta 47 bytes de texto
mas terminador. Cada mensaje incluye PID emisor: 0 si vino de la consola.

    spawn receiver 1
    ipc send PID_MOSTRADO hola
    start

No escribir PID_MOSTRADO literalmente: reemplazarlo por el numero recibido.
Un programa sender tambien puede enviar a otro proceso:

    spawn receiver 1
    spawn sender PID_DEL_RECEPTOR hola_desde_otro_proceso
    start

receiver acepta 1..4 mensajes. Si falta un mensaje, pasa a Blocked usando
scheduler::block_current con una cola por buzon. Consultar vacio y bloquearse
se hace con IRQ deshabilitadas, para no perder despertares. send encola y
despierta un lector con wake_one. No hay espera activa para recibir.
Enviar es no bloqueante: rechaza buzon lleno, PID inexistente, proceso cerrado
o texto largo sin modificar la cola. La interrupcion se restaura al regresar.

Si start devuelve grupo pendiente, enviar otro mensaje con ipc send PID texto
y llamar start otra vez; el receptor continua donde se suspendio. kill permite
salir si ya no llegaran mensajes. No hay EOF automatico al terminar un emisor.

## Programas escritos en RAMFS

El interprete ejecuta una copia del archivo tomada al crear el proceso:
modificar o borrar despues el archivo no cambia ese proceso preparado.

    touch programa
    write programa print hola;sleep 5;print adios;exit 7
    run script programa
    wait PID_MOSTRADO

Operaciones: print texto; sleep ticks (1..500); send PID texto; recv; exit N
(0..255). Separador punto y coma o salto de linea. Limite: 256 bytes y 16
instrucciones, sin bucles ni variables. Una instruccion invalida termina con
codigo -8. write/append permiten construir el archivo antes de ejecutarlo;
no se ejecutan binarios de Linux ni se instalan paquetes de Ubuntu/Vim.

## Recursos y proteccion

La pagina de datos y las pilas son frames reales del asignador de Romina.
La paginacion debe conservar el acceso a estos frames (entorno probado hasta
256 MiB). El buzon y los metadatos estan acotados y reservados en el kernel.
La salida de programas/monitor se protege frente a preempcion durante cada
linea. Las operaciones de RAMFS se hacen en la consola; los scripts trabajan
sobre su copia y no introducen accesos concurrentes al RAMFS.

Errores de creacion, preparacion parcial y buzon lleno tienen rutas de
limpieza probadas. Si hay un grupo ajeno de las demos bloqueado, el gestor
lo rechaza: no lo cancela. No hay SMP, memoria por demanda, swap ni garantia
de tolerancia a codigo arbitrario del usuario.

## Pruebas

    make test-procesos
    python3 tests/qemu_processes.py qemu-system-i386 build/miniOS.iso 32M
    python3 tests/qemu_processes.py qemu-system-i386 build/miniOS.iso 256M

Incluye agotamiento real de frames, fallo de la segunda pila, buzones,
terminacion, conservacion del contexto al recibir, seis slots, reutilizacion,
scripts/copia/codigo de salida, monitor, ticks, IF y paginacion. Se verifica
que los frames al final regresen al valor inicial, sin contar las tablas de
paginacion como fugas. Salida serie en build/test-results o
build/procesos/test-results. No se ha verificado apariencia grafica con estas
pruebas sin ventana.

La estructura Info devuelta por inspect incluye el resultado final del
contador aun despues de liberar su pagina. El nombre en Info.pcb.name apunta
al slot de la tabla: copiar el texto si se necesita conservarlo tras reutilizar
ese slot. Los tiempos finales son inmutables una vez registrados.
