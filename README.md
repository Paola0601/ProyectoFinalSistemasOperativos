# miniOS educativo

Sistema operativo universitario para x86 de 32 bits. Usa C, C++ y Assembly.
Desde la misma ISO puedes usar el escritorio, la consola, RAMFS, el navegador HTTP,
Pinky, el monitor de procesos y los juegos, incluido Freedoom.

## Instalar y arrancar

Usa Ubuntu en un equipo x86-64, o Ubuntu en Windows con WSL 2 y WSLg
para abrir la ventana de QEMU. Si aún necesitas Ubuntu en Windows,
ejecuta `wsl --install -d Ubuntu` en PowerShell como administrador.
[Instalación de WSL](https://learn.microsoft.com/windows/wsl/install/) ·
[Aplicaciones gráficas en WSL](https://learn.microsoft.com/windows/wsl/tutorials/gui-apps)

### 1. Preparar Ubuntu y obtener el código

En la terminal de **Ubuntu**, instala GNU Make (4.3 o posterior) y la
herramienta con la que abrirás el código.

**Desde el ZIP de entrega.** Guarda `miniOS-entrega-final.zip` en Descargas
y sustituye la ruta del ZIP en el ejemplo por la que corresponda en tu equipo.
En WSL, la carpeta Descargas de Windows suele estar en
`/mnt/c/Users/TU_USUARIO/Downloads`. Extrae el proyecto dentro de Ubuntu.
Usa una carpeta de destino nueva si ya tienes una copia de miniOS.

```bash
sudo apt update
sudo apt install make unzip
mkdir -p ~/proyectos
unzip /ruta/al/miniOS-entrega-final.zip -d ~/proyectos
cd ~/proyectos/miniOS
```

**Desde GitHub.** Si prefieres clonar el repositorio, hazlo en una carpeta
nueva. La etiqueta [entrega-final](https://github.com/Paola0601/ProyectoFinalSistemasOperativos/tree/entrega-final)
fija la entrega y apunta a un commit de `main`.

```bash
sudo apt update
sudo apt install make git
mkdir -p ~/proyectos
cd ~/proyectos
git clone --branch main https://github.com/Paola0601/ProyectoFinalSistemasOperativos.git miniOS
cd miniOS
```

Si ya tienes la copia de Git en `~/proyectos/miniOS`, actualízala con
`git switch main` y `git pull --ff-only origin main` desde esa carpeta.
Para reconstruir exactamente la entrega publicada en una copia de Git,
usa `git switch --detach entrega-final`.

### 2. Instalar las dependencias del proyecto

Desde la carpeta que contiene el `Makefile`, ejecuta:

```bash
make install
```

Este paso usa `sudo` para instalar con APT GCC/G++, Binutils, GRUB,
xorriso, QEMU con interfaz gráfica, Python y las utilidades de descarga.
La primera compilación necesita Internet para obtener y verificar PureDOOM
y Freedoom. Los siguientes arranques reutilizan `build/externos`.

### 3. Compilar y abrir miniOS

En la misma terminal de Ubuntu, ejecuta:

```bash
make run
```

`make run` compila el kernel, construye `build/miniOS.iso` y abre el
escritorio en QEMU con juegos, red y una memoria FAT32 emulada de solo lectura.
Si solo quieres generar la ISO, usa `make iso`. Si quieres validar la
entrega con QEMU y discos de prueba, ejecuta `make test-entrega`.

El disco ATA `.minios-data.img` guarda las notas y ajustes entre sesiones.
Para ensayar con un disco separado, usa el mismo objetivo con una ruta nueva.

```bash
demo_dir=$(mktemp -d)
make run RAMFS_IMAGE="$demo_dir/defensa.img"
```

### 4. Qué deberías ver

![Escritorio de miniOS en QEMU con TERM, Archivos y la nota Comandos](docs/capturas/escritorio-entrega.png)

- Abre **TERM** para escribir `help` y ver las órdenes de miniOS. Abre
  **CONSOLA** o pulsa **Esc** para entrar al shell de texto. Desde allí,
  `desktop` te devuelve al escritorio.
- Abre **Archivos** para buscar las notas y **DOOM** para jugar Freedoom.
  Con **F10** vuelves del juego al escritorio.
- Pulsa **Ctrl+Alt+F** para alternar entre ventana y pantalla completa de
  QEMU. Si necesitas recuperar la consola VGA de texto, usa el menú de GRUB.

| Pinky y la espera por entrada | Ciclo entre dos mutexes |
| --- | --- |
| ![Pinky bloqueado esperando un número en TERM y visible en htop live](docs/capturas/pinky-dos-terminales.png) | ![Panel de deadlocks que muestra los propietarios de R1 y R2 y los hilos en espera](docs/capturas/deadlocks-ciclo.png) |

## Pruebas que puedes copiar

Escribe estas órdenes **dentro de miniOS**, una por línea. Los bloques de
GitHub se pueden copiar al anfitrión. Para llevarlos al invitado, escríbelos
en TERM. La nota **Comandos** del escritorio también aparece en **Archivos**
como **COMANDOS.TXT**. Selecciona una sola línea en el Bloc de notas con
Mayús y las flechas, cópiala con Ctrl+C y pégala en TERM con Ctrl+Mayús+V.
En el campo de URL del navegador se usa Ctrl+V. Desde TERM puedes copiar
con Ctrl+Mayús+C. El portapapeles es interno de miniOS.

### Archivos y USB

```text
help
mkdir defensa
cd defensa
pwd
touch nota.txt
write nota.txt Evidencia de miniOS
cp nota.txt copia.txt
cat copia.txt
cd /
syncfs
devices
usbcat PRUEBA.TXT
dmesg
```

`cat` muestra «Evidencia de miniOS». `usbcat` muestra «Segunda linea desde FAT32»
y `dmesg` registra el montaje. Puedes abrir el TXT desde **Archivos → USB**
y copiarlo a RAMFS. Tras guardar y reiniciar, `cat defensa/copia.txt` verifica
la persistencia. En **Archivos**, selecciona una entrada, pulsa **Eliminar**
y confirma. La opción permite eliminar archivos y carpetas vacías.
[Detalle del lector USB](docs/USB.md)

### Procesos y Pinky

En **TERM**, crea y ejecuta un programa que pide dos números:

```text
touch comparar.pky
write comparar.pky leer a; leer b; comparar a b
run pinky comparar.pky
```

En **TERM 2**, ejecuta `htop live` y mira el PID en estado `Blocked`.
Vuelve a TERM, escribe `8` y luego `5`. El programa imprime «Mayor 8» y el
mismo PID pasa a `Exited`. Consulta también `ps`. Para demostrar la terminación
explícita, abre otra instancia de Pinky o inicia `start snake`. Consulta el PID
que asignó el invitado con `htop live`, sal del monitor con `q`, escribe
`kill PID` con ese número y vuelve al monitor. El PID queda como `Killed`
mientras figure en la tabla. Si corresponde a SNAKE, se cierra su ventana.
En TERM, `wait PID` consulta el código de salida cuando el proceso ya terminó.

En **CONSOLA**, usa estas pruebas del kernel:

```text
info
schedtest
racetest
racetest protected
framesinfo
frametest
paginginfo
pagingtest
deadlocktest
deadlocktest safe
desktop
```

`schedtest` muestra `ABCABCABC`. El contador del experimento da 10 sin
protección y 20 con semáforo. En **Configuración → Deadlocks** puedes recorrer
el ciclo y su limpieza paso a paso. [Guion de los nueve requisitos](docs/DEFENSA.md)

### Internet y navegador

La red de usuario de QEMU está activa al arrancar con `make run`. Para la
prueba externa, Ubuntu o WSL debe poder consultar DNS y conectarse por HTTP.
En **TERM**, ejecuta:

```text
netinfo
resolve detectportal.firefox.com
httpget detectportal.firefox.com 80 /success.txt red.txt
cat red.txt
devices
```

Después de la primera operación de red, `devices` muestra NE2000 activo.

En **NAVEGADOR**, prueba `http://detectportal.firefox.com/success.txt`. El texto
esperado contiene `success` y depende de la disponibilidad del servidor. El
navegador admite HTTP con texto y HTML básico. HTTPS y YouTube quedan fuera
del alcance de esta versión.

### Navegar por la guía FIPS UNSA

La guía es una demostración educativa servida desde Ubuntu y resumida a partir
de la información de la UNSA. [Presentación de la FIPS](https://fips.unsa.edu.pe/presentacion/) ·
[Escuelas profesionales](https://fips.unsa.edu.pe/fips-unsa-facultad-de-ingenieria-de-produccion-y-servicios/)

1. Deja miniOS abierto con `make run`. En otra terminal de **Ubuntu/WSL**,
   entra en el repositorio y ejecuta:

   ```bash
   cd ~/proyectos/miniOS
   python3 tests/qemu_web.py --serve
   ```

2. En el escritorio de miniOS, abre **NAVEGADOR**, pulsa **Demo FIPS** y luego
   **Enter**. El botón prepara la dirección
   `http://10.0.2.2:8080/fips/index.html`.
3. Haz clic en **Ver escuelas profesionales**. Usa **Atrás** para volver a la
   portada y abre **Fuentes oficiales**. Puedes seleccionar enlaces con
   **Tab** y abrirlos con **Enter**. Deja el servidor de Ubuntu en ejecución.

| Portada de la guía en miniOS | Escuelas profesionales en miniOS |
| --- | --- |
| ![Portada FIPS abierta en el navegador de miniOS](docs/capturas/navegador-fips-portada.png) | ![Página de escuelas FIPS abierta desde un enlace](docs/capturas/navegador-fips-escuelas.png) |

Si tenías abierto el servidor de la demo anterior, ciérralo con **Ctrl+C**
en su terminal de Ubuntu y vuelve a ejecutar el comando. Las capturas de las
pruebas automatizadas usan un puerto temporal.

`10.0.2.2` da acceso al anfitrión desde la red de usuario de QEMU. La guía FIPS
permite demostrar HTML y navegación entre páginas. La dirección externa de
la sección anterior sirve para demostrar DNS y acceso a Internet.
[Guía del navegador](docs/NAVEGADOR.md) ·
[Red de usuario de QEMU](https://www.qemu.org/docs/master/system/devices/net.html)

## Arquitectura

```mermaid
flowchart TD
    A["QEMU BIOS y GRUB"] --> B["Multiboot2 → entrada Assembly → kmain"]
    B --> C["Kernel x86"]
    C --> D["Frames físicos y tablas de páginas"]
    C --> E["PIT e interrupciones → Round Robin"]
    E --> F["PCB, TCB, IPC, semáforos y mutexes"]
    F --> X["Detector de ciclos"]
    C --> G["Shell y escritorio"]
    G --> H["TERM, Monitor, Pinky y juegos"]
    G --> I["RAMFS → disco ATA virtual"]
    G --> J["Lector TXT → FAT12/FAT32 → UHCI"]
    G --> K["Navegador → DNS, TCP y HTTP → NE2000"]
    C --> L["PS/2, ratón y framebuffer"]
```

## Versiones para el informe

La entrega final está en la rama `main`. Ejecuta `git rev-parse HEAD` una vez
actualizada la copia para registrar el commit de la demostración. Las
etiquetas de la tabla identifican hitos anteriores.

| Etiqueta | Qué identifica |
| --- | --- |
| [entrega-final](https://github.com/Paola0601/ProyectoFinalSistemasOperativos/tree/entrega-final) | Código fuente y guía de instalación de la entrega final. |
| [v1.0.0-consola](https://github.com/Paola0601/ProyectoFinalSistemasOperativos/tree/v1.0.0-consola) | Último hito antes del escritorio. Incluye el shell, el editor de consola y los procesos con IPC. |
| [v1.1.0-unificada](https://github.com/Paola0601/ProyectoFinalSistemasOperativos/tree/v1.1.0-unificada) | Escritorio, shell, navegador y Freedoom en una sola ISO. |
| [v1.2.0](https://github.com/Paola0601/ProyectoFinalSistemasOperativos/tree/v1.2.0) | Hito con FAT32 en el arranque normal, Pinky interactivo y traza de deadlocks. |

## Validación y documentación

```bash
make test-entrega
```

La batería usa QEMU y discos de prueba. Puedes probar la conectividad externa
por separado con `make test-web-internet` si el servidor de prueba está
disponible. Consulta el [manual](docs/MANUAL-V1.md), el
[guion de defensa](docs/DEFENSA.md) y la [validación](docs/VALIDACION-V1.md).

## Probar el cambio de contexto cooperativo

En Ubuntu/WSL, con Python 3 y las herramientas anteriores, ejecutar `make test-contexto`.
El objetivo genera una ISO de prueba en `build/contexto/` y verifica en QEMU que la
salida serie contenga `A1`, `B1`, `A2`, `B2`, `PASS contexto` y el prompt de la consola.

Los dos hilos comparten un PCB del kernel y cada TCB tiene su propia pila de 4 KiB.
Cada hilo llama a `tasks::yield()` para devolver el control al kernel. La demo decide
el siguiente hilo y comprueba que los contadores locales conservan su valor. Al
terminar cada hilo se marca como `Finished` y devuelve el control al kernel.

Cuando un hilo cede, `task_context_switch` guarda `EBX`, `ESI`, `EDI` y `EBP` en
su pila y conserva su `ESP` en el TCB. El cambio a la otra pila permite restaurar
sus registros. La instrucción `ret` toma de esa pila la dirección donde debe continuar.
La primera vez, esa dirección lleva a la función que inicia el hilo.

La demo comprueba cada registro con valores distintos por hilo, verifica que cada
contador está dentro de la pila de su TCB y recorre los estados `Ready`, `Running`
y `Finished`. También verifica el rechazo de una inicialización duplicada y de
reanudaciones dentro de un hilo o después de que termine. Las pilas están reservadas
en el kernel y los hilos comparten su espacio de direcciones.

## Planificación Round Robin

La consola normal incluye `schedtest` para ejecutar tres hilos con un quantum
de tres ticks del PIT y `tasks` para consultar sus estados y turnos. Las pilas
se obtienen del gestor de frames y se devuelven al terminar. `framesinfo` permite
comprobar la recuperación de memoria. La orden `make test-scheduler` comprueba
el planificador en QEMU desde Linux. La explicación
del contexto interrumpido, los comandos y las pruebas están en `docs/SCHEDULER.md`.

## Bloqueo y despertar

La consola incluye `blocktest`: dos hilos comprueban el bloqueo, el despertar y
el reposo por ticks conservando el contexto. La salida esperada es
`Secuencia: WSRT` y `PASS blocktest`. Las pilas se devuelven al terminar.
En Linux, `make test-bloqueo` ejecuta las comprobaciones automáticas en QEMU.
La interfaz, los estados y las pruebas están explicados en `docs/BLOQUEO.md`.

## Sincronización de hilos

En la consola de MiniOS, `racetest` reproduce una actualización perdida entre
dos hilos y obtiene 10 de los 20 incrementos esperados. `racetest protected`
repite el experimento con un semáforo de un permiso, obtiene 20 y muestra los
bloqueos observados. En Linux, `make test-sincronizacion` prueba ambos casos
en QEMU. La interfaz y las instrucciones están en `docs/EXPERIMENTOS-SYNC.md`.

## Detección de deadlocks

`make test-deadlocks` verifica en QEMU que el kernel distinga una espera normal
de un ciclo entre hilos que poseen y esperan mutexes. La interfaz para integrar
el ejemplo con la consola está en `docs/DEADLOCKS.md`.

## Caso reproducible de deadlock en consola

deadlocktest reproduce dos hilos bloqueados por mutexes tomados en orden
inverso y muestra el reporte real del detector de Leon. Cancela su grupo para
recuperar propietarios y pilas. deadlocktest safe usa el mismo orden y
comprueba ausencia de ciclo. Ver docs/DEMO-DEADLOCKS.md.

## Version de terminal: programas, procesos e IPC

Consulta apps y prueba run echo hola, run threads 3 y run script archivo.
spawn prepara un proceso; start o top ejecutan el grupo; ps muestra sus PCB.
Los procesos poseen PID, estado, datos, hilos y buzon FIFO de mensajes. Son
procesos administrados del kernel con memoria compartida, no programas Linux
aislados ni ejecutables ELF. La consola vuelve al terminar o esperar mensajes.

Manual: docs/PROCESOS-IPC.md. Cobertura del curso: docs/SILABO-COBERTURA.md.
Validacion: make test-procesos. El estado de version 1 debe confirmarse despues
de la revision del PR y la demostracion del equipo.

## Archivos entre reinicios

Con **make run** se crea un disco local **.minios-data.img** si aún no
existe. Guarda con **Ctrl+S** en el editor o con **syncfs** desde la consola
para recuperar los archivos tras apagar. Prueba automatizada:
**make test-storage**.

## Escritorio en QEMU

Con `make run`, abre **TERM**, **Archivos**, **Bloc de notas**, **NAVEGADOR** o un
juego desde la misma sesión. El botón **+** maximiza una ventana y **F11**
activa su pantalla completa dentro del escritorio. **Ctrl+Alt+F** cambia
la pantalla completa del emulador GTK. `make run-fullscreen` arranca en
ese modo con la misma ISO.

`make test-gui` comprueba las ventanas y guarda capturas reales en
`build/test-results`. Consulta [la guia de demostracion y el diagnostico](docs/ESCRITORIO.md).
