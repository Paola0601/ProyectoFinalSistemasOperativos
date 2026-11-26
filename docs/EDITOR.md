# Editor de consola

Abre un archivo existente o un borrador nuevo con edit nombre.
Es un editor por lineas, con teclado ASCII y retroceso sobre la linea que escribes.
Las lineas nuevas se agregan al final. Para reemplazar todo, usa .clear.
Cada linea agrega un salto de linea; el limite total es 256 bytes.

- .show: muestra el borrador.
- .undo: elimina la ultima linea del borrador.
- .clear: vacia el borrador.
- .save: guarda y vuelve a la shell.
- .cancel: vuelve a la shell sin modificar el archivo.
- ..texto: agrega una linea que comienza con .texto.

Un archivo nuevo ocupa una entrada de RAMFS solo al guardar. Si el almacen
esta lleno, el editor conserva el borrador y permite cancelar.
Una linea que supera el limite se rechaza entera sin modificar el borrador.
No hay movimiento de cursor ni sustitucion de lineas intermedias.

## Crear y ejecutar un programa

Escribe cada una de estas lineas y pulsa Enter:

    edit saludo
    print hola Paola
    sleep 5
    print adios
    exit 7
    .save
    cat saludo
    run script saludo
    ps

El archivo contiene instrucciones de nuestro interprete, no codigo C ni Bash.
Los archivos se pierden al reiniciar. El editor no ejecuta tareas en segundo
plano ni accede a RAMFS desde interrupciones.

## Prueba automatizada

Ejecuta make test-editor. Verifica guardado y cancelacion, scripts ejecutados,
retroceso, deshacer, limite de 256 bytes y guardado con RAMFS lleno.
La evidencia se guarda en build/test-results/editor-serial.log.
