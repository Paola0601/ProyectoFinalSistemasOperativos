# Pruebas de integración de E/S y memoria

## Actividad del 20 de noviembre de 2026

Responsables: José y Romina.
Versión evaluada de main: 0695f39.
Entorno de pruebas: Arch Linux y QEMU x86.

## Objetivo

Verificar el funcionamiento integrado de la gestión de memoria
y entrada/salida después de incorporar los módulos de
sincronización y semáforos.

## Resultados

| Prueba | Resultado |
|---|---|
| Compilación y arranque | PASS |
| meminfo | PASS |
| frametest | PASS |
| paginginfo | Paginación activa |
| pagingtest | PASS |
| qemu_irq.py | PASS |
| qemu_ramfs.py | PASS |
| make test-scheduler | PASS |
| make test-bloqueo | PASS |
| make test-sincronizacion | PASS |

## Verificación de memoria

| Contador | Antes | Después |
|---|---|---|
| Total asignables | 0x7E8B | 0x7E8B |
| Libres | 0x7D8A | 0x7D8A |
| Ocupados | 0x0101 | 0x0101 |

Se conservaron los 257 frames reservados para paginación.
No se detectaron fugas durante las pruebas ejecutadas.

## Verificación de paginación

- CR0: 0x80000011.
- CR3: 0x00153000.
- 256 tablas de páginas activas.
- Página cero sin mapear.
- Mapeo, consulta y desmapeo satisfactorios.

## Entrada y salida

Se verificó el funcionamiento de las interrupciones,
el temporizador PIT, el teclado PS/2 y las operaciones
de RAMFS con la paginación habilitada.

## Integración con sincronización

El experimento de contador compartido obtuvo:

- Sin protección: 10.
- Con semáforo: 20.
- Resultado esperado con protección: 20.

La prueba confirmó la recuperación de los recursos de memoria.
También se verificaron el scheduler y el bloqueo de tareas.

## Conclusiones

Las pruebas realizadas sobre la versión integrada finalizaron
satisfactoriamente. No fue necesario modificar el código fuente
ni realizar correcciones adicionales.

Se registran estos resultados para la revisión de José y
la validación conjunta de la actividad del día 20.
