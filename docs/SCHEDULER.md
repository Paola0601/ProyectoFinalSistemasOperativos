# Planificación de tareas del 18/11

El planificador usa los PCB, TCB y las pilas del módulo de contexto del 16/11.
El proceso identifica el grupo de hilos mediante su PID. Cada hilo conserva su
TID, estado y pila independiente de 4 KiB. `schedtest` obtiene esas pilas mediante
el asignador de frames de Romina y las devuelve al terminar cada hilo.

## Ejecutar desde la consola

Compilar y arrancar en Linux con las herramientas del README.

```sh
make
make run
```

En la consola de MiniOS ejecutar estas órdenes.

```text
tasks
schedtest
tasks
ticks
```

`schedtest` registra tres hilos del mismo proceso y les asigna un quantum de tres
ticks del PIT, aproximadamente 30 ms. Los hilos consumen CPU en bucles y guardan
una traza de su ejecución. El temporizador los interrumpe para dar paso al siguiente.
Al terminar, la consola muestra la traza, los estados y `PASS scheduler`.
Se puede repetir la orden en el mismo arranque.

```text
Round Robin: 3 hilos, quantum de 3 ticks
Secuencia: ABCABCABC
PID TID Estado Turnos Ticks Desalojos
2 1 Finished 4 9 3
2 2 Finished 4 9 3
2 3 Finished 4 10 3
PASS scheduler
```

Los contadores de ticks y turnos pueden variar con el instante de las
interrupciones. `Turnos` cuenta las veces que se reanuda el hilo, `Ticks` cuenta
las IRQ0 atendidas durante su ejecución y `Desalojos` cuenta los turnos agotados.
`tasks` conserva el último registro de hilos hasta que se reinicia el planificador.
La consola recibe nuevamente el control cuando todos los hilos terminan.
`framesinfo` permite comprobar que los frames ocupados regresan al valor anterior
después de cada ejecución de `schedtest`.

## Cola y estados

La cola FIFO admite hasta 16 TCB y rechaza duplicados y tareas que no estén en
estado `Ready`. El planificador registra un TID único para cada hilo admitido.
Al despachar un hilo, `tasks::resume` lo cambia de `Ready` a `Running`.
Al ceder o agotar el quantum vuelve a `Ready` y se coloca al final de la cola.
Al retornar su función de entrada queda `Finished` y sale de la cola.
Desde el avance del 19/11, un hilo puede pasar a `Blocked` y conservar su pila
fuera de la cola. El despertar lo devuelve a `Ready`; ver `BLOQUEO.md`.

`scheduler::reset()` permite comenzar otro grupo después de que termine el
anterior. Los TCB y PCB deben seguir existiendo mientras se consultan sus datos.
Un TCB terminado puede inicializarse otra vez para un nuevo grupo.
Mientras un TCB pertenece al planificador, se rechaza la liberación manual de
su pila y su reinicialización. Al terminar, el planificador devuelve el frame
desde la pila del kernel y conserva el TCB para consultar sus estadísticas.
`cancel_pending()` permite limpiar un grupo incompleto si falla su preparación.

## Temporizador y contexto

El hook del planificador se ejecuta en IRQ0 después de enviar el EOI al PIC.
Al agotar el quantum, guarda el contexto del hilo y devuelve el control al
despachador. La pila suspendida conserva tanto el marco de interrupción como
las llamadas que conducen al cambio de contexto. Cuando el hilo vuelve a su
turno, termina el handler y `iret` recupera los registros y la posición original.

Las transiciones del contexto se realizan con IRQ deshabilitadas y cada
llamador recupera después el estado IF que tenía. Así se protege la actualización
del hilo actual y el temporizador puede continuar atendiendo interrupciones en
los otros hilos. El kernel entre turnos continúa usando su pila de arranque.

## Interfaz de C++

