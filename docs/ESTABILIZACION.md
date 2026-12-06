# Estabilización de miniOS

## Arranque y tamaño

En Ubuntu/WSL 2, desde el repositorio de trabajo:

```sh
cd ~/proyectos/miniOS
make
grub-file --is-x86-multiboot2 build/kernel.elf
make run
```

Se abre el escritorio al terminar el arranque. QEMU entrega un framebuffer RGB de 1024×768
si está disponible. GRUB conserva 800×600 y 640×480 como alternativas. El
escritorio mantiene coordenadas lógicas de 640×480 y convierte posiciones de
pantalla a esa cuadrícula. La consola VGA sigue disponible en el menú de GRUB.

- **Ventana anfitriona.** Agranda QEMU arrastrando el borde o usa **View → Fullscreen** o **Ctrl+Alt+F**.
  `make run-fullscreen` inicia QEMU en pantalla completa. GTK tiene activado el
  ajuste de la imagen al tamaño de la ventana.
- **Ventana dentro de miniOS.** Usa `+` para maximizar, `-` para minimizar y
  `X` para cerrar. `F11` ocupa todo el escritorio con la aplicación enfocada.
  En TERM, maximizar muestra más columnas y filas con texto de tamaño normal.
- Si necesitas soltar el teclado y el ratón capturados, usa **Ctrl+Alt+G**.

## Demo con datos reales

1. Abre **TERM** y ejecuta `start snake`. Vuelve a enfocar TERM desde su botón en
   la barra y ejecuta `start brick`, o `start snake` para otra instancia.
2. Devuelve el foco a TERM y ejecuta `htop`. Se ven PID, nombre, tipo de tarea,
   estado, ticks y turnos reales. Las teclas de juego llegan a la ventana
   enfocada. El botón **MONITOR** muestra los estados y turnos mientras se
   actualizan los juegos. El escritorio admite tres ventanas, así que cierra
   o alterna la demo con TERM para abrir el monitor.
3. Pulsa **↑** para recuperar un comando, edítalo y ejecútalo. **↓** vuelve al
   comando más nuevo y luego al borrador. `history` lista hasta 16 entradas
   compartidas por TERM y la shell. **RePág/AvPág**, **Mayús+↑/↓** y la rueda
   permiten desplazarte por la salida. **Inicio** lleva al primer bloque y
   **Fin** vuelve al prompt. Mientras lees la salida, las flechas avanzan línea
   por línea. En TERM también puedes arrastrar la barra a la derecha.
4. Cierra los juegos. Abre **Bloc de notas** o crea una nota desde **Archivos**. Escribe
   texto. **Ctrl+S** guarda el archivo. Desde TERM o desde la shell, consúltalo
   con `cat FILE.TXT` o `cat nombre.txt`, según el archivo editado.
5. Abre **AJUSTE**, cambia la hora a 12 h y activa el fondo de alto contraste.
   **Dispositivos** muestra el hardware emulado reconocido. `reloj` consulta
   la hora del RTC de QEMU, inicializado con la hora local del anfitrión.
   `ticks` cuenta interrupciones de temporizador desde el arranque.
6. Elige **Apagar → Guardar y continuar**, vuelve a ejecutar `make run` y abre
   el mismo archivo desde **Archivos**. Comprueba el ajuste y el historial.
   Para reiniciar la misma máquina usa **Reiniciar → Guardar y continuar**.
   Desde la shell y TERM están `shutdown save|discard|cancel` y
   `reboot save|discard|cancel`. La opción `discard` omite el guardado en ese
   momento. Las escrituras confirmadas previamente con Ctrl+S permanecen.
7. Para demostrar el intérprete, guarda una nota con `print hola` y ejecuta
   `run script nombre.txt` desde la shell principal.

El disco por defecto es `.minios-data.img`. Ponle un nombre distinto con
`make run RAMFS_IMAGE=demo.img` para experimentar. La ISO se puede reconstruir
sin modificar el disco de datos existente. El apagado usa ACPI de QEMU PC y
el reinicio usa el controlador i8042. Si falla un guardado, `diskinfo` indica
el paso y, cuando ATA respondió, sus registros de estado y error. La opción
**Cancelar** vuelve a la sesión. El disco conserva dos copias con checksum.
Si las copias con datos están dañadas, el invitado protege el disco y reporta
el daño.

