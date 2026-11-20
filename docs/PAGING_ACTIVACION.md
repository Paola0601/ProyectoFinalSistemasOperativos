# Activación y pruebas de paginación

## Objetivo
Habilitar la paginación de miniOS en arquitectura x86 de 32 bits,
manteniendo el funcionamiento del kernel y sus módulos integrados.

## Implementación
Se amplió el mapeo identidad al primer GiB de direcciones físicas.
La página cero permanece sin mapear.

El directorio de páginas y las 256 tablas se reservan mediante
el gestor de frames, utilizando memoria física inferior a 4 MiB.

Después de preparar las estructuras, paging_enable() carga CR3
con la dirección del directorio y activa el bit PG de CR0.

Las operaciones de mapeo y desmapeo invalidan la entrada
correspondiente de la TLB mediante INVLPG cuando PG está activo.

## Verificación
El comando paginginfo muestra el directorio, las tablas y
el estado de CR0.PG.

El comando pagingtest comprueba la traducción mediante una lectura
y escritura real a través de una dirección virtual.

Pruebas ejecutadas satisfactoriamente:
- pagingtest y frametest
- make test-scheduler
- make test-bloqueo
- Bloqueo en QEMU con 32, 128 y 256 MiB de RAM
- python3 tests/qemu_irq.py
- python3 tests/qemu_ramfs.py
- python3 tests/qemu_smoke.py
- make test-contexto

## Alcance
El mapeo identidad inicial cubre direcciones hasta 1 GiB.
La validación realizada corresponde al entorno QEMU del proyecto.
No se implementan todavía memoria virtual por proceso,
paginación bajo demanda ni intercambio con disco.
