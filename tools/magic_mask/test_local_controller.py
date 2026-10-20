"""Cancellation must terminate the controller's own installer descendants."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import time
import unittest


class CancellationTests(unittest.TestCase):
    def test_installer_child_is_stopped(self):
        with tempfile.TemporaryDirectory() as directory:
            pid_file=Path(directory)/'child.pid'
            worker=Path(directory)/'controller.py'
            worker.write_text('''import sys,os,signal
sys.path.insert(0,sys.argv[1])
from automatic_local import run_child
def cancel(*args):raise InterruptedError()
signal.signal(signal.SIGTERM,cancel)
run_child([sys.executable,'-c',"import os,time,pathlib;pathlib.Path("+repr(sys.argv[2])+").write_text(str(os.getpid()));time.sleep(60)"],dict(os.environ))
''')
            process=subprocess.Popen([sys.executable,str(worker),str(Path(__file__).parent.resolve()),str(pid_file)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            child=None
            try:
                deadline=time.monotonic()+10
                while not pid_file.exists() and time.monotonic()<deadline:time.sleep(.05)
                self.assertTrue(pid_file.exists());child=int(pid_file.read_text())
                process.terminate();process.wait(timeout=8)
                with self.assertRaises(ProcessLookupError):os.kill(child,0)
            finally:
                if process.poll() is None:process.kill();process.wait()
                if child:
                    try:os.kill(child,signal.SIGKILL)
                    except ProcessLookupError:pass

if __name__=='__main__':unittest.main()
