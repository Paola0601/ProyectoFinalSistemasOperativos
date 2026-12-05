# Validacion de la candidata miniOS 1.0.0-rc1

Fecha: 26/11/2026. Rama de trabajo: feat/paola-procesos-ipc-v1.
Base compartida: 78c8d6736d09cbd80686c8d1f0e80bfaff7c97ba.
Los cambios de esta candidata todavia necesitan revision y aprobacion de commits.

## Entorno

- GCC: 15.2.0
- G++: 15.2.0
- QEMU: QEMU emulator version 10.2.1 (Debian 1:10.2.1+ds-1ubuntu3.2)
- Kernel anfitrion: 6.18.33.2-microsoft-standard-WSL2

## Regresiones ejecutadas

| Prueba | Comando | Resultado |
|---|---|---|
| build | make -B | PASS |
| procesos_errores_128 | make test-procesos | PASS |
| procesos_32 | python3 tests/qemu_processes.py qemu-system-i386 build/miniOS.iso 32M | PASS |
| procesos_256 | python3 tests/qemu_processes.py qemu-system-i386 build/miniOS.iso 256M | PASS |
| contexto | make test-contexto | PASS |
| scheduler | make test-scheduler | PASS |
| bloqueo | make test-bloqueo | PASS |
| sincronizacion | make test-sincronizacion | PASS |
| deadlocks | make test-deadlocks | PASS |
| demo_deadlocks | python3 tests/qemu_deadlock_demo.py qemu-system-i386 build/miniOS.iso | PASS |
| api_ramfs | python3 tests/test_ramfs.py | PASS |
| registro | python3 tests/test_registry.py | PASS |
| irq | python3 tests/qemu_irq.py | PASS |
| consola | python3 tests/qemu_smoke.py | PASS |
| errores_archivos | python3 tests/qemu_ramfs_errors.py | PASS |
| archivos | python3 tests/qemu_ramfs.py | PASS |

## Comprobacion final tras ajustar reloj y PCB

| Prueba | Comando | Resultado |
|---|---|---|
| final_build | make -B | PASS |
| final_procesos_128 | make test-procesos | PASS |
| final_procesos_32 | python3 tests/qemu_processes.py qemu-system-i386 build/miniOS.iso 32M | PASS |
| final_procesos_256 | python3 tests/qemu_processes.py qemu-system-i386 build/miniOS.iso 256M | PASS |
| final_consola | python3 tests/qemu_smoke.py | PASS |

## Evidencia y aceptacion

Los logs completos se generan en build/validacion-v1. Los tests QEMU guardan
salida serie y comandos en build/test-results y build/procesos/test-results.
La suite de procesos ejecuta 107 ordenes por arranque, ademas de los checks
del kernel en test-procesos. Incluye datos/pilas insuficientes, preparacion
parcial, conservacion de resultados, buzon lleno, estados, mensajes entre
PID distintos, scripts, monitor y memoria recuperada.

Las otras pruebas ya existentes verifican el kernel, IRQ, Round Robin,
contexto, bloqueo, semaforos, mutexes, ciclos de espera y operaciones RAMFS.

Pendiente antes de llamar estable a esta version: revision del PR, prueba
manual de la consola por el equipo y reproduccion en otra instalacion limpia.
No se verifico visualmente la ventana grafica de QEMU en esta validacion.

El modelo de procesos comparte el espacio del kernel. No certificar
aislamiento, modo usuario ni compatibilidad Linux a partir de estos tests.
El informe tecnico final y la presentacion deben consolidarse para la entrega.

## Matriz para la entrega

Resultados observados en la batería de QEMU de la rama de estabilización.
Ejecuta make test-entrega para repetir los casos de la versión que presentes.

| Requisito | Implementación y demostración | Resultado observado | Límite |
| --- | --- | --- | --- |
| Arranque | GRUB carga el ELF Multiboot2. Usa grub-file y arranca con make run. | Kernel reconocido y prompt disponible. | Invitado i386 probado en QEMU PC. |
| Shell | Registro de comandos, edición e historial. Ejecuta help y recupera un comando con ↑. | Recuperación editable y desplazamiento probados en VGA y TERM. | Línea de 127 caracteres. |
| Procesos y PCB | Ejecuta spawn counter 4, ps, start y wait con el PID asignado. | Se observan Ready y Exited, con el PID y recursos del proceso. | Los programas internos del kernel comparten su espacio de direcciones. |
| Planificación | Ejecuta schedtest. | Round Robin alternó ABCABCABC con quantum de 3 ticks. | La prueba usa una CPU y una carga preparada. |
| Hilos y sincronización | Ejecuta blocktest, racetest y racetest protected. | Se verificó bloqueo y despertar. El experimento produjo 10 incrementos sin protección y 20 con semáforo. | Son experimentos reproducibles con cargas definidas. |
| Memoria y paginación | Ejecuta frametest y pagingtest. | Asignación, liberación y traducción por la MMU comprobadas. | El gestor trabaja con frames de 4 KiB. |
| Entrada y salida | Prueba teclado, ratón, ticks, framebuffer y diskinfo. | Arranque RGB y VGA, foco, rueda y escritura ATA comprobados. | Controladores para los dispositivos emulados que aparecen en la guía. |
| Archivos | Crea una nota, guarda y reinicia con reboot save. | La nota reapareció en el mismo disco y se comprobó la recuperación desde una copia previa. | Formato dedicado a miniOS. |
| Interbloqueos | Ejecuta deadlocktest y deadlocktest safe. | Se observaron ciclos de dos y tres hilos y un caso de adquisición ordenada sin ciclo. | El detector sigue propietarios y esperas de mutexes. |

## Guion de defensa

1. José arranca el kernel, muestra help, mueve el puntero y ejecuta ticks dos veces. Explica que GRUB entrega la información inicial y el PIT genera las interrupciones que hacen avanzar los ticks.
2. León ejecuta schedtest y blocktest. Primero enseña el orden ABCABCABC. Luego muestra el paso de un hilo bloqueado a listo. Explica qué guarda un PCB, qué guarda un TCB y por qué el quantum permite alternar hilos.
3. Romina ejecuta framesinfo, frametest y pagingtest. Explica la diferencia entre reservar un frame físico y mapear una dirección virtual. El resultado esperado es recuperar los frames usados por la prueba. Con userdemo fallo puede enseñar que se termina la demo de usuario por una página ausente y que la shell sigue atendiendo.
4. Paola compara racetest con racetest protected y deadlocktest con deadlocktest safe. Explica qué dato se pierde al actualizar el contador sin exclusión y cómo el orden de adquisición evita un ciclo. Luego escribe una nota en WTEXT, la guarda, reinicia y demuestra que cat lee el mismo contenido.

Para el ensayo prepara una imagen aparte con make run RAMFS_IMAGE=build/defensa.img.
Guarda el resultado de make test-entrega junto al informe y anota el commit y la
máquina utilizados para poder repetir la demostración.
