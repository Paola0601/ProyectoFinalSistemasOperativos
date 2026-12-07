# Guion de defensa de miniOS

Desde Ubuntu o WSL, abre una sesión de demostración con una imagen de datos
nueva. Guarda el valor de la ruta si quieres volver a abrir la misma sesión
después de cerrar QEMU.

```sh
cd ~/proyectos/miniOS
demo_dir=$(mktemp -d)
make run RAMFS_IMAGE="$demo_dir/defensa.img"
```

`make run` arranca la ISO integrada con un USB FAT32 emulado de solo lectura. Dentro de miniOS, **TERM** es la terminal gráfica,
**CONSOLA** abre el shell de recuperación y **AJUSTE** abre Configuración.
Desde Consola, `desktop` vuelve al escritorio. Deja la prueba que reinicia
el invitado para el final.

## Nueve requisitos en vivo

| Requisito | Dónde y qué ejecutar | Resultado esperado y concepto para explicar |
| --- | --- | --- |
| 1. Kernel y arranque | José inicia la ISO. Abre TERM y ejecuta `info` y `dmesg`. | El escritorio responde y el registro muestra inicialización de teclado, temporizador y almacenamiento. GRUB entrega al kernel la información Multiboot2. La entrada en ensamblador prepara la ejecución de `kmain`. El kernel inicializa los componentes que usa el escritorio. |
| 2. Shell con comandos propios | Paola abre TERM y ejecuta `help`, `mkdir defensa`, `cd defensa` y `pwd`. | La ayuda enumera órdenes y `pwd` muestra `/defensa`. El shell separa la orden de sus argumentos y despacha la función registrada. Ejecuta `cd /` para volver a la raíz. |
| 3. Gestión de procesos y PCB | León abre TERM y TERM 2. Ejecuta el programa interactivo de Pinky descrito abajo y consulta `ps` al terminar. | El mismo PID aparece como `Blocked` y después `Exited`. Señala PID, PPID, estado y número de hilos en el PCB. El TCB conserva el contexto de ejecución de cada hilo. |
| 4. Planificación de CPU | León entra en Consola y ejecuta `schedtest`. | La carga de prueba muestra `ABCABCABC` y un quantum de tres ticks. El temporizador interrumpe al hilo cuando agota su turno y Round Robin lo devuelve al final de la cola de listos. |
| 5. Hilos y sincronización | En Consola, León o Paola ejecuta `racetest` y `racetest protected`. | En la carga preparada el contador termina en 10 sin protección y en 20 con semáforo. Los hilos actualizan el mismo dato y el semáforo protege la lectura y la escritura que forman la actualización. |
| 6. Memoria y paginación | Romina ejecuta `framesinfo`, `frametest`, `paginginfo` y `pagingtest` en Consola. Puede volver con `desktop` y mostrar **Configuración → Memoria**. | La prueba reserva y devuelve frames y el contador recupera su valor. Las tablas de páginas traducen direcciones virtuales a frames físicos. |
| 7. Manejo de entrada y salida | José mueve el ratón, abre **Configuración → Dispositivos** y usa `devices`, `usbcat PRUEBA.TXT` y `dmesg` en TERM. | Se leen dos líneas, incluida «Segunda linea desde FAT32». El registro indica montaje FAT32 de solo lectura. Describe el camino UHCI → bloques → FAT32 y muestra cómo teclado y ratón envían eventos al invitado. |
| 8. Sistema de archivos virtual | Paola ejecuta en TERM `touch defensa/nota.txt`, `write defensa/nota.txt Evidencia de miniOS`, `cp defensa/nota.txt defensa/copia.txt`, `cat defensa/copia.txt` y `fsinfo`. Para cerrar, usa `syncfs` en TERM, `reboot save` en Consola y vuelve a leer la copia tras el reinicio. | Aparece «Evidencia de miniOS» antes y después. El shell resuelve rutas en RAMFS. `syncfs` guarda los datos en el disco ATA virtual de la demo. |
| 9. Detección y gestión de deadlocks | Paola o León abre **Configuración → Deadlocks** y sigue los pasos de abajo. En Consola están `deadlocktest` y `deadlocktest safe`. | El detector encuentra un ciclo real entre dos hilos. En el caso seguro ambos terminan. La limpieza cancela solo el grupo del experimento y libera sus pilas y mutexes. |

## Deadlocks paso a paso

1. Pulsa **Probar ciclo**. La tabla de R1 y R2 guarda el propietario y el
   hilo en espera que leyó el kernel en cada paso. Pulsa **Siguiente**
   hasta ver las dos dependencias.
