project('eflmail', 'c',
  version: '0.1.0',
  meson_version: '>=1.4.0',
  default_options: ['c_std=gnu11', 'warning_level=2'])

# Never inherit actual account credentials or calendar paths into fixtures.
synthetic_env = environment()
synthetic_env.unset('EFLMAIL_PASSWORD')
synthetic_env.unset('EFLMAIL_GOOGLE_CLIENT_ID')
synthetic_env.unset('EFLMAIL_CALENDAR_FILE')
synthetic_env.set('EFLMAIL_RESTORE_ACCOUNTS','0')
synthetic_env.set('EFLMAIL_CONCURRENT_ACCOUNTS','0')
synthetic_env.set('EFLMAIL_CONTACTS','0')
synthetic_env.set('EFLMAIL_SIGNATURES','0')
synthetic_env.set('EFLMAIL_UI_PREFERENCES','0')
add_test_setup('synthetic', env: synthetic_env, is_default: true)

dep_elementary = dependency('elementary', version: '>=1.22')
dep_xembed = dependency('ecore-x', required: false)
if dep_xembed.found()
  dep_elementary = declare_dependency(dependencies: [dep_elementary, dep_xembed],
    compile_args: ['-DEFLMAIL_HAVE_X11_EMBED=1'])
endif
dep_imap_tls = dependency('openssl', version: '>=1.1.1')
dep_curl = dependency('libcurl', version: '>=7.85')
dep_sqlite = dependency('sqlite3', version: '>=3.37')
dep_threads = dependency('threads')
dep_secret = dependency('libsecret-1', version: '>=0.20')
dep_json = dependency('json-c', version: '>=0.15')
dep_gio = dependency('gio-2.0')
dep_xml = dependency('libxml-2.0', version: '>=2.10')
dep_eldbus = dependency('eldbus')
dep_ecore = dependency('ecore')

autoconfig_sources=files('src/autoconfig.c','src/autoconfig_parse.c','src/autoconfig_thunderbird.c')
signature_sources=files('src/signature.c','src/signature_html.c','src/rich_text.c')
signature_io_sources=files('src/signature_import.c','src/signature_profile.c','src/signature_work.c')
contact_sources=files('src/contact_work.c','src/contact_book.c','src/contacts.c',
  'src/recipient_completion.c','src/ui_contacts.c','src/ui_contact_completion.c')
compose_sources=files('src/attachment_work.c','src/attachment_preview.c','src/ui_compose.c','src/draft.c','src/draft_work.c','src/reply.c','src/reply_work.c','src/accounts.c') + contact_sources + signature_io_sources + autoconfig_sources
submission_sources=files('src/smtp.c','src/recipients.c','src/threading.c','src/encoding.c','src/attachment.c') + signature_sources
tray_sources=files('src/tray.c')
mail_ui_sources=files('src/ui_mail_table.c','src/ui_preferences.c')

executable('eflmail',
  'src/main.c',
  'src/single_instance.c', tray_sources, mail_ui_sources,
  'src/ui.c',
  'src/config.c',
  'src/connection.c','src/sessions.c',
  'src/imap.c',
  'src/message.c',
  submission_sources,
  compose_sources,
  'src/calendar.c',
  'src/ui_calendar.c',
  'src/feed.c',
  'src/store.c',
  'src/history.c', 'src/search.c',
  'src/offline.c',
  'src/oauth.c',
  'src/secrets.c',
  'src/google.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_sqlite, dep_threads, dep_xml,dep_gio, dep_json, dep_secret, dependency('x11')],
  install: true)

test_config = executable('test_config',
  'src/tests/test_config.c',
  'src/config.c',
  dependencies: dep_elementary)

test('config', test_config)

test_imap = executable('test_imap',
  'src/tests/test_imap.c',
  'src/imap.c',
  dependencies: dep_elementary)
test('imap', test_imap)

test_connection = executable('test_connection',
  'src/tests/test_connection.c',
  'src/connection.c',
  'src/imap.c',
  'src/message.c',
  dependencies: [dep_elementary, dep_imap_tls])
test('connection', test_connection)
python = import('python').find_installation('python3')
find_program('openssl')
test('tls', python, args: [files('src/tests/test_tls.py'), test_connection], timeout: 20)

