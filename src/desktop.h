#ifndef MINIOS_DESKTOP_H
#define MINIOS_DESKTOP_H
int desktop_store_editors(void);
int desktop_editor_in_tree(const char* path);
int desktop_move_file(const char* source, const char* destination);
void desktop_command(const char *args);
int desktop_game_name(const char *name);
void desktop_start_game(const char *name);
#endif
