void kernel_main(void)
{
    volatile unsigned short *pantalla =
        (volatile unsigned short *)0xB8000;

    const char *mensaje =
        "Proyecto SO: kernel iniciado correctamente";

    /* Limpiar las 80 columnas por 25 filas. */
    for (unsigned int i = 0; i < 80 * 25; i++) {
        pantalla[i] = 0x0720;
    }

    /* Escribir el mensaje: texto blanco sobre fondo negro. */
    for (unsigned int i = 0; mensaje[i] != '\0'; i++) {
        pantalla[i] =
            (unsigned short)(0x0F00 | (unsigned char)mensaje[i]);
    }
}
