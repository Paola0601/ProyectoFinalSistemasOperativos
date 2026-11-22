# Detección de deadlocks del 21/11

Un hilo queda bloqueado cuando intenta tomar un mutex que otro hilo posee.
El planificador registra esa espera en la cola del mutex. El detector toma
una copia de las relaciones «hilo que espera → dueño del mutex» y las sigue
hasta encontrar un ciclo o llegar a un hilo que puede continuar.

Por ejemplo, si el hilo 1 tiene R1 y espera R2, y el hilo 2 tiene R2 y espera
R1, el detector devuelve `1 → 2 → 1`. Un tercer hilo que espera R1 depende
del ciclo, pero el reporte contiene solo los hilos que lo forman.

## Interfaz para la consola

- `synchronization::Mutex recurso{"R1"}` crea un recurso exclusivo con nombre.
  Un hilo registrado usa `lock()` para adquirirlo y `unlock()` para soltarlo.
- El dueño se registra al adquirir el mutex. Al soltarlo, la propiedad pasa al
  primer hilo en espera antes de que vuelva a ejecutarse. Solo el dueño puede
  liberarlo y una segunda adquisición por el mismo hilo devuelve `false`.
- `deadlock::find_cycle(report)` escribe el primer ciclo en un `deadlock::Cycle`.
  Cada entrada de `report.steps` tiene `waiter_tid`, `owner_tid` y
  `resource_name`. `report.length` indica cuántas entradas mostrar.

El comando puede crear dos mutexes, preparar dos hilos que los adquieran en
orden inverso y ejecutar `scheduler::run(0)`. Después de que cada hilo tome su
primer mutex, una llamada a `tasks::yield()` deja que el otro haga lo mismo.
Cuando ambos esperan su segundo mutex, `run(0)` devuelve el control a la
consola. Un retorno `false` también puede indicar otras esperas o errores.
La detección se consulta por separado con `deadlock::find_cycle()`.

```cpp
deadlock::Cycle report{};
if (deadlock::find_cycle(report)) {
    // Mostrar cada espera con los TID y el nombre del recurso.
}
```

Los mutexes deben vivir hasta que terminen sus hilos o se cancele el grupo.
Los nombres deben seguir siendo válidos al mostrar el reporte. Después de
mostrar el ejemplo circular, el comando puede llamar a
`scheduler::cancel_pending()` para limpiar las esperas y dueños, devolver
las pilas y permitir que el experimento se ejecute nuevamente.

Cuando un hilo termina, el planificador entrega sus mutexes a los siguientes
hilos en espera o los deja libres. Cada hilo debe completar su trabajo sobre
el recurso antes de terminar para mantener los datos en un estado válido.

La detección cubre los mutexes del grupo actual del planificador. El semáforo
de conteo no tiene un dueño único. Sus esperas y los reposos por ticks quedan
fuera del grafo. La consulta solo diagnostica el ciclo. El comando y su salida
se integran en la rama de la demo de Paola.

## Pruebas en QEMU

```sh
make test-deadlocks
```

La prueba de arranque crea ciclos reales de dos y tres hilos, comprueba que un
hilo que solo depende del ciclo quede fuera del reporte y valida las esperas
sin ciclo, la entrega de mutexes, la cancelación y la devolución de pilas.
También arranca la consola al finalizar. La salida serie queda en
`build/deadlocks/test-results/deadlocks-128M-serial.log`.
