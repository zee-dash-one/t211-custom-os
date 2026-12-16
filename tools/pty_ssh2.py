import os, pty, time, select, fcntl

D = "/tmp/claude-1000/s/718031194314/scratchpad"
logf = open(f"{D}/sshlive3.log", "ab", buffering=0)

pid, fd = pty.fork()
if pid == 0:
    os.execvp("ssh", ["ssh", "-tt", "-o", "PreferredAuthentications=password",
                       "-o", "PubkeyAuthentication=no",
                       "-o", "ConnectTimeout=20",
                       "-o", "ServerAliveInterval=15",
                       "-o", "StrictHostKeyChecking=accept-new",
                       "-p", "2222", "root@192.168.2.46"])
    os._exit(1)

fl = fcntl.fcntl(fd, fcntl.F_GETFL)
fcntl.fcntl(fd, fcntl.F_SETFL, fl | os.O_NONBLOCK)

cmdfifo_path = f"{D}/sshcmd.fifo"
cmd_fd = os.open(cmdfifo_path, os.O_RDONLY | os.O_NONBLOCK)

start = time.time()
while time.time() - start < 3600:
    r, _, _ = select.select([fd, cmd_fd], [], [], 1.0)
    if fd in r:
        try:
            data = os.read(fd, 65536)
            if not data:
                break
            logf.write(data)
        except OSError:
            break
    if cmd_fd in r:
        try:
            data = os.read(cmd_fd, 65536)
            if data:
                os.write(fd, data)
        except OSError:
            pass
    wpid, status = os.waitpid(pid, os.WNOHANG)
    if wpid != 0:
        logf.write(b"\n[PROC_EXIT]\n")
        break
logf.close()
