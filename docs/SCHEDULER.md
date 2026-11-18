# Planificación de tareas del 18/11

El planificador usa los PCB, TCB y las pilas del módulo de contexto del 16/11.
El proceso identifica el grupo de hilos mediante su PID. Cada hilo conserva su
TID, estado y pila independiente de 4 KiB en el kernel.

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

## Cola y estados

La cola FIFO admite hasta 16 TCB y rechaza duplicados y tareas que no estén en
estado `Ready`. El planificador registra un TID único para cada hilo admitido.
Al despachar un hilo, `tasks::resume` lo cambia de `Ready` a `Running`.
Al ceder o agotar el quantum vuelve a `Ready` y se coloca al final de la cola.
Al retornar su función de entrada queda `Finished` y sale de la cola.

`scheduler::reset()` permite comenzar otro grupo después de que termine el
anterior. Los TCB y PCB deben seguir existiendo mientras se consultan sus datos.
Un TCB terminado puede inicializarse otra vez para un nuevo grupo.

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

```cpp
static constexpr tasks::PCB process{10};
static tasks::TCB first;
static tasks::TCB second;

// first_entry y second_entry son funciones void sin argumentos.
if (scheduler::reset() &&
    tasks::initialize(first, 10, process, first_entry) &&
    tasks::initialize(second, 11, process, second_entry) &&
    scheduler::add(first) && scheduler::add(second)) {
    scheduler::run(3);
}
```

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
```

`test-scheduler` comprueba la cola vacía y llena, los duplicados, el orden FIFO
al reutilizar posiciones, la rotación cooperativa y la finalización de hilos.
Después de activar IRQ0, una prueba en Assembly mantiene los registros EAX,
EBX, ECX, EDX, ESI, EDI y EBP mientras se ejecuta otro hilo por preempción.
Por último, QEMU introduce `schedtest` por el teclado PS/2 dos veces y comprueba
los desalojos, las estadísticas, el estado IF y el regreso a la consola.
La evidencia serie se guarda en `build/scheduler/test-results/scheduler-serial.log`.

## Resultado del 18/11/2026

Se compiló y arrancó en QEMU desde una copia temporal de Linux. Pasaron las
pruebas de cola y estados, los registros bajo IRQ0 y dos ejecuciones consecutivas
de `schedtest`. Los tres hilos completaron su trabajo con desalojos del temporizador.
También pasaron `test-contexto`, las pruebas de IRQ/PIT y teclado, los 12 casos de
consola y los 76 casos de RAMFS, y las pruebas directas del registro y de RAMFS.

## Integración de memoria

Esta versión usa pilas estáticas y comparte el espacio de direcciones del kernel.
La integración del asignador de frames y de la paginación se hará al incorporar
la base de Romina. El gestor de memoria deberá reservar la imagen completa del
kernel, incluidas estas pilas. El planificador trabaja en un solo procesador.

El bloqueo y despertar corresponden al 19/11, la sincronización al 20/11 y la
detección de deadlocks al 21/11, según el cronograma del equipo.
