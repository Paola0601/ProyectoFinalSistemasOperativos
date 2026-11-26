# Demo de deadlocks: integracion de Paola con el detector de Leon

## Alcance

Leon implemento Mutex, propietarios/esperas y deadlock::find_cycle (PR #14).
Paola integra un caso reproducible, control sin ciclo, comandos y pruebas.
No se duplica el detector ni se decide que hay deadlock solo porque run
devuelva false. La salida usa los TID y nombres del reporte real.

## Prueba manual

make
make run

En MiniOS:
framesinfo
deadlocktest
framesinfo
deadlocktest safe
tasks

Dos mutexes R1/R2 y dos hilos con pilas dinamicas. A adquiere R1, cede y
espera R2; B adquiere R2, cede y espera R1. Ambos quedan Blocked.
scheduler::run(0) devuelve el control. ANTES de cancelar se consulta
find_cycle y se conserva el reporte para mostrarlo:

Detector: ciclo de 2 hilos
TID 1 espera R2 de TID 2
TID 2 espera R1 de TID 1
PASS deadlocktest: ciclo detectado

Los nombres R1/R2 son literales estaticos: siguen vivos al mostrar la captura
despues de limpiar. No son filas fijas impresas como supuesto resultado.

## Limpieza y control

Se cancela solo el grupo de demo desde el kernel. El codigo de Leon limpia
colas y propietarios y devuelve las pilas. Se verifica que no queden duenos,
frames ni ciclos antes de destruir los mutexes locales. No se fuerza un
despertar fingiendo la entrega de un recurso.

safe pide R1 y despues R2 en ambos hilos. Puede haber espera normal, pero no
circular: ambos terminan, el detector devuelve sin ciclo y no se cancela.
tasks muestra dos Finished. Tras el caso circular, tasks queda sin grupo.

La recuperacion cancela el grupo completo, no elige victimas ni hace rollback.
Si existe otro grupo pendiente, la demo se rechaza sin cancelarlo.

## Limites

Un CPU, scheduler::run(0) y cesiones cooperativas. IRQ se deshabilita durante
la breve ejecucion y se restaura al regresar. No se prueba la aparicion
espontanea del ciclo bajo Round Robin. No se esperan ticks con IF=0.
El detector cubre mutexes con propietario, no semaforos de conteo.

## Pruebas y evidencia

python3 tests/qemu_deadlock_demo.py qemu-system-i386 build/miniOS.iso
python3 tests/qemu_deadlock_demo.py qemu-system-i386 build/miniOS.iso 32M
python3 tests/qemu_deadlock_demo.py qemu-system-i386 build/miniOS.iso 256M
make test-deadlocks

Repeticiones del ciclo/control, argumentos invalidos, reporte, limpieza de
frames, conservacion de RAMFS y alternancia con scheduler, bloqueo y semaforos.
Se comprueba IF=1 y paginacion activa. Salida serie en
build/test-results/deadlock-demo-<RAM>-serial.log. Apariencia VGA no verificada.
