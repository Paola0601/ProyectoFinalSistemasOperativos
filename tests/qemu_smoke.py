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
        s = socket.socket(socket.AF_UNIX); s.connect(sockpath)
        f = s.makefile('rwb', buffering=0)
        f.readline()
        def qmp(command, arguments=None):
            f.write((json.dumps({'execute':command, 'arguments':arguments or {}})+'\n').encode())
            while True:
                response = json.loads(f.readline())
                if 'return' in response: return response['return']
                if 'error' in response: raise RuntimeError(response)
        qmp('qmp_capabilities')
        def tap(key):
            assert not qmp('human-monitor-command', {'command-line': 'sendkey ' + key + ' 10'}).strip()
            time.sleep(.025)

        def keys(text):
            mapping={' ':'spc','\n':'ret','\b':'backspace','\t':'tab'}
            for c in text:
                tap(mapping.get(c,c))
        wait_for(lambda: serial.exists() and serial.read_bytes().endswith(b'miniOS> '))
        results = ['PASS boot: miniOS and prompt']
        cases=[('help\n','Comandos disponibles:'), ('info\n','Entrada        : teclado PS/2, IRQ1'), ('echo hola mundo\n','hola mundo'), ('xyz\n','Comando no reconocido: xyz'), ('\n','miniOS> '), ('   echo   hola\n','hola'), ('echo\n','miniOS> '), ('echo holx\ba\n','hola'), ('clear\n','\x1b[2J\x1b[H'), ('echo '+'a'*122+'z\n','ERROR: orden demasiado larga'), ('echo fin\n','fin'), ('echo\thola\n','hola')]
        for text, expected in cases:
            before=len(serial.read_bytes())
            keys(text)
            wait_for(lambda: serial.stat().st_size > before and serial.read_bytes().endswith(b'miniOS> '))
            response=serial.read_bytes()[before:].decode(errors='replace')
            assert expected in response, (repr(text),repr(response))
            assert response.endswith('miniOS> '), repr(response)
            if text in ['echo hola mundo\n', 'echo holx\ba\n', '   echo   hola\n', 'echo fin\n', 'echo\thola\n']:
                wanted = 'hola mundo' if text == 'echo hola mundo\n' else ('fin' if text == 'echo fin\n' else 'hola')
                assert '\n'+wanted+'\nminiOS> ' in response, repr(response)
            if text.startswith('echo '+'a'*122):
                assert 'Z' not in response
            results.append('PASS '+repr(text[:45])+(' [overlong command rejected]' if len(text.rstrip("\n"))>127 else ''))
        before = serial.stat().st_size
        keys('echo ')
        for key in ('shift-a', 'b', 'caps_lock', 'c', 'shift-d', '1', 'shift-1',
                    'caps_lock', 'e', 'ret'):
            tap(key)
        wait_for(lambda: serial.stat().st_size > before and serial.read_bytes().endswith(b'miniOS> '))
        response = serial.read_bytes()[before:]
        assert b'\nAbCd1!e\nminiOS> ' in response, response
        results.append('PASS keyboard: Shift, Caps Lock, letras y simbolos')
        before = serial.stat().st_size
        keys('echo borrador')
        tap('up')
        tap('down')
        tap('ret')
        wait_for(lambda: b'\nborrador\nminiOS> ' in serial.read_bytes()[before:])
        before = serial.stat().st_size
        tap('up')
        tap('ret')
        wait_for(lambda: b'\nborrador\nminiOS> ' in serial.read_bytes()[before:])
        before = serial.stat().st_size
        keys('history\n')
        wait_for(lambda: serial.stat().st_size > before and serial.read_bytes().endswith(b'miniOS> '))
        assert b'\necho borrador\nhistory\n' in serial.read_bytes()[before:]
        results.append('PASS history: listado, flechas y recuperacion del borrador')
        qmp('human-monitor-command', {'command-line':'info registers'})
        registers=qmp('human-monitor-command', {'command-line':'info registers'})
        (out/'qemu-registers.txt').write_text(registers)
        (out/'qemu-serial.log').write_bytes(serial.read_bytes())
        (out/'qemu-results.txt').write_text('\n'.join(results)+'\n')
        print('\n'.join(results))
        qmp('quit')
        proc.wait(timeout=5)
    finally:
        if proc.poll() is None:
            proc.terminate(); proc.wait(timeout=5)