2. Con el ciclo detectado, lee la tabla por filas. R1 pertenece al hilo 1
   y lo espera el hilo 2. R2 pertenece al hilo 2 y lo espera el hilo 1.
   Cada hilo necesita un mutex que conserva el otro. La siguiente captura
   muestra el resultado de cancelar el grupo y liberar sus dos pilas.
3. Pulsa **Caso seguro**. Ambos hilos piden R1 antes de R2. Puede haber
   espera durante la ejecución. En el paso final se ve que ambos terminan
   y que los dos mutexes están libres.
4. La prueba termina al pulsar su botón. **Siguiente** recorre las capturas
   guardadas. **Volver** conserva la traza para retomarla después.

En TERM, el **+** abre o enfoca una segunda ventana con salida e historial
de edición independientes. La carpeta actual se comparte en este incremento.
Con **F11** se activa la pantalla completa de una aplicación. **Esc** o el
botón **Salir pantalla** restauran la ventana. **Ctrl+Alt+F** cambia la pantalla
completa del emulador QEMU.

## Pinky

Desde Consola, crea mayor.pky con touch y usa write para escribir
a = 8; b = 5; si a > b imprimir a sino imprimir b
en una sola línea. Después ejecuta run pinky mayor.pky y consulta ps.
También puedes usar spawn pinky mayor.pky y luego start.

Para probar empate usa si a == b imprimir 1 sino imprimir 0.
Para sumar usa s = a + b; imprimir s. Se admiten variables de una letra,
enteros de 0 a 999999, hasta 16 instrucciones y un archivo de hasta
256 bytes. El punto y coma o salto de línea separa instrucciones.

## Demo de Pinky interactivo en dos terminales

En la sesión de defensa, abre TERM y pulsa
su primer + para abrir TERM 2. En TERM 1 escribe cada orden por separado:

    touch comparar.pky
    write comparar.pky leer a; leer b; comparar a b
    cat comparar.pky
    run pinky comparar.pky

Mientras TERM 1 muestra «Ingresa a», escribe htop live en TERM 2. El
mismo PID aparece como Blocked. Puedes desplazarte con la barra, la rueda o RePág y AvPág.
El campo Espera acumula ticks del PIT
hasta que llega un número. Total mide desde que se crea el proceso y CPU
cuenta ticks durante su ejecución. Un turno breve puede sumar cero ticks
de CPU. La métrica Espera se refiere a la entrada de Pinky.

Vuelve a TERM 1 y escribe 8 y 5, uno por vez. Aparece «Mayor 8» y TERM 2
muestra el mismo PID como Exited. Repite con 2 y 7 y con 4 y 4. Si escribes
letras, puedes reintentar. Ctrl+C cancela el proceso bloqueado en su
terminal. En la vista en vivo, Salir, Esc, q o Ctrl+C devuelven el control a TERM 2.
El comando htop sin argumentos conserva la consulta puntual.

Los enteros válidos van de 0 a 999999. Usa run pinky para los programas
que requieren lectura. La misma orden funciona desde CONSOLA.

En CONSOLA y TERM, usa las flechas izquierda y derecha para corregir
una orden. Inicio y Fin llevan a los límites de la orden cuando hay
un borrador. RePág y AvPág permiten consultar la salida anterior.
En pruebas automatizadas, usa make test-pinky-interactivo.

## Cómo leer las métricas del monitor

Maximiza TERM para una tabla con una fila por proceso. El porcentaje de
CPU compara los ticks contabilizados para el PID entre muestras de 50
ticks del PIT. El total del encabezado se refiere a los procesos
registrados. No incluye el trabajo del escritorio ni el del kernel por
fuera de esos procesos. La columna de RAM cuenta las pilas dinámicas y
el frame de datos que se asignaron al proceso. La memoria compartida
se excluye. La RAM del encabezado compara el espacio asignado con el
total que gestiona el asignador de frames.

## Mostrar entrada, salida y red

Desde TERM ejecuta dmesg para ver los eventos del arranque, el teclado,
el temporizador y el disco. Con `make run`, ejecuta `usbcat PRUEBA.TXT`
y después `dmesg`. La segunda salida muestra que se montó FAT32. Para
demostrar persistencia, escribe una nota, usa syncfs y vuelve a mirar
dmesg para ver el evento ATA.

Arranca con make run para usar la red de usuario de QEMU. Desde TERM,
ejecuta netinfo y resolve detectportal.firefox.com. En NAVEGADOR abre
http://detectportal.firefox.com/success.txt y revisa si muestra success.
La dirección HTTP externa depende de la conectividad del anfitrión.
La alternativa local está descrita en la guía NAVEGADOR.md.

