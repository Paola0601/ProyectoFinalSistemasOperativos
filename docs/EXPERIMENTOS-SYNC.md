# Preparacion de experimentos de sincronizacion - Paola, 20/11/2026

## Que demuestra racetest

Dos hilos del kernel incrementan diez veces el mismo contador. Sin perder
actualizaciones deberia terminar en 20, pero el experimento produce 10.

Cada incremento separa leer, ceder CPU y escribir el valor leido + 1. Al ceder
otra vez despues de escribir, ambos hilos empiezan juntos la siguiente ronda.
En la primera ronda A y B leen 0; A escribe 1 y B vuelve a escribir 1. No se
inventa un resultado: los hilos ejecutan realmente y pierden actualizaciones.

Para hacerlo reproducible se usa scheduler::run(0), dos pilas dinamicas y
cesiones cooperativas. Se deshabilitan IRQ solo durante esta ejecucion corta
de 40 cesiones y se restaura el estado anterior al regresar. No usa esperas
por ticks con IRQ deshabilitadas. No es una prueba de carrera espontanea bajo
Round Robin preventivo ni una implementacion de mutex/semaforo. volatile
fuerza accesos al contador; no lo convierte en atomico ni sincroniza hilos.

El texto de la primera ronda explica la intercalacion fijada por el codigo;
no es una traza capturada de eventos. El valor final si se consulta del
contador real. La parte protegida sigue pendiente de coordinar con Leon.

## Probar y tomar evidencia

make
make run

En MiniOS:
framesinfo
racetest
tasks
framesinfo

Esperado:
Esperado sin perdida: 20
Obtenido: 10
Actualizaciones perdidas: 10
PASS racetest: actualizacion perdida reproducida

tasks debe mostrar PID 7, dos hilos Finished con 21 turnos y sin desalojos.
Las pilas se devuelven al terminar; los frames ocupados antes/despues coinciden.
El comando puede repetirse y alternarse con blocktest/schedtest. Reemplaza el
ultimo grupo visible en tasks; no puede iniciarse si hay otro grupo pendiente.
No accede concurrentemente al RAMFS ni imprime desde los hilos.

## Coordinacion con Leon para la siguiente parte

Acordar el mutex/semaforo, sus funciones y errores. La prueba protegida debera
hacer 20 incrementos y demostrar bloqueo/despertar real sin perder la
atomicidad entre consultar la condicion y bloquearse. No mantener un mutex
tomado por un hilo que termina. Adaptar el experimento a la primitiva acordada.
Identificar los mecanismos reales y los controles usados para reproducirlo.

## Pruebas automatizadas

python3 tests/qemu_sync_experiment.py qemu-system-i386 build/miniOS.iso
python3 tests/qemu_sync_experiment.py qemu-system-i386 build/miniOS.iso 32M
python3 tests/qemu_sync_experiment.py qemu-system-i386 build/miniOS.iso 256M

Comprueba cinco ejecuciones del contador, resultado y estados exactos,
argumentos invalidos, conservacion de frames y contenido RAMFS, alternancia con
scheduler/bloqueo, retorno de IF=1 y paginacion activa. Guarda evidencia en
build/test-results/race-<RAM>-serial.log. La apariencia VGA necesita revision manual.

No es aun la entrega completa de sincronizacion: es su experimento sin
proteccion y la base para agregar la comparacion cuando exista la primitiva.
