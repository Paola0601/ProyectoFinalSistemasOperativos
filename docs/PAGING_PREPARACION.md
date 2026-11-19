# Preparacion de paginacion x86 (18 de noviembre)

Este cambio prepara las estructuras de paginacion de 32 bits **sin activar** `CR0.PG` ni cargar `CR3`.

- `paging_prepare()`: reserva un directorio fisico de 4 KiB con `frames_alloc()`, crea una tabla y establece mapeo identidad desde `0x00001000` hasta `0x003FFFFF`. La pagina cero permanece sin mapear.
- `paging_map(virtual, physical, flags)`: inserta una asociacion de paginas de 4 KiB, rechazando una entrada ya presente; puede crear una tabla adicional mediante `frames_alloc()`.
- `paging_lookup(virtual, &physical, &flags)`: inspecciona las entradas preparadas y devuelve direccion fisica con su desplazamiento.
- `paging_unmap(virtual)`: retira mapeos fuera del bloque de identidad y libera la tabla si queda vacia; **no libera el frame de datos**.
- `paging_directory_phys()`: devuelve la direccion fisica del directorio para la siguiente fase.
- `paginginfo` y `pagingtest`: comandos de consulta y prueba desde el shell.

## Ejecucion

```sh
make clean && make
qemu-system-i386 -cdrom build/miniOS.iso -m 128M -display gtk
```

En el shell:

```
framesinfo
paginginfo
pagingtest
paginginfo
framesinfo
meminfo
ticks
```

Resultado esperado de `pagingtest`:

```
PASS pagingtest: mapeo, consulta y desmapeo.
```

Ademas, repetir `python3 tests/qemu_irq.py`, `python3 tests/qemu_ramfs.py` y `python3 tests/qemu_smoke.py` desde el anfitrion.

## Limites y trabajo pendiente

- Las funciones inspeccionan las tablas por direccion fisica **mientras la paginacion esta desactivada**. Para modificar tablas despues de activar PG se requerira acceso virtual seguro a sus frames o un mapeo recursivo.
- Se reservan dos frames bajos en condiciones normales: directorio y tabla de identidad. `framesinfo` mostrara esos frames como ocupados.
- La funcion `frames_alloc_below(0x00400000)` busca solamente frames libres por debajo de 4 MiB; no rechaza un frame alto si existe uno bajo disponible.
- `paging_map()` rechaza explicitamente la pagina virtual cero. `pagingtest` comprueba esta proteccion.
- Solo se prepara identidad para los primeros 4 MiB (excepto pagina cero). Antes de activar PG debe revisarse que kernel, pila, MBI, VGA, tablas e interacciones con IRQ queden accesibles y que `__kernel_end` permanezca por debajo del limite.
- Se reserva la pagina cero sin mapear; todavia no se configura #PF/CR2 ni se activa CR0.PG.
- No libera los frames de datos asociados a cada pagina. El propietario de cada frame debe gestionar su vida util.
- No usar `paging_map()` o `paging_unmap()` despues de activar PG sin adaptar los accesos a las tablas y la invalidacion de TLB.
