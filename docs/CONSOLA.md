# Consola y registro de comandos - Paola, 14/11/2026

## Diseno

`console.c` concentra salida VGA + COM1, borrado, retroceso, colores VGA
y numeros hexadecimales. `shell.c` lee la linea y despacha comandos.
`commands.c` guarda un registro estatico de hasta 32 descriptores sin malloc.
`help` recorre ese registro: no hay que duplicar la lista de ayuda.

## Agregar un comando desde otro modulo

```c
#include "shell.h"
#include "console.h"
static void ps_command(const char* args) {
    (void)args;
    console_line("Aqui se consultara el modulo de procesos real");
}
int process_commands_init(void) {
    static const struct shell_command ps = {"ps", "lista procesos", ps_command};
    return shell_register_command(&ps);
}
```

Es solo un ejemplo de interfaz, no implementa procesos. Invocar la funcion
de registro desde la inicializacion del modulo antes de `shell_run`, comprobar
su resultado y reservar cuatro plazas para help/clear/echo/info. No registrar
esos nombres desde otro modulo. El registro copia el descriptor, pero las
cadenas deben seguir existiendo (preferir literales/estaticas).

Errores: -1 descriptor/nombre invalido; -2 duplicado; -3 capacidad agotada.
No se permiten nombres vacios, con espacios, controles o caracteres no ASCII.
No hay registro concurrente, desregistro ni seguridad desde interrupciones.
Los handlers reciben los argumentos sin los separadores iniciales; conservar
los espacios internos de echo es intencional. No guardarlos tras terminar.

## Pruebas

`python3 tests/test_registry.py`: compila el registro sin hardware y verifica
descriptores invalidos, duplicados, capacidad e indices.

`make -B && python3 tests/qemu_smoke.py`: arranca QEMU sin ventana, envia
teclas PS/2 por QMP y comprueba respuestas por COM1. Guarda evidencia en
`build/test-results/`. Incluye ayuda, info, echo, error, linea vacia, espacios,
tabulacion, retroceso, clear y limite de entrada. No demuestra fidelidad visual
VGA ni valida teclado fisico o concurrencia.

## Limites y coordinacion

La entrada sigue siendo polling y no hay multitarea. Esta tarea no modifica
boot, temporizador, IRQ ni Makefile, que corresponden a Jose. Antes de introducir
threads se debera acordar bloqueo de salida y entrada no bloqueante. Los colores
solo afectan VGA; COM1 recibe texto y escapes de limpieza. No hay interfaz grafica.

## Resultado observado el 14/11/2026

- Reconstruccion completa con make -B: exitosa, sin advertencias C.
- grub-file reconoce Multiboot2.
- Registro: validacion, copia del descriptor, duplicados, capacidad e indices: PASS.
- QEMU: arranque y 12 casos de shell: PASS; evidencia en build/test-results/.
- git diff --check: sin errores.
- No se verifico visualmente una ventana grafica; las respuestas se comprobaron
  por COM1 tras enviar teclas PS/2 emuladas.
