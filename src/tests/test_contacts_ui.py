"""Private contacts UI/recipient completion, then a real process restart."""
import os
import pathlib
import subprocess
import sys
import tempfile

binary, xvfb, manager = sys.argv[1:4]
with tempfile.TemporaryDirectory(prefix='eflmail-contact-interface-') as directory:
    for mode in ('exercise', 'restart'):
        command = [xvfb, '-a', '-s', '-screen 0 1280x1024x24', sys.executable,
                   str(pathlib.Path(__file__).with_name('test_x11_ui.py')),
                   manager, binary, directory, mode]
        result = subprocess.run(command, capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, (mode, result.stdout, result.stderr[-7000:])
        print(mode + ': passed', flush=True)
