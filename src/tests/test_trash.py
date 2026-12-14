"""Gmail Trash, isolated loopback only; every permitted mutation is asserted."""
import pathlib
import os
import socket
import subprocess
import sys
import tempfile
import threading

scenarios = ('trash', 'trash-rejected', 'trash-drop', 'trash-timeout',
             'trash-drop-missing', 'trash-drop-renamed', 'trash-drop-generic',
             'trash-wrong-id', 'trash-draft', 'trash-label-draft', 'trash-readonly', 'trash-already',
             'trash-post-label', 'trash-post-id', 'trash-post-uid', 'trash-post-draft', 'trash-post-label-draft',
             'trash-dest-empty', 'trash-dest-multiple', 'trash-dest-writable',
             'trash-missing', 'trash-ambiguous', 'trash-mixed', 'trash-generic',
             'trash-source', 'trash-drafts', 'trash-switch')
disabled = {'trash-missing', 'trash-ambiguous', 'trash-mixed', 'trash-generic',
            'trash-source', 'trash-drafts'}
no_write = disabled | {'trash-wrong-id', 'trash-draft', 'trash-label-draft', 'trash-readonly',
                       'trash-already', 'trash-switch'}
ui = '--ui' in sys.argv
if ui:
    scenarios = ('trash', 'trash-rejected', 'trash-drop')

