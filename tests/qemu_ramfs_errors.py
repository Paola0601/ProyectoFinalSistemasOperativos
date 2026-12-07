import json, socket, subprocess, tempfile, time, pathlib

from qemu_scheduler import wait_for

repo = pathlib.Path(__file__).resolve().parents[1]
out = repo / 'build/test-results'
out.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='minios-review-') as tmp:
    sockpath = tmp + '/qmp.sock'
    serial = pathlib.Path(tmp) / 'serial.log'
    proc = subprocess.Popen(['qemu-system-i386', '-accel', 'tcg', '-cdrom', str(repo/'build/miniOS.iso'), '-m', '128M', '-fw_cfg', 'name=opt/minios/console,string=1', '-display', 'none', '-serial', 'file:'+str(serial), '-qmp', 'unix:'+sockpath+',server=on,wait=off', '-no-reboot'], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    try:
        for _ in range(100):
            if pathlib.Path(sockpath).exists(): break
            time.sleep(.05)
        s = socket.socket(socket.AF_UNIX); s.settimeout(10); s.connect(sockpath)
        f = s.makefile('rwb', buffering=0)
        f.readline()
        def qmp(command, arguments=None):
            f.write((json.dumps({'execute':command, 'arguments':arguments or {}})+'\n').encode())
            while True:
                response = json.loads(f.readline())
                if 'return' in response: return response['return']
                if 'error' in response: raise RuntimeError(response)
        qmp('qmp_capabilities')
        def keys(text):
            mapping={'.':'dot', '/':'slash', ' ':'spc','\n':'ret','\b':'backspace','\t':'tab'}
            for c in text:
                qmp('human-monitor-command', {'command-line':'sendkey '+mapping.get(c,c)+' 10'})
                time.sleep(.025)
        wait_for(lambda: 'miniOS> ' in serial.read_text())
        results = ['PASS boot: miniOS and prompt']
        cases=[('ls   \n', 'Carpeta vacia: /'), ('fsinfo\t \n', 'Archivos: 0 de 16'), ('touch\n', 'Uso: touch nombre'), ('cat\n', 'Uso: cat nombre'), ('rm\n', 'Uso: rm nombre'), ('touch nota extra\n', 'Uso: touch nombre'), ('ls\n', 'Carpeta vacia: /'), ('touch nota   \n', 'OK'), ('touch nota\t\n', 'ERROR: el archivo ya existe'), ('write nota contenido seguro\n', 'OK'), ('cat nota extra\n', 'Uso: cat nombre'), ('rm nota extra\n', 'Uso: rm nombre'), ('cat nota\t \n', '\ncontenido seguro\nminiOS> '), ('ls extra\n', 'ERROR: carpeta no encontrada'), ('fsinfo extra\n', 'Uso: fsinfo'), ('touch aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n', 'OK'), ('touch bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb\n', 'ERROR: nombre o argumentos invalidos'), ('touch .\n', 'ERROR: nombre o argumentos invalidos'), ('touch ..\n', 'ERROR: nombre o argumentos invalidos'), ('write falta texto\n', 'ERROR: archivo no encontrado'), ('append falta texto\n', 'ERROR: archivo no encontrado'), ('cat falta\n', 'ERROR: archivo no encontrado'), ('rm falta\n', 'ERROR: archivo no encontrado'), ('write\n', 'Uso: write nombre [texto]'), ('append\n', 'Uso: append nombre [texto]'), ('cat nota\n', '\ncontenido seguro\nminiOS> '), ('write nota uno  dos\n', 'OK'), ('append nota tres\n', 'OK'), ('cat nota\n', '\nuno  dostres\nminiOS> '), ('rm nota   \n', 'OK'), ('cat nota\n', 'ERROR: archivo no encontrado'), ('touch nota\n', 'OK'), ('cat nota\n', '\n\nminiOS> '), ('help\n', 'fsinfo -')]
        for text, expected in cases:
            before = serial.stat().st_size
            keys(text)
            wait_for(lambda: serial.read_bytes()[before:].endswith(b"miniOS> "))
            response=serial.read_bytes()[before:].decode(errors='replace')
            assert expected in response, (repr(text),repr(response))
            assert response.endswith('miniOS> '), repr(response)
            if expected == 'ERROR: orden demasiado larga':
                assert '\nOK\n' not in response, repr(response)
            results.append('PASS '+repr(text[:45])+(' [overlong command rejected]' if len(text.rstrip("\n"))>127 else ''))
        qmp('human-monitor-command', {'command-line':'info registers'})
        registers=qmp('human-monitor-command', {'command-line':'info registers'})
        (out/'ramfs-errors-registers.txt').write_text(registers)
        (out/'ramfs-errors-serial.log').write_bytes(serial.read_bytes())
        (out/'ramfs-errors-results.txt').write_text('\n'.join(results)+'\n')
        print('\n'.join(results))
        qmp('quit')
        proc.wait(timeout=5)
    finally:
        if proc.poll() is None:
            proc.terminate(); proc.wait(timeout=5)
