# Consola reutilizable y registro extensible de comandos

La shell tenia la salida VGA/serie y el despacho de comandos acoplados en
un solo archivo. Este cambio extrae console.c/.h y agrega un registro de
descriptores con handler y ayuda. Los nuevos modulos pueden registrar comandos
sin editar el despachador; help muestra el registro automaticamente.

Se conservan help, clear, echo e info, y se aceptan tabulaciones como separadores.
El registro valida descriptores, nombres, duplicados y su limite de 32 entradas.
Se documentan inicializacion, vida de cadenas y restricciones de concurrencia.

## Validacion

- make -B y grub-file --is-x86-multiboot2 build/kernel.elf: correctos.
- python3 tests/test_registry.py: PASS.
- python3 tests/qemu_smoke.py: arranque y 12 casos PASS.
- git diff --check: correcto.

## Limites

Entrada PS/2 por polling; COM1 solo salida. Sin seguridad concurrente ni uso
desde IRQ. No se agregan archivos, procesos, memoria ni interfaz grafica.
La fidelidad visual VGA requiere comprobacion manual adicional.

Rama base revisada: jose-kernel-base, a516594. Todavia no existe main en las
referencias revisadas; acordar la rama destino antes de abrir el PR. Revisor
propuesto: Leon. No se ha publicado ni integrado este trabajo.
