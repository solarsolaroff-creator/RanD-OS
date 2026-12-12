import os, socket, subprocess, sys, time

iso = sys.argv[1]
out = sys.argv[2] if len(sys.argv) > 2 else '/tmp/screen.ppm'
wait = float(sys.argv[3]) if len(sys.argv) > 3 else 25
machine = sys.argv[4] if len(sys.argv) > 4 else 'q35'

mon = '/tmp/qemu-mon.sock'
if os.path.exists(mon):
    os.unlink(mon)

cmd = ['qemu-system-x86_64',
       '-m', '256M',
       '-cdrom', iso,
       '-boot', 'd',
       '-display', 'none',
       '-monitor', 'unix:%s,server,nowait' % mon,
       '-no-reboot',
       '-machine', machine]
proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
time.sleep(3)
t0 = time.time()
shot = 0
while time.time() - t0 < wait:
    time.sleep(max(2, wait / 6))
    if proc.poll() is not None:
        print('qemu exited:', proc.returncode, proc.stderr.read().decode()[-500:])
        break
    s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    try:
        s.connect(mon)
        time.sleep(0.3)
        s.recv(4096)
        s.sendall(b'sendkey ret\n')
        time.sleep(0.5)
        s.sendall(('screendump %s\n' % out).encode())
        time.sleep(1.0)
        shot += 1
        s.close()
    except Exception as e:
        print('monitor error', e)
        break
proc.terminate()
try:
    proc.wait(timeout=5)
except Exception:
    proc.kill()
print('screendumps:', shot, 'size', os.path.getsize(out) if os.path.exists(out) else 'none')
