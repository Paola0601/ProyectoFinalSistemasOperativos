# Cobertura educativa y limites de la version 1

Referencia: enunciado del miniOS y silabo 2026-B aportados por el equipo.
El silabo describe el curso completo; no convierte automaticamente todos sus
temas en requisitos adicionales del proyecto. No se presentan simulaciones
como mecanismos implementados.

| Tema | Evidencia de implementacion | Limite |
|---|---|---|
| Estructura de SO | Kernel monolitico organizado por modulos, GRUB/Multiboot2 | No distribucion Linux |
| Procesos y threads | PCB administrado, PID, estado, recursos y TCB propios; apps/run/spawn/ps | Memoria compartida, anillo 0; no procesos pesados aislados |
| Planificacion e IPC | Round Robin preventivo, ticks y estadisticas; buzones FIFO con bloquear/despertar | Un CPU; ELF32 de demostración integrado y síncrono; sin fork |
| Concurrencia | Programa threads y contextos conservados | No SMP |
| Sincronizacion | Semaforos/mutexes y contador sin/con proteccion | No protege globalmente todo RAMFS para cualquier uso concurrente |
| Bloqueos mutuos | Registro de propietarios/esperas, detector de ciclos y demo/control | Detector de mutexes, no de todos los recursos posibles |
| Entrada/salida | VGA, framebuffer RGB, PS/2 por IRQ, COM1 de salida, PIC/PIT y disco ATA | Sin recepción serie ni controladores de almacenamiento USB |
| Memoria principal | Bitmaps de frames, reservas, paginas de datos y pilas dinamicas | Sin heap general de aplicaciones |
| Memoria virtual | Tablas x86, PG activo, mapeo/consulta/desmapeo y prueba MMU | Directorio separado para la demo ELF32; los hilos internos comparten el mapa del kernel |
| Archivos | RAMFS con directorios y persistencia ATA; scripts ejecutados desde copia | 16 × 256 bytes en V1 o 24 × 480 bytes en V2, formato propio |
| Planificacion de discos/RAID | No implementado | Tema del silabo, no exigido expresamente en los nueve puntos |
| Reemplazo de paginas/segmentacion | No implementado como politica dinamica | No afirmar que paginacion equivale a reemplazo o segmentacion |

## Demostracion sugerida

1. Arranque y help/info.
2. Crear archivo con script y ejecutarlo con run script; observar PID y exit.
3. Preparar dos programas con spawn, consultar Ready con ps y ejecutar top.
4. Crear receiver/sender y mostrar mensajes entre PID distintos.
5. run threads y racetest/protected para explicar PCB frente a TCB y exclusion.
6. framesinfo/pagingtest: reservar/liberar y traduccion real sin fugas.
7. deadlocktest y deadlocktest safe: comparar ciclo y orden de adquisicion.
8. Explicar lo que el modelo no ofrece y las decisiones de alcance.

## Interfaz grafica posterior

Construirla sobre consultas reales de procesos, scheduler, mensajes y memoria.
Propuesta: consola, tabla de procesos, linea de tiempo de CPU, mapa de memoria,
archivos y vista de esperas. Un modo didactico puede explicar eventos reales.
Una simulacion adicional de RAID o reemplazo debe rotularse como simulacion.
Primero estabilizar y revisar esta version; no sustituir el kernel por dibujos.
