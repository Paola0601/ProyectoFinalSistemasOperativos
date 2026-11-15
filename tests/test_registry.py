"""Prueba el registro real con un arnes freestanding i386 sin hardware."""
import pathlib, subprocess, tempfile
root = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='minios-registry-') as tmp:
    tmp = pathlib.Path(tmp)
    harness = tmp/'registry.c'
    harness.write_text(r"""
#include "shell.h"
static void handler(const char* args) { (void)args; }
static int test(void) {
    struct shell_command good = {"demo", "descripcion", handler};
    struct shell_command bad = good;
    if (shell_command_count() != 0 || shell_command_at(0)) return 1;
    if (shell_register_command(NULL) != SHELL_REGISTER_INVALID) return 2;
    bad.name = "";
    if (shell_register_command(&bad) != SHELL_REGISTER_INVALID) return 3;
    bad.name = "dos palabras";
    if (shell_register_command(&bad) != SHELL_REGISTER_INVALID) return 4;
    bad.name = "tab\t";
    if (shell_register_command(&bad) != SHELL_REGISTER_INVALID) return 5;
    bad = good; bad.handler = NULL;
    if (shell_register_command(&bad) != SHELL_REGISTER_INVALID) return 6;
    bad = good; bad.help = NULL;
    if (shell_register_command(&bad) != SHELL_REGISTER_INVALID) return 7;
    bad = good; bad.name = NULL;
    if (shell_register_command(&bad) != SHELL_REGISTER_INVALID) return 8;
    if (shell_register_command(&good) != SHELL_REGISTER_OK) return 9;
    if (shell_register_command(&good) != SHELL_REGISTER_DUPLICATE) return 10;
    good.handler = NULL;
    if (shell_command_at(0)->handler != handler) return 11;
    static char names[SHELL_MAX_COMMANDS][3];
    for (size_t i = 1; i < SHELL_MAX_COMMANDS; i++) {
        names[i][0] = 'a' + i / 26;
        names[i][1] = 'a' + i % 26;
        struct shell_command next = {names[i], "test", handler};
        if (shell_register_command(&next) != SHELL_REGISTER_OK) return 12;
    }
    struct shell_command overflow = {"extra", "test", handler};
    if (shell_register_command(&overflow) != SHELL_REGISTER_FULL) return 13;
    if (shell_command_count() != SHELL_MAX_COMMANDS) return 14;
    if (shell_command_at(SHELL_MAX_COMMANDS)) return 15;
    return 0;
}
void _start(void) {
    int result = test();
    __asm__ volatile("int $0x80" : : "a"(1), "b"(result) : "memory");
    __builtin_unreachable();
}
""")
    binary=tmp/'registry'
    subprocess.run(['gcc','-m32','-O2','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin','-fno-pie','-no-pie','-fno-stack-protector','-nostdlib','-static','-I'+str(root/'src'),str(harness),str(root/'src/commands.c'),str(root/'src/string.c'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS registro: validacion, copia, duplicados, capacidad e indices')
