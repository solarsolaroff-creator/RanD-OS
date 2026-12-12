import os, socket, subprocess, sys, time
from PIL import Image

kernel = sys.argv[1]
prefix = sys.argv[2]
steps = sys.argv[3:]  # e.g. "5:wait" "sendkey l" "shot:pic1"

mon = '/tmp/qmon_%d.sock' % os.getpid()
if os.path.exists(mon):
    os.unlink(mon)
if kernel.endswith('.iso'):
    boot = ['-cdrom', kernel, '-boot', 'd']
elif kernel.endswith('.img'):
    boot = ['-drive', 'file=%s,format=raw,if=ide' % kernel, '-boot', 'c']
else:
    boot = ['-kernel', kernel]
proc = subprocess.Popen(
    ['qemu-system-x86_64'] + boot + ['-m', '256M', '-display', 'none',
     '-no-reboot', '-no-shutdown', '-monitor', 'unix:%s,server,nowait' % mon],
    stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
time.sleep(4)
s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
s.connect(mon)
time.sleep(0.3)
s.recv(8192)


def cmd(c, quiet=True):
    s.sendall(c.encode() + b'\n')
    time.sleep(0.4)
    if not quiet:
        try:
            return s.recv(8192)
        except Exception:
            return b''


for st in steps:
    kind, _, arg = st.partition('=')
    if kind == 'wait':
        time.sleep(float(arg))
    elif kind == 'key':
        cmd('sendkey ' + arg)
    elif kind == 'shot':
        ppm = '/tmp/%s_%s.ppm' % (prefix, arg)
        cmd('screendump ' + ppm)
        time.sleep(1.2)
        try:
            im = Image.open(ppm)
            png = '/tmp/%s_%s.png' % (prefix, arg)
            im.save(png)
            print('shot', png, im.size)
        except Exception as e:
            print('screendump failed', e)
s.close()
proc.terminate()
try:
    proc.wait(timeout=5)
except Exception:
    proc.kill()
err = proc.stderr.read().decode(errors='replace').strip()
if err:
    print('stderr:', err[:300])