## Ensayo de grabación desde el escritorio

En Ubuntu o WSL, inicia la ISO con un disco de ensayo. Para volver a entrar
con los archivos guardados, conserva la ruta del mismo disco.

    cd ~/proyectos/miniOS
    demo_dir=$(mktemp -d)
    make run RAMFS_IMAGE="$demo_dir/defensa.img"

Desde **TERM**, prueba una carpeta y una nota nueva:

    help archivos
    mkdir prueba
    cd prueba
    pwd
    ls
    touch pao.txt
    write pao.txt me gustan los gatos
    append pao.txt . Tambien me gustan los perros
    cat pao.txt
    cd /
    syncfs

Al entrar, pwd muestra /prueba y ls indica que esa carpeta está vacía.
En Archivos puedes abrir prueba y después pao.txt. Para reiniciar, en
Configuración elige Reiniciar y Guardar y continuar. En la nueva sesión
usa cat /prueba/pao.txt. Descartar y continuar conserva la última copia
guardada y pierde cambios que todavía estaban en RAM o en un editor abierto.

En **TERM**, help procesos muestra las variantes disponibles. Para ensayar
con juegos, usa start snake y start brick o abre ambos desde sus iconos.
Con los dos juegos abiertos usa un solo TERM para alternar entre htop live
y la línea de órdenes. Anota el PID de SNAKE, sal con q y ejecuta kill PID
con el valor anotado. SNAKE se cierra, el monitor muestra Killed y BRICK
continúa. wait PID consulta el código de salida en TERM. Para observar
Pinky e introducir sus datos al mismo tiempo, deja abiertos TERM y TERM 2.

En **Consola**, schedtest comprueba Round Robin, racetest y racetest protected
comparan el contador, frametest y pagingtest verifican memoria y paginación.
Usa desktop para regresar al entorno gráfico. En TERM también puedes
consultar devices, usbcat PRUEBA.TXT y dmesg. El USB incluido es emulado.

Abre **Comandos** desde el escritorio o COMANDOS.TXT desde Archivos. En el
Bloc selecciona una línea con Mayús y las flechas, y copia con Ctrl+C.
En TERM pega con Ctrl+Mayús+V y pulsa Enter. En el campo URL del navegador
usa Ctrl+V. El portapapeles se comparte entre las aplicaciones de miniOS.
Puedes copiar una sola orden por vez, ya que TERM rechaza pegados multilínea.
En la nota, la URL ocupa la última línea. Pulsa Fin y después Mayús+Inicio
para seleccionarla completa.

Para el navegador, en otra ventana de Ubuntu o WSL abre el servidor local:

    cd ~/proyectos/miniOS
    python3 tests/qemu_web.py --serve

Abre **Navegador**, pulsa Demo FIPS y después Enter, o pega esta URL:

    http://10.0.2.2:8080/fips/index.html

La guía sirve para mostrar lectura de texto y HTML básico con enlaces por
HTTP. Atrás y Adelante recorren las páginas visitadas, Recargar vuelve a
pedir la página actual, Historial muestra las visitas de la sesión y Guardar
copia el texto en una nota. Para el cierre, usa Configuración → Deadlocks:
Probar ciclo, Siguiente hasta la limpieza, y Caso seguro hasta ver los dos
hilos terminados.

## Entregables por cerrar

| Entregable | Estado y cierre |
| --- | --- |
| Código fuente y repositorio Git | La etiqueta `v1.2.0` identifica el código de defensa. Usa `git rev-parse v1.2.0^{commit}` para obtener el SHA que se cita en el informe. |
| Informe técnico | Consolidar arranque, PCB/TCB, Round Robin, frames, paginación, E/S, RAMFS y el ciclo de mutexes. Usar el resultado de cada demo y explicar qué decisión se tomó y por qué. |
| Manual de instalación y uso | Actualizar las instrucciones para construir la ISO, arrancar con un disco de demo y repetir las pruebas desde otro equipo. La base está en [MANUAL-V1.md](MANUAL-V1.md). |
| Pruebas y experimentos | Anexar el resumen de [VALIDACION-V1.md](VALIDACION-V1.md), los logs y las capturas de Pinky y el detector. |
| Presentación y demostración funcional | Preparar las diapositivas y ensayar el cambio de expositores. Dejar la prueba de reinicio para el cierre y usar la ISO local para evitar depender de internet. |
