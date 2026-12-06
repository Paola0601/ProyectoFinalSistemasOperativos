# Navegador de miniOS

## Arranque en Ubuntu/WSL

En una terminal de Ubuntu, prepara un servidor de prueba en el anfitrión:

```sh
cd ~/proyectos/miniOS
python3 tests/qemu_web.py --serve
```

En otra terminal de Ubuntu:

```sh
cd ~/proyectos/miniOS
make run
```

Desde el escritorio abre **NAVEGADOR**, pulsa **Demo FIPS** y presiona
**Enter** para abrir `http://10.0.2.2:8080/fips/index.html`. La guía tiene
portada, lista de escuelas y fuentes enlazadas. Para la prueba de scroll y
del enlace con ruta relativa y consulta, escribe
`http://10.0.2.2:8080/a/inicio.html` en la barra. En la red de usuario de QEMU,
`10.0.2.2` sirve de puerta de enlace y da acceso al servidor de pruebas del
anfitrión. Para una prueba externa abre
`http://detectportal.firefox.com/success.txt` y comprueba que dice `success`.

## Controles y demo

1. Pulsa **Ctrl+L**, escribe la dirección y presiona **Enter**. La ventana
   muestra cuándo está resolviendo DNS, encontrando la ruta IPv4, conectando
   por TCP y recibiendo HTTP. Con una IPv4 literal se omite la consulta DNS.
2. Haz clic en **Abrir segunda pagina**. También puedes elegir un enlace con
   **Tab** y abrirlo con **Enter**. La prueba usa una ruta relativa que incluye
   `..` y una consulta.
3. Usa la **rueda**, la **barra**, **RePág/AvPág** o **Inicio/Fin**. Desde la
   segunda página, comprueba el texto **Fin de la pagina**.
4. Usa **Atrás**, **Adelante** y **Recargar**. **F5** recarga la página activa.
   El botón **Historial** muestra las ocho últimas direcciones de la sesión.
   **Ctrl+L** selecciona la dirección de la página visible para copiarla o editarla.
   Un intento fallido conserva la última página y su dirección.
5. En una página corta, pulsa **Guardar** o **Ctrl+S** y escribe un nombre
   terminado en `.txt`. Abre después la nota en **Archivos**. La visita a una
   página consume memoria. Guardar confirma la escritura en el disco virtual.
6. Con una página esperando respuesta, abre **TERM** desde la barra de tareas
   y ejecuta `echo terminal viva`. El escritorio ejecuta cada etapa de red
   entre actualizaciones y acepta entrada en TERM mientras llega la respuesta.
   **Esc** cancela la edición o la carga activa del navegador.

## Formatos y límites

- La barra admite URLs de hasta 191 caracteres, con dominio o IPv4, puerto
  opcional, ruta y consulta. Se aceptan enlaces absolutos, relativos al
  servidor y relativos al directorio actual. Los fragmentos se omiten en la
  solicitud.
- La página admite hasta 8 KiB y 16 enlaces. El visor presenta texto plano y
  HTML básico con título, encabezados, párrafos, saltos, listas, texto
  preformateado y enlaces. Usa la fuente ASCII del escritorio. Se interpretan
  entidades básicas. El contenido de etiquetas de scripts y estilos se omite.
- El cliente efectúa una petición HTTP por vez. Lee respuestas con
  `Content-Length` y respuestas delimitadas por el cierre de TCP. La interfaz
  informa de un estado HTTP diferente de 200, contenido incompatible,
  transferencia interrumpida o espera agotada. La pantalla anterior sigue
  disponible ante un error.
- Guardar convierte la página en una nota de texto. La nota debe caber en el
  formato del volumen, con 256 bytes en V1 o 480 en V2.

## Evaluación de HTTPS

El TCP de esta versión puede conectar, transmitir una solicitud GET y recibir
su respuesta. Para TLS hace falta una API de flujo bidireccional que permita
enviar y recibir varios registros durante la negociación y después de ella.
Actualmente una URL `https://` muestra qué requisito falta.

[BearSSL](https://www.bearssl.org/api1.html) es un candidato para el entorno
freestanding porque deja la reserva de memoria y la entrada/salida al
llamador. Para llevarlo a miniOS hacen falta un transporte de flujo, una
fuente de entropía, fecha y hora de validación y anclas de confianza. La
prueba en QEMU tendría que aceptar un certificado válido y rechazar nombres
incorrectos, certificados vencidos y cadenas de confianza inválidas.
[Certificados en BearSSL](https://www.bearssl.org/x509.html).

YouTube requiere además el entorno de HTML y JavaScript de un navegador moderno,
reproducción de audio y video y soporte de sus formatos. La demo de miniOS usa
texto y HTML básico. [Requisitos de YouTube](https://developers.google.com/youtube/iframe_api_reference).

## Validación

```sh
make test-web
make test-web-internet
make test-entrega
```

`make test-web` arranca el invitado con un disco descartable y un servidor de
prueba del anfitrión. Comprueba el texto pintado en el framebuffer, los
enlaces, los controles de historial, el desplazamiento, la respuesta de TERM
durante una carga lenta, los errores, el modo sin adaptador y una nota que
reaparece tras reiniciar QEMU. `make test-web-internet` repite la navegación
contra el servidor HTTP externo y verifica que la página muestre `success`.
La prueba externa se ejecuta aparte de la batería local.