Los programas de consola usan Round Robin preventivo al ejecutar su grupo.
Cada juego tiene PCB, una pila y un hilo del kernel, y cede al terminar su
turno breve. Un turno puede durar menos de un tick del PIT, por eso un juego
activo puede mostrar cero ticks y un contador de turnos creciente. `htop`
muestra una instantánea. El monitor del escritorio se actualiza mientras está
abierto. El espacio de direcciones es compartido en anillo 0.

## Descargar una nota desde QEMU

El servidor TFTP de QEMU sirve solamente la carpeta que indiques. Prepara una
carpeta dedicada y reutiliza el mismo disco al reiniciar:

```sh
mkdir -p build/tftp
printf 'Hola desde el servidor TFTP local\n' > build/tftp/demo.txt
make run-tftp TFTP_DIR="$PWD/build/tftp"
```

Dentro del miniOS, vuelve al explorador después de `descargar demo.txt`:

```text
descargar demo.txt
cat demo.txt
devices
```

El invitado usa NE2000 PCI, ARP, IPv4 y UDP con 10.0.2.15 y el servidor TFTP
local 10.0.2.2. La configuración restringida de QEMU se emplea solo para
servir notas de demostración. Se escribe en la raíz del RAMFS y se confirma la
persistencia antes de mostrar éxito. V1 admite 256 bytes por nota y 16 entradas. Una imagen nueva V2 admite
480 bytes y 24 entradas. Un nombre existente, transferencia
incompleta o volumen lleno termina con un error. La aplicación admite un bloque
TFTP completo para este tamaño.

## DNS y HTTP

Arranca con `make run` y abre TERM. Usa `netinfo` para ver
IP, puerta de enlace y DNS. `resolve example.com` consulta un registro A.
La descarga `httpget detectportal.firefox.com 80 /success.txt nota.txt` guarda una
nota de prueba mediante HTTP. `cat nota.txt` muestra su contenido y FILES permite
abrirla en el Bloc de notas. `make test-net` usa servidores de prueba en la máquina
anfitriona. `make test-internet` requiere salida a Internet y usa el servicio de
prueba de conectividad de Mozilla.

El cliente admite una descarga por vez con IPv4, TCP, estado HTTP 200 y
Content-Length. El límite por archivo es el del volumen de datos. Los casos de
HTTP y TFTP se prueban de forma independiente. HTTPS requeriría un cliente TLS
y una fuente de certificados raíz, más verificación del nombre y del reloj.

## Jugar Freedoom

Desde Ubuntu/WSL, ejecuta `make run`. La primera ejecución descarga
la versión fijada del motor PureDOOM y Freedoom Phase 2, verifica sus SHA-256
y deja los archivos en `build/externos`. GRUB monta el WAD como un módulo
de solo lectura del miniOS. El código de la integración está en
`platform/doom` y las licencias se incluyen en la ISO de entrega. La distribución de la ISO debe acompañarse del
código fuente correspondiente de la integración y del motor GPLv2. El WAD
es de Freedoom y se incluye con sus avisos de redistribución.

Abre el icono **DOOM** o ejecuta `doom` desde **Consola**. **Flechas** para moverte y girar, **Ctrl** para disparar,
**Espacio** para usar, **Esc** para el menú y **F10** para volver a miniOS.
Abrirlo de nuevo después de F10 reanuda la partida. Si sales desde el menú
del motor, reinicia miniOS para comenzar otra. El juego usa el teclado y
la pantalla de forma exclusiva, sin audio ni guardado de partidas.

