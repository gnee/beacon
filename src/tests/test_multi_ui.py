"""Three restored native account trees and cross-account editor ownership."""
from pathlib import Path
import subprocess
import sys
import tempfile

binary, xvfb, manager = sys.argv[1:4]
with tempfile.TemporaryDirectory(prefix='eflmail-multi-ui-') as directory:
    for mode in ('first', 'restart'):
        command = [xvfb, '-a', '-s', '-screen 0 1280x1024x24', sys.executable,
                   str(Path(__file__).with_name('test_x11_ui.py')), manager, binary, directory, mode]
        result = subprocess.run(command, capture_output=True, text=True, timeout=30)
        assert result.returncode == 0, (mode, result.stdout, result.stderr[-7000:])
        assert 'node_get()' not in result.stderr and 'not registered in manager' not in result.stderr, (mode, result.stderr[-7000:])
        print(mode + ': passed', flush=True)
