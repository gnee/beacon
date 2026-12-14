import pathlib
import subprocess
import sys
import tempfile
with tempfile.TemporaryDirectory(prefix='eflmail-calendar-ui-') as tmp:
    path = pathlib.Path(tmp) / 'calendar.ics'
    command = [sys.argv[1], 'calendar', str(path)]
    if len(sys.argv) > 2: command = [sys.argv[2], '-a', *command]
    result = subprocess.run(command, capture_output=True, text=True, timeout=14)
    assert result.returncode == 0, result.stdout + result.stderr
    text = path.read_text()
    assert 'VCALENDAR' in text and 'VEVENT' not in text
    assert path.stat().st_mode & 0o777 == 0o600
    print('calendar create, invalid date, edit, reload, delete and close passed')