for mode in scenarios:
    errors, commands, writes = [], [], []
    applied = False
    with tempfile.TemporaryDirectory(prefix='eflmail-trash-') as tmp, socket.socket() as listener:
        listener.bind(('127.0.0.1', 0)); listener.listen(2); listener.settimeout(4)

        def serve():
            global applied
            try:
                for session in range(2 if mode.startswith('trash-drop') or mode == 'trash-timeout' else 1):
                    client, _ = listener.accept()
                    with client, client.makefile('rb') as stream:
                        client.settimeout(4)
                        def send(value):
                            client.sendall(value + b'\r\n')
                        send(b'* OK Synthetic Trash')
                        for line in stream:
                            commands.append((session, line))
                            assert not any(word in line.upper() for word in
                                           (b'EXPUNGE', b'CLOSE', b'\\DELETED', b'APPEND', b'COPY', b' MOVE ', b'DELETE ')), line
                            tag = line[:4]
                            if line.startswith(b'A001 LOGIN '): send(tag + b' OK Login')
                            elif tag == b'A006':
                                send(b'* CAPABILITY IMAP4rev1 IDLE' + (b'' if mode == 'trash-generic' or (mode == 'trash-drop-generic' and session) else b' X-GM-EXT-1') + b'\r\nA006 OK Capabilities')
                            elif tag == b'A002':
                                trash = b'' if mode == 'trash-missing' or (mode == 'trash-drop-missing' and session) else b'* LIST (' + (b'\\Trash \\All' if mode == 'trash-mixed' else b'\\Trash') + b') "/" "' + (b'Renamed' if mode == 'trash-drop-renamed' and session else b'[Synthetic]/Corbeille') + b'"\r\n'
                                if mode == 'trash-ambiguous': trash += b'* LIST (\\Trash) "/" "Duplicate"\r\n'
                                send(b'* LIST () "/" INBOX\r\n* LIST (\\All) "/" "[Synthetic]/All Mail"\r\n* LIST (\\Drafts) "/" Drafts\r\n' + trash + b'A002 OK List')
                            elif tag == b'A003':
                                send(b'* ' + (b'0' if applied else b'1') + b' EXISTS\r\n* OK [UIDVALIDITY 123] Current\r\nA003 OK [READ-ONLY] Selected')
                            elif tag == b'A004':
                                header = b'Subject: Synthetic Trash\r\n\r\n'
                                send(b'* 1 FETCH (UID 400 FLAGS () X-GM-MSGID 123456 RFC822.SIZE 100 BODY[HEADER.FIELDS (SUBJECT FROM DATE)] {' + str(len(header)).encode() + b'}\r\n' + header + b')\r\nA004 OK Headers')
                            elif tag == b'A005':
                                assert ui
                                body = b'Subject: Synthetic Trash\r\n\r\nSynthetic body'; body += b' ' * (100-len(body))
                                send(b'* 1 FETCH (UID 400 BODY[]<0> {100}\r\n' + body + b')\r\nA005 OK Body')
                            elif tag == b'A008': send(b'+ idling')
                            elif line == b'DONE\r\n': send(b'A008 OK Done')
                            elif tag == b'A010':
                                assert line == b'A010 SELECT "INBOX"\r\n'
                                send(b'* OK [UIDVALIDITY 123] Current\r\nA010 OK [' + (b'READ-ONLY' if mode == 'trash-readonly' else b'READ-WRITE') + b'] Selected')
                            elif tag in (b'A011', b'A017'):
                                post = tag == b'A017'
                                uid = b'701' if post and mode == 'trash-post-uid' else b'700' if post else b'400'
                                identity = b'987654' if mode == ('trash-post-id' if post else 'trash-wrong-id') else b'123456'
                                labels = b'\\Trash' if (post and mode != 'trash-post-label') or (not post and mode == 'trash-already') else b'\\Inbox Work'
                                if mode == ('trash-post-label-draft' if post else 'trash-label-draft'): labels += b' \\Drafts'
                                flags = b'\\Draft' if mode == ('trash-post-draft' if post else 'trash-draft') else b''
                                send(b'* 1 FETCH (UID ' + uid + b' FLAGS (' + flags + b') X-GM-MSGID ' + identity + b' X-GM-LABELS (' + labels + b'))\r\n' + tag + b' OK Attributes')
                            elif tag == b'A012':
                                assert line == b'A012 UID STORE 400 +X-GM-LABELS ("\\\\Trash")\r\n', line
                                writes.append(line)
                                assert session == 0
                                if mode == 'trash-rejected': send(b'A012 NO Refused')
                                else:
                                    applied = True
                                    if mode.startswith('trash-drop'): break
                                    if mode != 'trash-timeout': send(b'A012 OK Stored')
                            elif tag == b'A015':
                                assert line == b'A015 EXAMINE "[Synthetic]/Corbeille"\r\n'
                                send(b'* OK [UIDVALIDITY 335] Trash\r\nA015 OK [' + (b'READ-WRITE' if mode == 'trash-dest-writable' else b'READ-ONLY') + b'] Selected')
                            elif tag == b'A016':
                                assert line == b'A016 UID SEARCH X-GM-MSGID 123456\r\n'
                                send(b'* SEARCH' + (b'' if mode == 'trash-dest-empty' else b' 700 701' if mode == 'trash-dest-multiple' else b' 700') + b'\r\nA016 OK Found')
                            elif tag == b'A014': send(b'* OK [UIDVALIDITY 123] Restored\r\nA014 OK [READ-ONLY] Selected')
                            else: raise AssertionError(line)
            except Exception as error:
                errors.append(repr(error))

        thread = threading.Thread(target=serve); thread.start()
        prefix = ([sys.argv[2], '-a', sys.executable, str(pathlib.Path(__file__).with_name('test_x11_ui.py')), sys.argv[3]] if ui else [])
        cmd = prefix + [sys.argv[1], str(listener.getsockname()[1]), mode] + ([tmp] if ui else [])
        env = os.environ.copy()
        for key in ('EFLMAIL_PASSWORD', 'EFLMAIL_GOOGLE_CLIENT_ID', 'EFLMAIL_CALENDAR_FILE'): env.pop(key, None)
        result = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=25 if ui else 12)
        thread.join(5)
        assert not thread.is_alive() and not errors, (mode, errors, result.returncode, result.stdout, result.stderr, commands[-8:])
        assert result.returncode == 0, (mode, result.stdout, result.stderr)
        assert len(writes) == (0 if mode in no_write else 1), (mode, writes)
        if mode.startswith('trash-drop') or mode == 'trash-timeout':
            assert not any(line.startswith((b'A010', b'A012')) for session, line in commands if session == 1), commands
            if mode.startswith('trash-drop-'):
                assert not any(line.startswith(b'A015') for session, line in commands if session == 1), commands
        print(mode, 'passed')
