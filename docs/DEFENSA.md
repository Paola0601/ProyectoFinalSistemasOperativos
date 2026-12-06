# Guion técnico para la defensa

| Tema de las diapositivas | Qué se puede mostrar en miniOS |
| --- | --- |
| 1 y 2. Visión general y estructura | Arrancar la ISO con GRUB. Usar info y userdemo para explicar kernel y privilegios. |
| 3. PCB y procesos | Preparar un contador con spawn counter 5, consultar ps y ejecutar start. Maximizar Monitor para ver PID, PPID, hilos y turnos. |
| 4. Planificación e IPC | Mostrar schedtest. El temporizador permite repartir CPU por turnos. FCFS puede demorar los trabajos cortos que esperan detrás de uno largo. Mostrar ipc send con un receptor. |
| 6 y 7. Hilos y sincronización | Comparar racetest con racetest protected. Los hilos comparten el contador. El semáforo protege la operación de actualización. |
| 8. Bloqueos mutuos | Comparar deadlocktest y deadlocktest safe. El detector identifica un ciclo de espera. La variante segura usa un orden de adquisición. |
| 9. Almacenamiento y E/S | Consultar devices. Crear una nota, copiarla con cp y usar syncfs. Con make run-usb se puede leer un TXT desde FAT12. |
| 10. Discos y RAID | Explicar el camino entre RAMFS y el disco ATA virtual. RAID y políticas de planificación de disco quedan como temas de comparación. |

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

En Configuración, **Memoria** muestra los frames disponibles y asignados
por el gestor y el estado de la paginación. **Deadlocks** ejecuta el
experimento real desde el panel y conserva el último resultado. En el
caso circular se muestran el hilo que espera, el propietario y el recurso.
