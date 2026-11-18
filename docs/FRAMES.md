# Gestor de memoria fisica: frames de 4 KiB

**Responsable:** Romina — Dia 4 del proyecto miniOS.

## Objetivo

Asignar y liberar frames fisicos mediante dos bitmaps estaticos en el kernel. El gestor
interpreta el mapa de memoria recibido por Multiboot2 (etiqueta tipo 6) y solamente
permite utilizar paginas completas de regiones marcadas como disponibles (tipo 1).

## Seguridad y reservas

- Las regiones reservadas prevalecen sobre las disponibles ante solapamientos.
- Se excluyen los primeros 1 MiB, el kernel hasta `__kernel_end` (incluye `.bss` y pilas),
  el bloque de informacion de Multiboot2 y cualquier modulo de arranque (etiqueta tipo 3).
- Se rechazan entradas malformadas y se verifican alineacion, tamanos y desbordamientos.
- `frames_free` solo libera direcciones alineadas y previamente asignadas por `frames_alloc`;
  el doble `free` y liberar memoria ajena devuelven `FALSE`.
- Las operaciones de asignacion/liberacion conservan el estado IF en un solo procesador.

## Interfaz

- `frames_init(mbi)` inicializa o falla de forma segura.
- `frames_alloc()` devuelve direccion fisica alineada; `0` indica falta de frames.
- `frames_free(addr)` devuelve TRUE si libero una asignacion valida.
- `frames_commands_init()` registra `framesinfo` y `frametest` en el shell existente.

## Pruebas en QEMU

1. `make clean && make` (verificar ISO creada sin errores).
2. `qemu-system-i386 -cdrom build/miniOS.iso -m 128M -display gtk`.
3. `help`: verificar comandos `framesinfo` y `frametest`.
4. `meminfo`: regiones Multiboot2 intactas; comprobar que la consola responde.
5. `framesinfo`: estado inicial y cantidad de frames asignables.
6. `frametest`: debe mostrar `PASS`, dos direcciones distintas y rechazo de doble `free`.
7. `framesinfo`: verificar que no se perdieron frames despues de la prueba.
8. `fsinfo`, `touch prueba`, `write prueba hola`, `cat prueba`, `rm prueba`:
   verificar que RAMFS sigue funcionando.
9. Probar tambien con QEMU `-m 32M`, `-m 128M` y `-m 256M`.

## Alcance y limites

- MiniOS i386: se administran solo direcciones fisicas inferiores a 4 GiB.
- Se utiliza un bitmap estatico (256 KiB en total); busqueda circular O(n) en peor caso.
- Es un gestor de frames fisicos, **no** un `malloc` de C ni habilita paginacion.
- `frames_alloc` devuelve direcciones fisicas, no punteros virtuales; la paginacion
  posterior debe mapearlas antes de usarlas cuando ya no exista mapeo identidad.
- No se libera automaticamente la memoria del bootloader y no se soporta SMP.
