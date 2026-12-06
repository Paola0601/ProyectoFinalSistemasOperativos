# Lectura de archivos USB

## Demostración en Ubuntu o WSL

```sh
cd ~/proyectos/miniOS
make run
```

El comando usa la ISO normal y conecta a QEMU una imagen FAT32
como almacenamiento USB de solo lectura. El archivo de demostración se genera
la primera vez. El disco ATA de notas sigue siendo independiente.

Abre **TERM** y ejecuta estos comandos.

```text
devices
usbcat PRUEBA.TXT
devices
```

Al seleccionar **Archivos → USB**, pulsa un TXT para abrir su vista de solo
lectura. Usa RePág/AvPág para desplazarte en un texto largo. **Copiar RAMFS**
crea una nota con el mismo nombre en la raíz de RAMFS. Si el nombre ya existe
o si el archivo supera el límite del volumen, informa del error. Puedes volver
a la vista principal de Archivos y abrir la copia. Ejecuta `syncfs` si quieres
guardar esa copia en el disco virtual de notas.

Tras la lectura, **Configuración → Dispositivos** muestra **FAT32 legible**.
También distingue un puerto vacío, un USB conectado y la ausencia de
controlador. Si vuelves a conectar la unidad, pulsa **Actualizar** en Archivos.

Usa `make run-usb` si necesitas demostrar la lectura de la imagen FAT12 de 1,44 MiB. El comando `make run-usb-fat32` sigue disponible como alias del arranque normal.

## Alcance implementado

La pila usa UHCI PCI y un dispositivo de almacenamiento USB Full Speed con
Bulk-Only Transport, SCSI transparente y LUN 0. Solo se envían comandos de
control, diagnóstico y lectura. Los archivos tienen hasta 4 KiB, nombres
cortos 8.3 y contenido ASCII. El lector acepta un volumen FAT12 sin tabla de
particiones, sectores de 512 bytes y archivos TXT en el directorio raíz.
Soporta archivos fragmentados. FAT32 admite volúmenes sin partición y particiones
primarias MBR de tipo 0B o 0C, con hasta 2048 entradas exploradas en la raíz.
FAT16, GPT, exFAT, NTFS, nombres largos,
subdirectorios USB y concentradores quedan fuera de esta versión.

## Prueba reproducible

```sh
make test-usb
make test-entrega
```

La prueba usa una imagen USB de solo lectura y un disco ATA desechable.
Compara los bytes que imprime el invitado, prueba la lectura fragmentada,
un archivo ausente, una cadena de clústeres inválida, el límite de tamaño,
un volumen sin formato y la desconexión durante una lectura. Comprueba que
TERM responde tras un error y que la nota copiada reaparece al reiniciar.
También compara la huella de la imagen USB antes y después.

La lectura de PRUEBA.TXT mostró este contenido en QEMU.

```text
Lectura USB en miniOS
Segunda linea desde FAT32
```

Para montar una imagen FAT12 propia de solo lectura, indica su ruta con
`make run-usb USB_IMAGE=/ruta/a/prueba.img`. El asistente de QEMU admite
también dispositivos físicos mediante el soporte USB del anfitrión. En WSL 2,
ese paso requiere que Windows comparta el dispositivo con WSL.
[Guía de USB en WSL](https://learn.microsoft.com/es-es/windows/wsl/connect-usb) ·
[Emulación y USB del anfitrión en QEMU](https://www.qemu.org/docs/master/system/devices/usb.html)

## Comprobación con una memoria física

En el equipo de prueba, Windows detectó una memoria HP de 31 GB con FAT32
y Ubuntu estaba en WSL 2. QEMU ofrecía el dispositivo usb-host. Windows carecía
del programa y del servicio usbipd-win y la memoria no estaba enumerada en WSL.
La prueba física se detuvo entre Windows y WSL. La unidad permaneció intacta.
La lectura FAT32 se verificó en una imagen MBR emulada. Para probar esta
memoria física todavía hace falta pasarla de Windows a WSL y QEMU.
