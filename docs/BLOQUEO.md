# Bloqueo y despertar del 19/11

Un hilo bloqueado conserva su TCB, pila, registros y posición de ejecución, pero
sale de la cola de listos. Otro hilo puede despertarlo para que continúe desde
la llamada que lo suspendió. Este módulo usa el planificador y el cambio de
contexto ya integrados en MiniOS.

## Probar en el proyecto

Compilar y arrancar desde Linux/Ubuntu con las herramientas del README:

```sh
make
make run
```

En la consola habitual de MiniOS:

```text
framesinfo
blocktest
tasks
framesinfo
```

`blocktest` ejecuta dos hilos con pilas obtenidas del asignador de Romina:

- `W`: el primer hilo guarda un contador local y se bloquea.
- `S`: el segundo comprueba que la pila sigue reservada y lo despierta.
- `R`: el primero continúa con su contador intacto.
- `T`: después de reposar dos ticks del PIT, vuelve a ejecutarse y termina.

La salida incluye `Secuencia: WSRT`, los dos estados `Finished` y
`PASS blocktest`. Puede repetirse y alternarse con `schedtest`. Los contadores de
`framesinfo` deben volver a sus valores iniciales, conservando las reservas de
paginación de Romina. `tasks` muestra el último grupo ejecutado.

## Interfaz

| Operación | Comportamiento |
| --- | --- |
| `scheduler::block_current()` | Cambia el hilo actual a `Blocked` y devuelve la CPU al kernel. Retorna al despertarlo y recibir otro turno. |
| `scheduler::wake(tcb)` | Cambia un hilo registrado de `Blocked` a `Ready` y lo coloca al final de la cola. No fuerza un cambio inmediato de contexto. |
| `scheduler::sleep_ticks(n)` | Bloquea hasta que pasen `n` ticks de IRQ0, salvo despertar manual anticipado. Cero equivale a ceder el turno. |

El despertar rechaza hilos sin registrar, ya listos, en ejecución o terminados.
Un segundo despertar no añade otra copia a la cola. El reposo positivo requiere
IRQ habilitadas y admite hasta `0x7FFFFFFF` ticks para comparar plazos incluso
cuando el contador de 32 bits vuelve a cero.

Las transiciones y la cola se protegen deshabilitando las IRQ durante la
operación. Cada hilo recupera el estado IF que tenía antes de bloquearse.
Esto también permite despertar desde un handler de interrupción en este kernel
de un solo procesador. Una futura espera por una condición debe comprobar esa
condición y bloquearse dentro de la misma sección con IRQ deshabilitadas para
evitar perder un despertar; este módulo todavía no incluye primitivas de
sincronización.

## Cuando no hay hilos listos

Si quedan reposos con plazo, el kernel espera con `sti; hlt; cli` hasta que una
interrupción permita continuar. El PIT sigue atendiendo IRQ y devuelve los hilos
vencidos a la cola. Un despertar anticipado cancela su plazo anterior para no
afectar a un bloqueo posterior del mismo hilo.

Si solo quedan bloqueos sin plazo, `scheduler::run()` devuelve `false` y conserva
el grupo pendiente. El kernel puede llamar a `wake()` y después a `run()` para
reanudarlo. Este retorno indica que el grupo no terminó; no es un detector de
deadlocks. `reset()` rechaza el grupo pendiente. `cancel_pending()`, llamado
desde el kernel, permite cancelarlo y devolver también las pilas bloqueadas.

Mientras un hilo esté bloqueado, se rechazan su reinicialización y la liberación
manual de su pila. La pila se libera al terminar o cancelar el hilo desde el
kernel. Los PCB y TCB deben seguir existiendo hasta que se deje de consultar el
grupo y se reinicie el registro del planificador.

## Pruebas automáticas

```sh
make test-bloqueo
make test-scheduler
make test-contexto
python3 tests/qemu_blocking.py qemu-system-i386 build/bloqueo/miniOS.iso 32M
python3 tests/qemu_blocking.py qemu-system-i386 build/bloqueo/miniOS.iso 256M
```

Las pruebas de arranque comprueban conservación de variables y banderas,
despertares inválidos o repetidos, un grupo completamente bloqueado, reanudación
desde el kernel, cancelación y devolución de pilas. Después de activar el PIT
comprueban reposo sin otro hilo listo, reposos cortos repetidos y cancelación de
un plazo al despertar anticipadamente.

La prueba de QEMU introduce `blocktest` por PS/2 varias veces, alterna con
`schedtest`, compara los frames antes y después y verifica el PIT, IF y retorno
a la consola. Guarda la evidencia serie en
`build/bloqueo/test-results/blocking-serial.log`.

## Integración y alcance

Se usa la base compartida con las IRQ/PIT de José, los frames y las tablas
preparadas de Romina, y el registro de comandos de Paola. La paginación sigue
sin activarse: las pilas dinámicas usan direcciones físicas accesibles en el
kernel actual. Al activar PG, el mapa deberá cubrir las pilas utilizadas.

El alcance de este avance es bloqueo y despertar. La sincronización y los
deadlocks corresponden a los siguientes días del cronograma.
