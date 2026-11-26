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
