# Agregar archivos en RAM y comandos de shell

Implementa un almacen plano de 16 archivos de hasta 256 bytes, con nombres de
hasta 31 caracteres. Agrega ls, touch, write, cat y rm usando el registro de
comandos existente. Incluye API para crear, reemplazar, leer, eliminar y
consultar slots, errores explicitos y documentacion de limites.

La unica conexion con el kernel es inicializar RAMFS y registrar sus comandos
antes de shell_run. No cambia modulos de excepciones, procesos ni memoria.

Validacion: make -B; grub-file; test_ramfs.py y test_registry.py; qemu_smoke.py
(12 casos) y qemu_ramfs.py (32 casos); git diff --check. Todos correctos.
Evidencia generada en build/test-results/. No se verifico visualmente VGA.

Limites: no persistencia, directorios, permisos ni concurrencia. La shell
limita la longitud de una orden a 127 caracteres; la API admite 256 bytes.
Las pruebas API cubren esa capacidad, datos binarios y errores sin cambios.

Base: main dc07df0. Revision propuesta: Leon. No integrar sin revision.
