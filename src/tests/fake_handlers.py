"""Private GIO handler registry: record synthetic URIs, never open user apps."""
import os
import pathlib
import sys

def isolated_handlers(root):
    root=pathlib.Path(root)
    config=root/'handler-config';data=root/'handler-data';empty=root/'empty-search-path'
    for directory in (config,data,empty):directory.mkdir(mode=0o700)
    # Share only public schemas; never expose installed desktop applications.
    schemas=pathlib.Path(sys.base_prefix)/'share/glib-2.0/schemas'
    assert (schemas/'gschemas.compiled').is_file(),'Public GSettings schemas required for WebKit'
    (empty/'glib-2.0').mkdir(mode=0o700)
    (empty/'glib-2.0/schemas').symlink_to(schemas,target_is_directory=True)
    apps=data/'applications';apps.mkdir(mode=0o700)
    record=root/'handler-record.txt';script=root/'record-uri.py'
    script.write_text('import os,sys\nfd=os.open(sys.argv[1],os.O_WRONLY|os.O_CREAT|os.O_APPEND|os.O_NOFOLLOW,0o600)\nos.write(fd,(sys.argv[2]+"\\n").encode())\nos.close(fd)\n');script.chmod(0o600)
    def quote(value):return '"'+str(value).replace('\\','\\\\').replace('"','\\"').replace('%','%%')+'"'
    types=('x-scheme-handler/http','x-scheme-handler/https','application/octet-stream')
    desktop=apps/'eflmail-fixture-handler.desktop'
    desktop.write_text('[Desktop Entry]\nType=Application\nName=Synthetic URI recorder\nNoDisplay=true\nTerminal=false\nStartupNotify=false\nDBusActivatable=false\nExec='+quote(sys.executable)+' '+quote(script)+' '+quote(record)+' %u\nMimeType='+';'.join(types)+';\n')
    desktop.chmod(0o600)
    (config/'mimeapps.list').write_text('[Default Applications]\n'+''.join(t+'=eflmail-fixture-handler.desktop;\n' for t in types))
    env=os.environ.copy()
    for key in ('EFLMAIL_PASSWORD','EFLMAIL_GOOGLE_CLIENT_ID','EFLMAIL_CALENDAR_FILE'):env.pop(key,None)
    for key in ('HTTP_PROXY','HTTPS_PROXY','ALL_PROXY','http_proxy','https_proxy','all_proxy'):env.pop(key,None)
    env.update(GSETTINGS_SCHEMA_DIR=str(schemas),GSETTINGS_BACKEND='memory',GIO_USE_PROXY_RESOLVER='dummy',NO_PROXY='127.0.0.1,localhost',
        XDG_CONFIG_HOME=str(config),XDG_DATA_HOME=str(data),XDG_CONFIG_DIRS=str(empty),XDG_DATA_DIRS=str(empty),
        DBUS_SESSION_BUS_ADDRESS='unix:path='+str(root/'no-session-bus'),GIO_USE_VFS='local',GTK_USE_PORTAL='0',GIO_USE_PORTALS='0',
        GDK_BACKEND='x11',ELM_ENGINE='software_x11',EFLMAIL_HANDLER_RECORD=str(record))
    return env,record
