# Sincronización y contador compartido del 20/11

Dos hilos de MiniOS intentan incrementar diez veces el mismo contador. Cada
incremento cede la CPU entre la lectura y la escritura para hacer visible
la interacción entre los hilos.

| Comando | Valor final | Qué ocurre |
| --- | ---: | --- |
| `racetest` | 10 | Ambos hilos leen el mismo valor antes de escribir. La segunda escritura de cada ronda repite el incremento de la primera. |
| `racetest protected` | 20 | El semáforo deja entrar a un hilo. El otro se bloquea hasta recibir el permiso, luego lee el valor actualizado. |

La primera variante conserva el experimento de Paola. La descripción de su
primera ronda explica el orden de ejecución. El resultado de ambos comandos
sale del contador real. En la variante protegida, cada hilo comprueba si el
otro está bloqueado después de ceder la CPU dentro de la sección crítica.
La consola muestra cuántas veces se observó ese estado.

## Ejecutar en MiniOS

Compila y arranca el proyecto desde Linux con las herramientas del README.

```sh
make run
```

En la consola de MiniOS ejecuta estas órdenes.

```text
framesinfo
racetest
racetest protected
tasks
framesinfo
```

La primera ejecución termina con `PASS racetest` y la segunda con
`PASS racetest protected`. `tasks` muestra los dos hilos del último grupo como
`Finished`. `framesinfo` conserva los mismos valores antes y después. Los
comandos pueden repetirse y alternarse con `blocktest` y `schedtest`.

## Semáforo de conteo

`synchronization::Semaphore` se construye con la cantidad inicial de permisos.
El experimento usa un permiso para que el contador tenga un solo escritor a la
vez.

- `wait()` consume un permiso disponible. Si el contador está en cero, el hilo
  registrado pasa a `Blocked` y regresa al recibir un permiso.
- `signal()` entrega el permiso al primer hilo de la cola. El planificador lo
  coloca en `Ready`. Si la cola está vacía, suma el permiso al contador y
  devuelve `false` si este ya alcanzó el máximo de 32 bits.

La consulta y el bloqueo están en la misma sección con interrupciones
deshabilitadas. En el kernel actual de un procesador esto evita que se pierda
una señal entre ambos pasos. La entrega es directa, de modo que un hilo recién
llegado no puede quedarse con un permiso asignado a un hilo que aún espera su
turno. Cada contexto conserva el estado de sus interrupciones.

El semáforo debe vivir mientras haya hilos que lo usen. El planificador retira
sus registros de espera al cancelar el grupo. Los permisos ya consumidos o
entregados forman parte del trabajo descartado por la cancelación. El experimento
crea un semáforo nuevo por ejecución. La primitiva registra esperas FIFO sin
asignar un propietario a cada permiso.

## Pruebas automatizadas

```sh
make test-sincronizacion
python3 tests/qemu_sync_experiment.py qemu-system-i386 build/sincronizacion/miniOS.iso 32M --check-semaphore
python3 tests/qemu_sync_experiment.py qemu-system-i386 build/sincronizacion/miniOS.iso 256M --check-semaphore
```

Las pruebas de arranque verifican el orden FIFO, la entrega de permisos a los
hilos despertados, la acumulación de permisos y la cancelación de esperas.
La prueba de consola compara ambos contadores en varias ejecuciones, comprueba
que haya bloqueos reales y verifica que se recuperen las pilas, se conserve
un archivo de RAMFS y sigan funcionando el PIT y la paginación. Los registros
serie se guardan en `build/sincronizacion/test-results/`.
