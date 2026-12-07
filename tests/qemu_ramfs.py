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
            mapping={'/':'slash', ' ':'spc','\n':'ret','\b':'backspace','\t':'tab'}
            for c in text:
                qmp('human-monitor-command', {'command-line':'sendkey '+mapping.get(c,c)+' 10'})
                time.sleep(.025)
        wait_for(lambda: 'miniOS> ' in serial.read_text())
        results = ['PASS boot: miniOS and prompt']
        cases=[('help\n', 'touch -'), ('ls\n', 'Carpeta vacia: /'), ('touch nota\n', 'OK'), ('touch nota\n', 'ERROR: el archivo ya existe'), ('write nota hola equipo\n', 'OK'), ('cat nota\n', '\nhola equipo\nminiOS> '), ('ls\n', 'nota  11 bytes'), ('write nota\n', 'OK'), ('cat nota\n', '\n\nminiOS> '), ('touch a/b\n', 'ERROR: directorio padre no encontrado'), ('rm nota\n', 'OK'), ('cat nota\n', 'ERROR: archivo no encontrado'), ('touch f0\n', 'OK'), ('touch f1\n', 'OK'), ('touch f2\n', 'OK'), ('touch f3\n', 'OK'), ('touch f4\n', 'OK'), ('touch f5\n', 'OK'), ('touch f6\n', 'OK'), ('touch f7\n', 'OK'), ('touch f8\n', 'OK'), ('touch f9\n', 'OK'), ('touch f10\n', 'OK'), ('touch f11\n', 'OK'), ('touch f12\n', 'OK'), ('touch f13\n', 'OK'), ('touch f14\n', 'OK'), ('touch f15\n', 'OK'), ('touch extra\n', 'ERROR: RAMFS lleno'), ('rm f0\n', 'OK'), ('touch extra\n', 'OK'), ('cat extra\n', '\n\nminiOS> ')]
        cases += [
            ('append extra hola\n', 'OK'),
            ('append extra mundo\n', 'OK'),
            ('cat extra\n', '\nholamundo\nminiOS> '),
            ('append extra\n', 'OK'),
            ('append falta texto\n', 'ERROR: archivo no encontrado'),
            ('append\n', 'Uso: append nombre [texto]'),
            ('write extra hola\n', 'OK'),
            ('cat extra\n', '\nhola\nminiOS> '),
            ('write extra\n', 'OK'),
            ('append extra ' + 'a'*100 + '\n', 'OK'),
            ('append extra ' + 'a'*100 + '\n', 'OK'),
            ('append extra ' + 'b'*57 + '\n', 'ERROR: capacidad insuficiente'),
            ('cat extra\n', '\n' + 'a'*200 + '\nminiOS> '),
            ('append extra ' + 'b'*56 + '\n', 'OK'),
            ('append extra x\n', 'ERROR: capacidad insuficiente'),
            ('cat extra\n', '\n' + 'a'*200 + 'b'*56 + '\nminiOS> '),
        ]
        cases += [
            ('fsinfo\n', 'Archivos: 16 de 16\nEspacios de archivo libres: 0\nContenido almacenado: 256 bytes\nCapacidad por archivo: 256 bytes\nAlmacenamiento temporal: se pierde al reiniciar'),
            ('fsinfo extra\n', 'Uso: fsinfo'),
            ('rm extra\n', 'OK'),
            ('fsinfo\n', 'Archivos: 15 de 16\nEspacios de archivo libres: 1\nContenido almacenado: 0 bytes'),
            ('touch nuevo\n', 'OK'),
            ('write nuevo hola\n', 'OK'),
            ('append nuevo mundo\n', 'OK'),
            ('fsinfo\n', 'Archivos: 16 de 16\nEspacios de archivo libres: 0\nContenido almacenado: 9 bytes'),
            ('help\n', 'fsinfo - muestra uso y limites del RAMFS'),
        ]
        cases += [
            ('write nuevo original\n', 'OK'),
            ('write nuevo ' + 'x'*120 + '\n', 'ERROR: orden demasiado larga'),
            ('cat nuevo\n', '\noriginal\nminiOS> '),
            ('append nuevo ' + 'x'*120 + '\n', 'ERROR: orden demasiado larga'),
            ('cat nuevo\n', '\noriginal\nminiOS> '),
            ('fsinfo\n', 'Contenido almacenado: 8 bytes'),
            ('write nuevo ' + 'x'*115 + '\n', 'OK'),
            ('cat nuevo\n', '\n' + 'x'*115 + '\nminiOS> '),
            ('write nuevo ' + 'y'*116 + '\n', 'ERROR: orden demasiado larga'),
            ('cat nuevo\n', '\n' + 'x'*115 + '\nminiOS> '),
            ('write nuevo ' + 'z'*116 + '\b\n', 'ERROR: orden demasiado larga'),
            ('cat nuevo\n', '\n' + 'x'*115 + '\nminiOS> '),
            ('write nuevo corto\n', 'OK'),
            ('cat nuevo\n', '\ncorto\nminiOS> '),
            ('write nuevo\n', 'OK'),
            ('append nuevo ' + 'a'*114 + '\n', 'OK'),
            ('cat nuevo\n', '\n' + 'a'*114 + '\nminiOS> '),
            ('append nuevo ' + 'b'*115 + '\n', 'ERROR: orden demasiado larga'),
            ('cat nuevo\n', '\n' + 'a'*114 + '\nminiOS> '),
        ]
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
        (out/'ramfs-registers.txt').write_text(registers)
        (out/'ramfs-serial.log').write_bytes(serial.read_bytes())
        (out/'ramfs-results.txt').write_text('\n'.join(results)+'\n')
        print('\n'.join(results))
        qmp('quit')
        proc.wait(timeout=5)
    finally:
        if proc.poll() is None:
            proc.terminate(); proc.wait(timeout=5)
