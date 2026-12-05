import pathlib, subprocess, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ramfs-test-') as folder:
    folder=pathlib.Path(folder)
    source=folder/'test.c'
    source.write_text(r"""
#include "ramfs.h"
#include "string.h"
#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)
static int test(int wide) {
    char buffer[RAMFS_DATA_MAX + 1]; size_t size=999;
    struct ramfs_info info;
    ramfs_init();
    ramfs_set_wide(wide);
    size_t limit=ramfs_data_limit();
    CHECK(ramfs_stat(0,&info)==RAMFS_NOT_FOUND);
    CHECK(ramfs_create(NULL)==RAMFS_INVALID);
    CHECK(ramfs_create("")==RAMFS_INVALID);
    CHECK(ramfs_create("a/b")==RAMFS_NOT_FOUND);
    CHECK(ramfs_mkdir("a")==RAMFS_OK);
    CHECK(ramfs_create("a/b")==RAMFS_OK);
    CHECK(ramfs_remove("a")==RAMFS_NOT_EMPTY);
    CHECK(ramfs_create("a//b")==RAMFS_INVALID);
    CHECK(ramfs_write("a","x",1)==RAMFS_INVALID);
    CHECK(ramfs_remove("a/b")==RAMFS_OK);
    CHECK(ramfs_remove("a")==RAMFS_OK);
    CHECK(ramfs_create(".")==RAMFS_INVALID);
    CHECK(ramfs_create("..")==RAMFS_INVALID);
    CHECK(ramfs_create("a b")==RAMFS_INVALID);
    char name[RAMFS_NAME_MAX+2]; memset(name,'a',sizeof(name)); name[RAMFS_NAME_MAX+1]=0;
    CHECK(ramfs_create(name)==RAMFS_INVALID);
    name[RAMFS_NAME_MAX]=0;
    CHECK(ramfs_create(name)==RAMFS_OK);
    CHECK(ramfs_remove(name)==RAMFS_OK);
    CHECK(ramfs_create("nota")==RAMFS_OK);
    CHECK(ramfs_create("nota")==RAMFS_EXISTS);
    CHECK(ramfs_read("nota",NULL,0,&size)==RAMFS_OK && size==0);
    CHECK(ramfs_write("falta","x",1)==RAMFS_NOT_FOUND);
    CHECK(ramfs_write("nota",NULL,1)==RAMFS_INVALID);
    CHECK(ramfs_read("nota",buffer,sizeof(buffer),NULL)==RAMFS_INVALID);
    for (size_t i=0;i<limit;i++) buffer[i]=(char)i;
    CHECK(ramfs_write("nota",buffer,limit)==RAMFS_OK);
    char copy[RAMFS_DATA_MAX]; memset(copy,42,sizeof(copy));
    CHECK(ramfs_read("nota",copy,1,&size)==RAMFS_TOO_LARGE);
    CHECK(size==limit && copy[0]==42);
    CHECK(ramfs_write("nota",buffer,limit+1)==RAMFS_TOO_LARGE);
    CHECK(ramfs_read("nota",copy,sizeof(copy),&size)==RAMFS_OK);
    CHECK(size==limit && memcmp(copy,buffer,size)==0);
    CHECK(ramfs_write("nota","ok",2)==RAMFS_OK);
    CHECK(ramfs_read("nota",copy,sizeof(copy),&size)==RAMFS_OK && size==2);
    CHECK(memcmp(copy,"ok",2)==0);
    CHECK(ramfs_write("nota",NULL,0)==RAMFS_OK);
    CHECK(ramfs_read("nota",NULL,0,&size)==RAMFS_OK && size==0);
    for (int i=0;i<(int)ramfs_entries_limit()-1;i++) {
        char n[2]={(char)('a'+i),0}; CHECK(ramfs_create(n)==RAMFS_OK);
    }
    CHECK(ramfs_create("extra")==RAMFS_FULL);
    CHECK(ramfs_remove("nota")==RAMFS_OK);
    CHECK(ramfs_remove("nota")==RAMFS_NOT_FOUND);
    CHECK(ramfs_create("extra")==RAMFS_OK);
    CHECK(ramfs_read("extra",NULL,0,&size)==RAMFS_OK && size==0);
    CHECK(ramfs_stat(RAMFS_MAX_FILES,&info)==RAMFS_INVALID);
    CHECK(ramfs_stat(0,NULL)==RAMFS_INVALID);
    CHECK(ramfs_append("falta","x",1)==RAMFS_NOT_FOUND);
    CHECK(ramfs_append(NULL,"x",1)==RAMFS_INVALID);
    CHECK(ramfs_append("extra",NULL,1)==RAMFS_INVALID);
    CHECK(ramfs_append("extra",NULL,0)==RAMFS_OK);
    CHECK(ramfs_append("extra","hola",4)==RAMFS_OK);
    CHECK(ramfs_append("extra"," mundo",6)==RAMFS_OK);
    CHECK(ramfs_read("extra",copy,sizeof(copy),&size)==RAMFS_OK && size==10);
    CHECK(memcmp(copy,"hola mundo",10)==0);
    CHECK(ramfs_append("extra",buffer,0xffffffffu)==RAMFS_TOO_LARGE);
    CHECK(ramfs_append("extra",buffer,limit-10)==RAMFS_OK);
    CHECK(ramfs_append("extra","x",1)==RAMFS_TOO_LARGE);
    CHECK(ramfs_append("extra",NULL,0)==RAMFS_OK);
    CHECK(ramfs_read("extra",copy,sizeof(copy),&size)==RAMFS_OK && size==limit);
    CHECK(memcmp(copy,"hola mundo",10)==0);
    CHECK(memcmp(copy+10,buffer,limit-10)==0);
    ramfs_init();
    for (size_t i=0;i<ramfs_entries_limit();i++) CHECK(ramfs_stat(i,&info)==RAMFS_NOT_FOUND);
    return 0;
}
void _start(void) {
    int result=test(0);
    if (!result) result=test(1);
    __asm__ volatile("int $0x80" : : "a"(1), "b"(result) : "memory");
    __builtin_unreachable();
}
""")
    binary=folder/'test'
    subprocess.run(['gcc','-m32','-O2','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin','-fno-pie','-no-pie','-fno-stack-protector','-nostdlib','-static','-I'+str(root/'src'),str(source),str(root/'src/ramfs.c'),str(root/'src/string.c'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
print('PASS RAMFS: limites, datos, errores sin cambios, capacidad y reutilizacion')