Para ejecutar un grupo, el kernel reinicia el registro con `scheduler::reset()`.
Por cada hilo, `tasks::initialize_dynamic()` obtiene un frame y prepara su contexto,
y `scheduler::add()` lo añade a la cola. `scheduler::run(3)` ejecuta el grupo y
devuelve cada pila a medida que termina el hilo.

Si falla una preparación, `tasks::release_stack()` permite devolver la pila que
todavía no fue admitida y `scheduler::cancel_pending()` limpia las ya registradas.
El código completo está en `src/scheduler_commands.cpp`.

La función anterior `tasks::initialize()` sigue preparando el hilo con la pila
estática de su TCB. Así se conserva la prueba de contexto del 16/11, que se
ejecuta antes de inicializar el asignador de frames.

El PIT y las IRQ deben estar habilitados antes de `run` con quantum positivo.
El quantum cero permite ejecutar hilos que ceden voluntariamente con
`tasks::yield()`. Las altas, consultas y reinicios del planificador se realizan
desde el kernel entre ejecuciones de grupos. Cada TCB admitido se administra
mediante el planificador hasta que termine el grupo.

## Pruebas reproducibles

```sh
make test-scheduler
make test-contexto
make
python3 tests/qemu_irq.py
python3 tests/qemu_smoke.py
python3 tests/qemu_ramfs.py
python3 tests/qemu_scheduler.py qemu-system-i386 build/scheduler/miniOS.iso 32M
python3 tests/qemu_scheduler.py qemu-system-i386 build/scheduler/miniOS.iso 256M
```

`test-scheduler` comprueba la cola vacía y llena, los duplicados, el orden FIFO
al reutilizar posiciones, la rotación cooperativa y la finalización de hilos.
Después de activar IRQ0, una prueba en Assembly mantiene los registros EAX,
EBX, ECX, EDX, ESI, EDI y EBP mientras se ejecuta otro hilo por preempción.
Por último, QEMU introduce `schedtest` por el teclado PS/2 dos veces y comprueba
los desalojos, las estadísticas, el estado IF y el regreso a la consola.
La evidencia serie se guarda en `build/scheduler/test-results/scheduler-serial.log`.
La prueba de memoria ejecuta hilos sobre frames distintos y agota el asignador
para verificar el rechazo sin modificar el TCB. Después simula un grupo que solo
puede obtener su primera pila y comprueba que la cancelación permite recuperarla.
QEMU compara los contadores de `framesinfo` antes y después de repetir `schedtest`.

## Resultado del 18/11/2026

Se compiló y arrancó en QEMU desde una copia temporal de Linux. Pasaron las
pruebas de cola y estados, los registros bajo IRQ0 y dos ejecuciones consecutivas
de `schedtest`. Los tres hilos completaron su trabajo con desalojos del temporizador.
También pasaron `test-contexto`, las pruebas de IRQ/PIT y teclado, los 12 casos de
consola y los 76 casos de RAMFS, y las pruebas directas del registro y de RAMFS.
Después de integrar el gestor de frames se repitieron las pruebas con 32, 128 y
256 MiB de RAM. En cada caso pasaron las pilas dinámicas, el agotamiento del
asignador y la limpieza de un grupo incompleto. Los contadores de frames libres
se conservaron después de dos ejecuciones de `schedtest` y de `frametest`.

## Integración de memoria

El asignador de Romina ya está integrado. Cada pila dinámica ocupa un frame de
4 KiB y el kernel actual accede a su dirección física con mapeo identidad. Los
TCB conservan su almacenamiento estático para los llamadores de la API anterior.
El gestor de frames reserva la imagen completa del kernel, incluidas esas pilas.
La futura paginación deberá mantener o sustituir ese mapeo antes de usar los frames
como pilas. El planificador trabaja en un solo procesador.

El bloqueo y despertar del 19/11 están descritos en `BLOQUEO.md`. La
sincronización corresponde al 20/11 y los deadlocks al 21/11 del cronograma.