test_ui = executable('test_ui', tray_sources, mail_ui_sources,
  'src/tests/test_ui.c', 'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
find_program('xvfb-run')
xvfb = find_program('src/tests/run_xvfb.py')
test('ui', xvfb, args: ['-a', test_ui, '--demo'], timeout: 10, is_parallel: false)
test('ui-loopback', python,
  args: [files('src/tests/test_ui_loopback.py'), test_ui, xvfb.full_path()], timeout: 20, is_parallel: false)
test_lifecycle_ui = executable('test_lifecycle_ui', tray_sources, mail_ui_sources,
  'src/tests/test_lifecycle_ui.c', 'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('lifecycle-ui', xvfb, args: ['-a', test_lifecycle_ui], timeout: 20, is_parallel: false)
test('lifecycle-fallback-ui', xvfb, args: ['-a', test_lifecycle_ui, '--fallback'], timeout: 20, is_parallel: false)

test_message = executable('test_message', 'src/tests/test_message.c', 'src/message.c')
test('message', test_message)
test('monitor', python,
  args: [files('src/tests/test_monitor.py'), test_connection], timeout: 25)
test('ui-monitor', python,
  args: [files('src/tests/test_ui_loopback.py'), test_ui, xvfb.full_path(), '--monitor'], timeout: 20, is_parallel: false)

test_smtp = executable('test_smtp', 'src/tests/test_smtp.c', submission_sources, dependencies: [dep_imap_tls,dep_elementary,dep_xml,dep_gio,dep_json])
test('smtp', python, args: [files('src/tests/test_smtp.py'), test_smtp], timeout: 30)

test('smtp-tls', python, args: [files('src/tests/test_tls.py'), test_smtp, 'smtp'], timeout: 20)

test_features = executable('test_features', tray_sources, mail_ui_sources,
  'src/tests/test_features.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('compose-ui', python, args: [files('src/tests/test_compose.py'), test_features, xvfb.full_path()],
  timeout: 30, is_parallel: false)

test_calendar = executable('test_calendar', 'src/tests/test_calendar.c', 'src/calendar.c', dependencies: dep_elementary)
test('calendar', test_calendar)
test('calendar-ui', python, args: [files('src/tests/test_calendar_ui.py'), test_features, xvfb.full_path()],
  timeout: 20, is_parallel: false)

test_feed = executable('test_feed', 'src/tests/test_feed.c', 'src/feed.c', 'src/calendar.c', dependencies: [dep_elementary, dep_curl])
test('feed', python, args: [files('src/tests/test_feed.py'), test_feed], timeout: 30)
test('feed-ui', python, args: [files('src/tests/test_feed_ui.py'), test_features, xvfb.full_path()],
  timeout: 25, is_parallel: false)
test('account-workflow', python, args: [files('src/tests/test_integrated.py'), test_features, xvfb.full_path()],
  timeout: 30, is_parallel: false)

test_onboarding = executable('test_onboarding', tray_sources, mail_ui_sources,
  'src/tests/test_onboarding.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('onboarding', python, args: [files('src/tests/test_onboarding.py'), test_onboarding, xvfb.full_path()],
  timeout: 90, is_parallel: false)

test_store = executable('test_store', 'src/tests/test_store.c', 'src/store.c', dependencies: [dep_sqlite, dep_threads, dep_xml,dep_gio])
test('store', test_store, args: files('src/tests/fixtures/store-v1.sql'))
test_search = executable('test_search', 'src/tests/test_search.c', 'src/store.c', dependencies: [dep_xml,dep_gio, dep_sqlite, dep_threads])
test('search', test_search)
test_seen_store = executable('test_seen_store', 'src/tests/test_seen_store.c', 'src/store.c', dependencies: [dep_xml,dep_gio, dep_sqlite, dep_threads])
test('seen-store', test_seen_store)
test_unread_counts = executable('test_unread_counts', 'src/tests/test_unread_counts.c',
  dependencies: [dep_xml, dep_gio, dep_sqlite, dep_threads])
test('unread-counts', test_unread_counts)


# The peer is loopback-only; no browser, real account or external messages.
test_oauth = executable('test_oauth', 'src/tests/test_oauth.c', 'src/oauth.c',
  dependencies: [dep_elementary, dep_curl, dep_xml,dep_gio, dep_json])
test('oauth', python, args: [files('src/tests/test_oauth.py'), test_oauth], timeout: 30)

test_secrets = executable('test_secrets', 'src/tests/test_secrets.c', 'src/secrets.c',
  dependencies: [dep_secret, dep_json])
test('secrets', python, args: [files('src/tests/test_secrets.py'), test_secrets], timeout: 30)

test_google = executable('test_google', 'src/tests/test_google.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c',
  dependencies: [dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads])
test('google', python, args: [files('src/tests/test_google.py'), test_google], timeout: 30)

test_xoauth = executable('test_xoauth', 'src/tests/test_xoauth.c', 'src/connection.c', 'src/imap.c', 'src/message.c', dependencies: [dep_elementary, dep_imap_tls])
test('xoauth', python, args: [files('src/tests/test_xoauth.py'), test_xoauth], timeout: 30)

test_google_ui = executable('test_google_ui', tray_sources, mail_ui_sources,
  'src/tests/test_google_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('google-ui', python, args: [files('src/tests/test_google_ui.py'), test_google_ui, xvfb.full_path()],
  timeout: 35, is_parallel: false)
test('oauth-tls', python, args: [files('src/tests/test_oauth_tls.py'), test_oauth], timeout: 20)

test_history = executable('test_history', 'src/tests/test_history.c', 'src/history.c', 'src/search.c', 'src/store.c',
  'src/connection.c', 'src/imap.c', 'src/message.c', dependencies: [dep_imap_tls, dep_elementary, dep_xml,dep_gio, dep_sqlite, dep_threads])
test('history', python, args: [files('src/tests/test_history.py'), test_history], timeout: 65)

test_history_ui = executable('test_history_ui', tray_sources, mail_ui_sources,
  'src/tests/test_history_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('history-ui', python, args: [files('src/tests/test_history_ui.py'), test_history_ui, xvfb.full_path()],
  timeout: 125, is_parallel: false)

test_cache = executable('test_cache', 'src/tests/test_cache.c', dependencies: [dep_sqlite, dep_threads, dep_xml,dep_gio])
test('cache', test_cache)

test_offline = executable('test_offline', 'src/tests/test_offline.c', 'src/offline.c', 'src/store.c', 'src/message.c',
  dependencies: [dep_elementary, dep_xml,dep_gio, dep_sqlite, dep_threads])
test('offline', test_offline)

test_offline_ui = executable('test_offline_ui', tray_sources, mail_ui_sources,
  'src/tests/test_offline_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('offline-ui', python, args: [files('src/tests/test_offline_ui.py'), test_offline_ui, xvfb.full_path()],
  timeout: 135, is_parallel: false)

test_mime = executable('test_mime', 'src/tests/test_mime.c', 'src/message.c')
test('mime', test_mime)
test_attachment_preview = executable('test_attachment_preview', 'src/tests/test_attachment_preview.c',
  'src/attachment_preview.c', 'src/message.c', dependencies: dep_gio)
test('attachment-preview', test_attachment_preview)

# Persistent new-mail notification gate. Synthetic delivery only: no real
# account, message or desktop notification is involved in these tests.
notify_sources = files('src/notify.c')
test_notify = executable('test_notify', 'src/tests/test_notify.c', notify_sources,
  dependencies: [dep_gio, dep_eldbus])
test('notify', test_notify)
test_notify_bounded = executable('test_notify_bounded', 'src/tests/test_notify_bounded.c',
  notify_sources, c_args: ['-DEFLMAIL_NOTIFY_SEEN_MAX=4'],
  dependencies: [dep_gio, dep_eldbus])
test('notify-bounded', test_notify_bounded)
test_notify_dbus = executable('test_notify_dbus', 'src/tests/test_notify_dbus.c',
  notify_sources, dependencies: [dep_gio, dep_eldbus, dep_ecore])
test('notify-dbus', python, args: [files('src/tests/test_notify.py'), test_notify_dbus],
  timeout: 40, is_parallel: false)

test_single_instance = executable('test_single_instance',
  'src/tests/test_single_instance.c', 'src/single_instance.c',
  dependencies: dep_ecore)
test('single-instance', test_single_instance)

test_tray = executable('test_tray', 'src/tests/test_tray.c', 'src/tray.c',
  dependencies: [dep_ecore, dep_eldbus, dependency('x11')])
test('tray', xvfb, args: ['-a', test_tray], timeout: 20)

test_tray_sni = executable('test_tray_sni', 'src/tests/test_tray_sni.c', 'src/tray.c',
  dependencies: [dep_ecore, dep_eldbus, dependency('x11')])
test('tray-sni', python, args: [files('src/tests/test_tray_sni.py'), test_tray_sni],
  timeout: 120)

test_mime_ui = executable('test_mime_ui', tray_sources, mail_ui_sources,
  'src/tests/test_mime_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,
  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])


test_actions = executable('test_actions', 'src/tests/test_actions.c', 'src/connection.c', 'src/imap.c', 'src/message.c',
  dependencies: [dep_imap_tls, dep_elementary])
test('actions', python, args: [files('src/tests/test_actions.py'), test_actions], timeout: 60, is_parallel: false)

# Optional maintained HTML engine. EFL remains the main application toolkit.
html_test_dependencies = []
dep_webkit = dependency('webkit2gtk-4.1', version: '>=2.42', required: false)
dep_webkit_extension = dependency('webkit2gtk-web-extension-4.1', version: '>=2.42', required: false)
if dep_webkit.found() and dep_webkit_extension.found()
  html_filter = shared_module('eflmail-html-filter', 'src/html_request_filter.c',
    dependencies: dep_webkit_extension, install: true,
    override_options: ['b_sanitize=none'],
    install_dir: get_option('libdir') / 'eflmail')
  test_html_filter = executable('test_html_filter', 'src/tests/test_html_filter.c', dependencies: dep_webkit_extension)
  test('html-filter', test_html_filter)
  test_html_surface = executable('test_html_surface', 'src/tests/test_html_surface.c', dependencies: [dep_webkit, dep_json])
  test('html-surface', test_html_surface)
  test_html = executable('test_html', 'src/tests/test_html.c', dependencies: [dep_webkit, dep_json, dependency('xtst'), dependency('x11')], link_depends: html_filter)
  test('html', python, args: [files('src/tests/test_html.py'), test_html, xvfb.full_path()], timeout: 170, is_parallel: false)
  html_view = executable('eflmail-html-view', 'src/html_view.c',
    dependencies: [dep_webkit, dep_json], link_depends: html_filter,
    c_args: ['-DEFLMAIL_HTML_FILTER_DIR="' + get_option('prefix') / get_option('libdir') / 'eflmail' + '"'], install: true)

  html_test_dependencies = [html_view, html_filter]
endif

headless_wm = executable('headless_wm', 'src/tests/headless_wm.c', dependencies: dependency('x11'))
if dep_webkit.found() and dep_webkit_extension.found() and dep_xembed.found()
  test_embed_ui = executable('test_embed_ui', tray_sources, mail_ui_sources,
  'src/tests/test_embed_ui.c',
    'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,    compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
    'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
    c_args: ['-DEFLMAIL_HTML_HELPER_NAME="test_html"', '-DEFLMAIL_TEST_HTML_HOST=1'],
    dependencies: [dep_eldbus, dep_elementary, dep_imap_tls, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
  test('html-embedded', python,
    args: [files('src/tests/test_html.py'), test_embed_ui, xvfb.full_path(), headless_wm, '--embedded'],
    timeout: 200, is_parallel: false, depends: [test_html, html_filter])
  test('html-embed-lifecycle', python,
    args: [files('src/tests/test_embed_lifecycle.py'), test_embed_ui, xvfb.full_path(), headless_wm],
    timeout: 40, is_parallel: false, depends: [test_html, html_filter])
endif

test_actions_ui = executable('test_actions_ui', tray_sources, mail_ui_sources,
  'src/tests/test_actions_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('actions-ui', python, args: [files('src/tests/test_actions.py'), test_actions_ui, xvfb.full_path(), headless_wm, '--ui'],
  timeout: 110, is_parallel: false)

test_search_ui = executable('test_search_ui', tray_sources, mail_ui_sources,
  'src/tests/test_search_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('search-ui', xvfb,
  args: ['-a', python.full_path(), files('src/tests/test_x11_ui.py'), headless_wm, test_search_ui],
  timeout: 30, is_parallel: false)

test('mime-ui', xvfb,
  args: ['-a', python.full_path(), files('src/tests/test_x11_ui.py'), headless_wm, test_mime_ui],
  timeout: 30, is_parallel: false, depends: html_test_dependencies)

test_storage_classes = executable('test_storage_classes', 'src/tests/test_storage_classes.c',
  dependencies: [dep_xml,dep_gio, dep_sqlite, dep_threads])
test('storage-classes', test_storage_classes)

test('attachment-handler', python,
  args: [files('src/tests/test_handlers.py'), test_mime_ui, xvfb.full_path(), headless_wm],
  timeout: 40, is_parallel: false, depends: html_test_dependencies)
if dep_webkit.found() and dep_webkit_extension.found()
  test('attachment-after-idle', python,
    args: [files('src/tests/test_handlers.py'), test_mime_ui, xvfb.full_path(), headless_wm],
    env: {'EFLMAIL_POST_IDLE_ATTACHMENTS': '1'},
    timeout: 40, is_parallel: false, depends: html_test_dependencies)
endif

test_renderer_env = executable('test_renderer_env', tray_sources, mail_ui_sources,
  'src/tests/test_renderer_env.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  c_args: ['-DEFLMAIL_TEST_PYTHON="' + python.full_path() + '"'],
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('renderer-env', test_renderer_env)

test_labels = executable('test_labels', 'src/tests/test_labels.c', 'src/connection.c', 'src/imap.c', 'src/message.c',
  dependencies: [dep_imap_tls, dep_elementary])
test('labels', python, args: [files('src/tests/test_labels.py'), test_labels], timeout: 60, is_parallel: false)
test('trash', python, args: [files('src/tests/test_trash.py'), test_labels], timeout: 70, is_parallel: false)
test_external_flags = executable('test_external_flags', 'src/tests/test_external_flags.c',
  'src/connection.c', 'src/imap.c', 'src/message.c', dependencies: [dep_imap_tls, dep_elementary])
test('external-flags', python, args: [files('src/tests/test_external_flags.py'), test_external_flags], timeout: 45, is_parallel: false)
test_external_flags_ui = executable('test_external_flags_ui', tray_sources, mail_ui_sources,
  'src/tests/test_external_flags_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources,  'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c',
  'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml, dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('external-flags-ui', python, args: [files('src/tests/test_external_flags_ui.py'), test_external_flags_ui, xvfb.full_path(), headless_wm], timeout: 110, is_parallel: false)
test_labels_store = executable('test_labels_store', 'src/tests/test_labels_store.c', 'src/store.c', dependencies: [dep_xml,dep_gio, dep_sqlite, dep_threads])
test('labels-store', test_labels_store)
test_labels_atomic = executable('test_labels_atomic', 'src/tests/test_labels_atomic.c',
  dependencies: [dep_xml, dep_gio, dep_sqlite, dep_threads])
test('labels-atomic', test_labels_atomic)
test_trash_store = executable('test_trash_store', 'src/tests/test_trash_store.c',
  dependencies: [dep_xml, dep_gio, dep_sqlite, dep_threads])
test('trash-store', test_trash_store)

test_labels_ui = executable('test_labels_ui', tray_sources, mail_ui_sources,
  'src/tests/test_labels_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources,  compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c',
  'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('labels-ui', python, args: [files('src/tests/test_labels.py'), test_labels_ui, xvfb.full_path(), headless_wm, '--ui'], timeout: 110, is_parallel: false)
test('trash-ui', python, args: [files('src/tests/test_trash.py'), test_labels_ui, xvfb.full_path(), headless_wm, '--ui'], timeout: 110, is_parallel: false)

# B3 durable drafts only: no transport, real account or UI dependency.
test_attachment = executable('test_attachment', 'src/tests/test_attachment.c', 'src/attachment.c', 'src/encoding.c',
  dependencies: dep_gio)
test('attachment', test_attachment)
test_rich_text = executable('test_rich_text', 'src/tests/test_rich_text.c', 'src/rich_text.c',
  dependencies: dep_gio)
test('rich-text', test_rich_text)
test_drafts = executable('test_drafts', 'src/tests/test_drafts.c', 'src/draft.c','src/threading.c', 'src/store.c', 'src/encoding.c', 'src/attachment.c',
  signature_sources,'src/recipients.c',
  dependencies: [dep_sqlite, dep_threads, dep_xml,dep_gio, dep_json])
test('drafts', test_drafts)
test_submission_store = executable('test_submission_store', 'src/tests/test_submission_store.c', 'src/draft.c', 'src/threading.c', 'src/encoding.c', 'src/attachment.c',
  signature_sources,'src/recipients.c',
  dependencies: [dep_sqlite, dep_threads, dep_xml, dep_gio, dep_json])
test('submission-store', test_submission_store)
test_accounts_store = executable('test_accounts_store', 'src/tests/test_accounts_store.c',
  dependencies: [dep_sqlite, dep_threads, dep_xml, dep_gio])
test('accounts-store', test_accounts_store)
test_accounts = executable('test_accounts', 'src/tests/test_accounts.c', 'src/accounts.c', 'src/store.c', 'src/config.c',
  dependencies: [dep_sqlite, dep_threads, dep_xml, dep_gio, dep_elementary])
test('accounts', test_accounts)
test_accounts_ui = executable('test_accounts_ui', tray_sources, mail_ui_sources,
  'src/tests/test_accounts_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources,  'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c',
  'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml, dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('accounts-ui', python, args: [files('src/tests/test_accounts_ui.py'), test_accounts_ui, xvfb.full_path(), headless_wm], timeout: 110, is_parallel: false)
test_submission_ui = executable('test_submission_ui', 'src/tests/test_submission_ui.c',
  'src/ui_compose.c', 'src/attachment_work.c', signature_io_sources, 'src/config.c', 'src/draft.c', 'src/draft_work.c', 'src/store.c', submission_sources, contact_sources,
  'src/google.c', 'src/oauth.c', 'src/secrets.c',
  dependencies: [dep_imap_tls, dep_sqlite, dep_threads, dep_xml, dep_gio, dep_json, dep_elementary, dep_curl, dep_secret])
test('submission-ui', python, args: [files('src/tests/test_submission_ui.py'), test_submission_ui, xvfb.full_path(), headless_wm], timeout: 100, is_parallel: false)
test_google_submission_ui = executable('test_google_submission_ui', tray_sources, mail_ui_sources,
  'src/tests/test_google_submission_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources,  'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c',
  'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml, dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('google-submission-ui', python, args: [files('src/tests/test_google_submission_ui.py'), test_google_submission_ui, xvfb.full_path(), headless_wm], timeout: 150, is_parallel: false)
test_draft_work = executable('test_draft_work', 'src/tests/test_draft_work.c', 'src/draft.c','src/threading.c', 'src/draft_work.c', 'src/store.c', 'src/encoding.c', 'src/attachment.c',
  signature_sources,'src/recipients.c',
  dependencies: [dep_sqlite, dep_threads, dep_xml,dep_gio, dep_json, dep_elementary])
test('draft-work', test_draft_work)

test_drafts_ui = executable('test_drafts_ui', tray_sources, mail_ui_sources,
  'src/tests/test_drafts_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('drafts-ui', xvfb, args: ['-a', '-s', '-screen 0 1280x1024x24', python.full_path(), files('src/tests/test_x11_ui.py'), headless_wm, test_drafts_ui], timeout: 40, is_parallel: false)

test_compose_guards = executable('test_compose_guards', tray_sources, mail_ui_sources, 'src/tests/test_compose_guards.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('compose-guards', xvfb, args: ['-a', '-s', '-screen 0 1280x1024x24', python.full_path(), files('src/tests/test_x11_ui.py'), headless_wm, test_compose_guards], timeout: 40, is_parallel: false)

test_compose_format_ui = executable('test_compose_format_ui', 'src/tests/test_compose_format_ui.c',
  'src/config.c', 'src/connection.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('compose-format-ui', xvfb, args: ['-a', '-s', '-screen 0 1280x1024x24', python.full_path(), files('src/tests/test_x11_ui.py'), headless_wm, test_compose_format_ui], timeout: 40, is_parallel: false)

test_recipients = executable('test_recipients', 'src/tests/test_recipients.c', 'src/recipients.c', dependencies: [dep_xml,dep_gio])
test('recipients', test_recipients)
test_smtp_multi = executable('test_smtp_multi', 'src/tests/test_smtp_multi.c', submission_sources, dependencies: [dep_imap_tls,dep_elementary,dep_xml,dep_gio,dep_json])
test('smtp-multi', python, args: [files('src/tests/test_smtp_multi.py'), test_smtp_multi], timeout: 40)
test_smtp_attachment = executable('test_smtp_attachment', 'src/tests/test_smtp_attachment.c', submission_sources, dependencies: [dep_imap_tls,dep_elementary,dep_xml,dep_gio,dep_json])
test('smtp-attachment', python, args: [files('src/tests/test_smtp_attachment.py'), test_smtp_attachment], timeout: 40)
test_smtp_rich = executable('test_smtp_rich', 'src/tests/test_smtp_rich.c', submission_sources, dependencies: [dep_imap_tls,dep_elementary,dep_xml,dep_gio,dep_json])
test('smtp-rich', python, args: [files('src/tests/test_smtp_rich.py'), test_smtp_rich], timeout: 40)
test_smtp_oauth = executable('test_smtp_oauth', 'src/tests/test_smtp_oauth.c', submission_sources, dependencies: [dep_imap_tls,dep_elementary,dep_xml,dep_gio,dep_json])
test('smtp-oauth', python, args: [files('src/tests/test_smtp_oauth.py'), test_smtp_oauth], timeout: 40)
test_threading = executable('test_threading', 'src/tests/test_threading.c', 'src/threading.c', dependencies: [dep_xml,dep_gio])
test('threading', test_threading)
test_reply_headers = executable('test_reply_headers', 'src/tests/test_reply_headers.c', 'src/message.c', dependencies: dep_elementary)
test('reply-headers', test_reply_headers)
reply_model_sources=files('src/reply.c','src/recipients.c','src/message.c','src/draft.c','src/threading.c','src/store.c','src/encoding.c','src/attachment.c') + signature_sources
test_reply = executable('test_reply', 'src/tests/test_reply.c', reply_model_sources,
  dependencies: [dep_xml,dep_gio,dep_json,dep_sqlite,dep_threads])
test('reply', test_reply)

test_reply_work = executable('test_reply_work', 'src/tests/test_reply_work.c', 'src/reply_work.c', reply_model_sources,
  dependencies: [dep_elementary,dep_gio,dep_xml,dep_json,dep_sqlite,dep_threads])
test('reply-work', test_reply_work)

test_reply_ui = executable('test_reply_ui', tray_sources, mail_ui_sources,
  'src/tests/test_reply_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources, 'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c', 'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml,dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('reply-ui', xvfb, args: ['-a', '-s', '-screen 0 1280x1024x24', python.full_path(), files('src/tests/test_x11_ui.py'), headless_wm, test_reply_ui], timeout: 40, is_parallel: false)

# Reviewed Qwen B7 foundation. Blocking storage is not called by the UI.
test_contacts = executable('test_contacts', 'src/tests/test_contacts.c', 'src/contacts.c',
  c_args: ['-Werror', '-Wextra', '-Wpedantic'], dependencies: dep_gio)
test('contacts', test_contacts)
test_contact_book = executable('test_contact_book', 'src/tests/test_contact_book.c',
  'src/contact_book.c', 'src/contacts.c', c_args: ['-Werror', '-Wextra', '-Wpedantic'],
  dependencies: [dep_gio, dep_sqlite, dep_threads])
test('contact-book', test_contact_book)

test_contact_work = executable('test_contact_work',
  'src/tests/test_contact_work.c', 'src/contact_work.c', 'src/contact_book.c', 'src/contacts.c',
  c_args: ['-Werror', '-Wextra', '-Wpedantic'],
  dependencies: [dependency('ecore', include_type: 'system'), dep_gio, dep_sqlite, dep_threads],
  link_args: ['-Wl,--wrap=eflmail_contact_book_open', '-Wl,--wrap=eflmail_contact_book_page'])
test('contact-work', test_contact_work, timeout: 20)

test_completion=executable('test_recipient_completion', 'src/tests/test_recipient_completion.c',
  'src/recipient_completion.c','src/recipients.c', dependencies: dep_gio)
test('recipient-completion',test_completion)

test_contacts_ui=executable('test_contacts_ui', tray_sources, mail_ui_sources,
  'src/tests/test_contacts_ui.c',
  'src/config.c','src/connection.c','src/sessions.c','src/imap.c','src/message.c',submission_sources,compose_sources,  'src/calendar.c','src/ui_calendar.c','src/feed.c','src/google.c','src/oauth.c','src/secrets.c',
  'src/store.c','src/history.c','src/search.c','src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls,dep_elementary,dep_curl,dep_xml,dep_gio,dep_json,dep_secret,dep_sqlite,dep_threads,dependency('x11')],
  link_args: ['-Wl,--wrap=eflmail_contact_book_open'])
test('contacts-ui',python,args: [files('src/tests/test_contacts_ui.py'),test_contacts_ui,xvfb.full_path(),headless_wm],timeout: 65,is_parallel: false)

attachment_work_test=executable('test_attachment_work',
  'src/tests/test_attachment_work.c','src/attachment_work.c','src/attachment.c',
  dependencies: [dep_elementary,dep_threads,dep_gio],link_args: ['-Wl,--wrap=read'])
test('attachment-work',attachment_work_test,timeout: 10)

attachment_load_ui=executable('test_attachment_load_ui',
  'src/tests/test_attachment_load_ui.c','src/ui_compose.c','src/attachment_work.c',signature_io_sources,contact_sources,
  'src/config.c','src/draft.c','src/draft_work.c','src/store.c',submission_sources,
  'src/google.c','src/oauth.c','src/secrets.c',
  dependencies: [dep_imap_tls,dep_sqlite,dep_threads,dep_xml,dep_gio,dep_json,dep_elementary,dep_curl,dep_secret],
  link_args: ['-Wl,--wrap=read'])
test('attachment-load-ui',xvfb,args: ['-a',attachment_load_ui],timeout: 15,is_parallel: false)

# Signature profiles and imported CID snapshots use disposable fixtures only.
test_signature=executable('test_signature','src/tests/test_signature.c',signature_sources,signature_io_sources,
  'src/attachment.c','src/encoding.c','src/recipients.c',
  dependencies: [dep_gio,dep_xml,dep_json,dep_curl,dep_elementary])
test('signature',test_signature)
test_signature_ui=executable('test_signature_ui','src/tests/test_signature_ui.c','src/message.c',
  'src/config.c', 'src/store.c','src/google.c','src/oauth.c','src/secrets.c',
  compose_sources,submission_sources,
  dependencies: [dep_imap_tls,dep_elementary,dep_gio,dep_xml,dep_json,dep_curl,dep_secret,dep_sqlite,dep_threads],link_args:['-Wl,--wrap=openat64'])
test('signature-ui',xvfb,args: ['-a','-s','-screen 0 1280x1024x24',python.full_path(),files('src/tests/test_x11_ui.py'),headless_wm,test_signature_ui],timeout:40,is_parallel:false)
test_signature_https=executable('test_signature_https','src/tests/test_signature_https.c',
  signature_sources,signature_io_sources,'src/attachment.c','src/encoding.c','src/recipients.c',
  dependencies:[dep_gio,dep_xml,dep_json,dep_curl,dep_elementary],link_args:['-Wl,--wrap=curl_easy_perform'])
test('signature-https',python,args:[files('src/tests/test_signature_https.py'),test_signature_https],timeout:40)

# Concurrent account lifecycle is independent from the selected UI view.
test_sessions=executable('test_sessions','src/tests/test_sessions.c','src/sessions.c',
  'src/config.c','src/connection.c','src/imap.c','src/message.c',
  dependencies:[dep_imap_tls,dep_elementary,dep_gio])
test('sessions',python,args:[files('src/tests/test_sessions.py'),test_sessions],timeout:80)

test_multi_ui = executable('test_multi_ui', tray_sources, mail_ui_sources, 'src/tests/test_multi_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources,
  'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c',
  'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml, dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('multi-ui',python,args:[files('src/tests/test_multi_ui.py'),test_multi_ui,xvfb.full_path(),headless_wm],timeout:65,is_parallel:false)

test('multi-network',python,args:[files('src/tests/test_multi_network.py'),test_multi_ui,xvfb.full_path(),headless_wm],timeout:155,is_parallel:false)

test_folder_directory=executable('test_folder_directory','src/tests/test_folder_directory.c',dependencies:[dep_sqlite,dep_threads,dep_xml,dep_gio])
test('folder-directory',test_folder_directory)

test_autoconfig=executable('test_autoconfig','src/tests/test_autoconfig.c','src/config.c',autoconfig_sources,
  dependencies:[dep_elementary,dep_gio,dep_curl,dep_xml,dep_json])
test('autoconfig',test_autoconfig,timeout:20)
test('autoconfig-network',python,args:[files('src/tests/test_autoconfig_network.py'),test_autoconfig],timeout:40)

test_account_wizard_ui = executable('test_account_wizard_ui', tray_sources, mail_ui_sources, 'src/tests/test_account_wizard_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources,
  'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c',
  'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml, dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('account-wizard-ui',python,args:[files('src/tests/test_account_wizard_ui.py'),test_account_wizard_ui,xvfb.full_path(),headless_wm],timeout:100,is_parallel:false)

test_google_add_ui = executable('test_google_add_ui', tray_sources, mail_ui_sources, 'src/tests/test_google_add_ui.c',
  'src/config.c', 'src/connection.c','src/sessions.c', 'src/imap.c', 'src/message.c', submission_sources, compose_sources,
  'src/calendar.c', 'src/ui_calendar.c', 'src/feed.c', 'src/google.c', 'src/oauth.c', 'src/secrets.c',
  'src/store.c', 'src/history.c', 'src/search.c', 'src/offline.c',
  dependencies: [dep_eldbus, dep_imap_tls, dep_elementary, dep_curl, dep_xml, dep_gio, dep_json, dep_secret, dep_sqlite, dep_threads, dependency('x11')])
test('google-add-ui',python,args:[files('src/tests/test_google_add_ui.py'),test_google_add_ui,xvfb.full_path(),headless_wm],timeout:85,is_parallel:false)

test_mail_table_ui=executable('test_mail_table_ui','src/tests/test_mail_table_ui.c','src/ui_mail_table.c',
  dependencies: [dep_elementary,dep_curl,dependency('x11')])
test('mail-table-ui',xvfb,args: ['-a','-s','-screen 0 1280x1024x24',python,files('src/tests/test_x11_ui.py'),headless_wm,test_mail_table_ui],timeout:30)

test_ui_preferences=executable('test_ui_preferences','src/tests/test_ui_preferences.c','src/ui_preferences.c',dependencies:[dep_ecore,dependency('glib-2.0'),dep_threads])
test('ui-preferences',test_ui_preferences)

# Keep desktop identifiers compatible with existing installations.
install_data('data/eflmail.desktop', install_dir: get_option('datadir') / 'applications')