`make test-doom` comprueba un nivel, el movimiento de cámara por teclado y
el retorno al escritorio y a la shell. La partida usa los mapas de
[Freedoom Phase 2](https://github.com/freedoom/freedoom/releases/tag/v0.13.0)
y el motor [PureDOOM](https://github.com/Daivuk/PureDOOM/tree/355cfbd16fac119718879239336ee2ea408886bd).

## Pruebas y próximos pasos

```sh
make test-gui test-session test-storage test-tftp
make test-contexto test-scheduler test-bloqueo test-sincronizacion test-deadlocks test-procesos
```

- **USB.** `devices` y **Ajuste → Dispositivos** indican si falta el controlador
  PCI. Si QEMU ofrece UHCI, miniOS consulta si hay algo conectado en sus puertos.
  En xHCI identifica el controlador PCI y muestra que el sondeo no está disponible.
  Quedan pendientes la enumeración USB, el transporte Mass Storage y el montaje
  del sistema de archivos. La prueba usa un ratón USB emulado para verificar
  la detección y un disco ATA temporal para los archivos.
  [Controladores USB de QEMU](https://www.qemu.org/docs/master/system/devices/usb.html).
- **HTTPS.** [BearSSL](https://www.bearssl.org/x509.html) es una opción para
  evaluar. Primero habría que exponer TCP como un flujo bidireccional para la
  negociación TLS, proporcionar entropía y usar fecha y hora del RTC. Después
  habría que incluir anclas de confianza y probar la cadena, el nombre y la
  vigencia del certificado tanto en casos válidos como inválidos.
- **Aplicaciones.** Hay IPC con buzones en los programas de consola. El paso
  siguiente para binarios externos es ELF, anillo 3 y llamadas al sistema. FAT32,
  CHIP-8 y sonido siguen en el plan de ampliación. Freedoom usa una vista
  exclusiva. El guardado de partidas requeriría un backend escribible para
  los archivos que crea PureDOOM y espacio superior al de una nota RAMFS.

Fuentes técnicas: [Opciones de QEMU](https://www.qemu.org/docs/master/system/invocation.html),
[emulación NE2000 de QEMU](https://github.com/qemu/qemu/blob/master/hw/net/ne2000.c)
y [RFC 1350 de TFTP](https://www.rfc-editor.org/rfc/rfc1350.html).


## Guion para el ingeniero

| Requisito | Cómo mostrarlo |
| --- | --- |
| Kernel y arranque | Arranca la ISO en QEMU. En Consola, ejecuta `info` y explica GRUB/Multiboot2. |
| Shell | Abre TERM, ejecuta `help red` y recorre las líneas con RePág y AvPág. |
| Procesos y PCB | Abre Archivos y un juego. En TERM, usa `ps` o `htop` para ver sus PID. |
| Planificación | En Consola, ejecuta `schedtest` para mostrar Round Robin y el reparto de turnos. |
| Hilos y sincronización | Compara los contadores de `racetest` sin protección y con semáforo. |
| Memoria y paginación | Ejecuta `framesinfo`, `pagingtest` y consulta `help sistema` para ver los diagnósticos disponibles. |
| E/S | Muestra el teclado, el ratón, el reloj y el diagnóstico con `devices`. |
| Archivos virtuales | Escribe una nota, guarda con Ctrl+S y comprueba que reaparezca tras reiniciar. |
| Deadlocks | Compara `deadlocktest` con `deadlocktest safe` y explica el ciclo de espera. |

Abre dos páginas enlazadas en el **Navegador** para explicar DNS, TCP y HTTP.
Mientras se carga la página lenta, escribe en TERM. Para el video de la defensa,
muestra la página abierta, su URL recuperada con Ctrl+L y la nota guardada.
Lee [la prueba del navegador](NAVEGADOR.md) para arrancar el servidor HTTP local.

**Modelo de ejecución.** Archivos, Navegador, Bloc de notas, Brick, Snake y Flap
tienen un PID y un hilo de kernel con pila propia. Sus turnos son breves y los
activa el escritorio. Usan memoria compartida con el kernel. TERM, Configuración
y el propio Monitor son componentes del escritorio. Freedoom toma teclado y
pantalla en modo exclusivo hasta F10.

**Pruebas.** Ejecuta `make test-entrega` para las pruebas locales de la ISO,
`make test-web-internet` para el invitado con acceso HTTP externo y
`make test-unificada` para arranque, atajos, fecha, temas, procesos y USB.
