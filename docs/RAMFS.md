# RAMFS: archivos en memoria - Paola, 16/11/2026

## Alcance

Sistema de archivos plano en RAM: 16 archivos, nombres ASCII de 1 a 31
caracteres (letras, numeros, punto, guion y guion bajo), hasta 256 bytes por
archivo. No admite nombres . o .. ni directorios. Diferencia mayusculas.
Usa almacenamiento estatico .bss: no depende de malloc, procesos ni del
asignador de Romina. Todos los archivos desaparecen al reiniciar.

No hay persistencia en disco, descriptores abiertos, permisos ni VFS generico
con puntos de montaje. La API no es segura para concurrencia ni IRQ: coordinar
un bloqueo cuando se integren threads. El almacenamiento .bss forma parte del
kernel y debe quedar reservado al implementar el gestor de memoria.

## Comandos

```
ls
touch nota
write nota hola equipo
cat nota
ls
rm nota
cat nota
```

touch crea un archivo vacio y rechaza duplicados. write reemplaza por completo
el contenido de un archivo existente, sin crearlo; write nota lo vacia. cat
imprime exactamente su contenido y luego un salto. ls muestra nombres/tamanos
y rm libera el slot. Crear un archivo nuevo reutiliza slots libres.
El registro hace que los siete comandos aparezcan automaticamente en help.

La shell limita toda la linea a 127 caracteres, asi que no permite escribir
los 256 bytes en una sola orden; la capacidad completa se prueba mediante la
API. No hay comillas, escapes ni redireccion. No usar texto binario con
controles de terminal desde la shell; la API si guarda bytes y longitud.

## API

ramfs_init vacia el sistema (solo al arrancar); create/write/read/remove operan
por nombre. stat permite recorrer slots y copia nombre y tamano. read devuelve
la longitud requerida; con buffer insuficiente devuelve TOO_LARGE sin copiar.
No agrega terminador NUL. write valida antes de modificar y no trunca ante
errores. Errores: INVALID, EXISTS, NOT_FOUND, FULL y TOO_LARGE (ramfs.h).

kernel.c solo agrega inicializacion/registro antes de shell_run; no modifica
excepciones, planificacion, interrupciones ni memoria de otros integrantes.

## Pruebas

make -B
python3 tests/test_ramfs.py
python3 tests/test_registry.py
python3 tests/qemu_smoke.py
python3 tests/qemu_ramfs.py

Las pruebas API verifican nombres y limites, duplicados, datos binarios,
lecturas pequenas, sobrescritura, escritura fallida sin cambios, capacidad,
borrado/reutilizacion y reinicializacion. QEMU prueba comandos reales por PS/2
y verifica salida COM1, errores y tabla llena. No valida apariencia visual ni
persistencia en un disco: no se implementa almacenamiento persistente.

## Resultado observado: 16/11/2026

Compilacion completa sin advertencias C; Multiboot2 reconocido. API RAMFS y
registro: PASS. Shell original: arranque + 12 casos PASS. RAMFS en QEMU:
32 casos PASS, incluidos tabla llena, eliminacion y reutilizacion. Evidencia
en build/test-results/ramfs-results.txt y ramfs-serial.log. La prueba de nombre
con slash usa el scancode PS/2 slash; no escribe por la entrada serie.

## Append

`append nombre texto` concatena bytes al final de un archivo existente. No
inserta espacios ni saltos de linea automaticamente: write nota hola seguido
de append nota mundo produce holamundo. Los separadores iniciales del texto
se omiten, igual que en write. append nota sin texto no cambia el contenido.
No crea archivos inexistentes. Si no cabe todo, devuelve un error y conserva
contenido y tamano anteriores. La API ramfs_append admite datos binarios y
comprueba espacio restante sin sumar longitudes potencialmente desbordadas.

Pruebas adicionales: concatenacion, vacio, inexistente, punteros invalidos,
longitud extrema, limite exacto de 256 y rechazo sin modificacion. QEMU
comprueba tambien la ayuda de uso, 200 bytes acumulados y limite exacto.

## Fsinfo

`fsinfo` recorre los slots con ramfs_stat y muestra archivos ocupados/libres,
bytes de contenido almacenado y capacidad por archivo. Cuenta tambien los
archivos vacios como slots ocupados. No representa memoria RAM libre del
equipo: el almacenamiento del RAMFS esta reservado estaticamente y borrar
un archivo solo permite reutilizar su slot. No acepta argumentos.

Pruebas en QEMU: tabla llena, borrado de archivo con 256 bytes, archivo vacio,
escritura y append (9 bytes), rechazo de argumentos y presencia en help.

## Correccion solicitada en revision por Leon

Una orden que exceda los 127 caracteres ahora se descarta completa al pulsar
Enter, informa un error y no ejecuta ningun handler. write/append conservan
contenido y tamano anteriores y no responden OK. Tras exceder el limite,
retroceso no recupera la orden: pulsar Enter y escribirla otra vez. Antes del
limite, retroceso funciona normalmente. La siguiente orden vuelve a funcionar.

Regresiones QEMU: 127 caracteres aceptados y 128 rechazados para write y
append, el caso de contenido de 120 caracteres reportado, contenido/tamano
sin cambios, ausencia de OK y recuperacion con una orden corta posterior.

Resultado de regresion: API RAMFS y registro PASS; 12 casos de shell y 76
casos RAMFS en QEMU PASS, incluidos limites exactos y rechazo sin cambios.

## Cierre de operaciones y errores (19/11/2026)

touch/cat/rm exigen exactamente un nombre. Aceptan espacios o tabulaciones
finales, pero rechazan argumentos adicionales antes de ejecutar la operacion.
Las ordenes incompletas indican su uso; ls/fsinfo aceptan solo separadores
finales. La API sigue validando nombres y capacidad. write/append conservan
espacios internos del contenido y su comportamiento de reemplazo/concatenacion.

Ejecutar python3 tests/qemu_ramfs_errors.py para probar estas validaciones,
limites de nombres de 31/32 caracteres, inexistentes y preservacion de datos
tras errores. No incorpora scheduler, paginacion ni bloqueos concurrentes.
