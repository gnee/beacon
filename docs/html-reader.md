# HTML reader design and verification gate

A7 validated the installed WebKitGTK 4.1 engine in a separate helper window.
B0 now uses an owned X11 child socket in the main reading pane: only the WebKit
surface is GTK, and all buttons, image permissions, link confirmation and status
are Elementary/EFL. It remains a separate process, not a WebKit library loaded
into the EFL host. The helper is ephemeral and scoped to one message; changing
message/account or closing the mail window ends its lifetime. Plain text remains
available when embedding is unsupported. Wayland embedding is unverified.

The prototype must pass all of these before HTML reading is marked accepted:

- Maintained WebKit engine renders representative tables, inline CSS, links and
  MIME CID images on the actual desktop. Handwritten HTML subsets do not qualify.
- Scripts, document JS attributes, frames, objects, forms, media, persistent
  website storage and local-file access disabled before loading content.
- A response-header CSP denies all resources by default, allowing inline mail
  styling and controlled CID/data images. An independent WebProcess request
  interceptor denies network and files even if HTML tries to weaken its policy.
- Explicit message consent permits HTTP(S) images; other remote content stays
  denied by CSP. No automatic external navigation, downloads or permissions.
  Links require user activation and a separate Open externally confirmation.
- Account-scoped approved-sender preferences use a strict address, private local
  persistence and a clear statement that From is not an authenticated identity.
  Preferences and per-message consent never transfer to a different sender/account.
- Synthetic hostile resources and redirects monitored on loopback prove actual
  default denial, opt-in and message switching; process-tree resource use is
  measured separately from the EFL process. No agreed numerical budget is assumed.

WebKit's [WebPage send-request signal](https://webkitgtk.org/reference/webkit2gtk-web-extension/2.42.4/signal.WebPage.send-request.html)
can cancel requests and observes redirect targets. This API description does not
by itself establish that the prototype's network controls work. Record measured
results and remaining limits in PROGRESS.md.

## Implemented behavior and local evidence

The helper is `eflmail-html-view`, with `libeflmail-html-filter.so` installed in
`libdir/eflmail`. Build-tree launching finds sibling binaries/modules. No account
secrets or raw cache paths enter the renderer: a bounded JSON bundle of decoded
HTML, CID image bytes, account binding and From address travels over stdin from
an Ecore worker. All EFLMAIL_ environment overrides, including credentials, are
removed before spawning; a synthetic worker-launch test verifies the boundary.
The helper uses memory streams and an ephemeral WebKit context.
The app's `--surface XID` mode has no GTK controls. A private newline JSON channel
carries state (64 KiB maximum) and explicit EFL actions (32 KiB maximum), with
bounded queues. The renderer independently rechecks permissions, offline state
and the selected URI on confirmation. Renderer state never triggers an external
launch or consent in the app. Link target text stays visible in an escaped EFL
label independently of image-policy status. Legacy standalone GTK controls remain
only in the reference helper/testing path, not the normal application fallback.
Ecore owns renderer exit status; posix_spawn registers on its loop, with pidfd
cancellation and closefrom(3) descriptor isolation. Bundle and pipe I/O stays on
the worker. Environment/descriptor boundary, command framing, lifecycle and the
ten embedded protection scenarios have separate synthetic tests.
CID raster images support PNG/JPEG/GIF/WebP/AVIF; SVG/other attachment types remain
available for explicit save rather than active embedded rendering.

Default-deny policy is acknowledged by the WebProcess before displaying mail.
Scripts and JavaScript markup stay disabled; CSP is an HTTP response header that
message meta tags cannot relax. Its sandbox denies scripts and automatic features
including meta refresh, while preserving user-activated link offers
([HTML Standard](https://html.spec.whatwg.org/multipage/semantics.html)).
HTML style/layout uses WebKit; external styles,
fonts, frames, objects, forms, media, downloads and local files remain denied.
Image-only consent enables HTTP(S) images and CSS image backgrounds; redirects are
checked again, URL credentials rejected, cookies disabled and credential/referrer
headers removed. Only internal main-document load/reload is accepted automatically.
A user-activated HTTP(S) link offers its full URI and a separate external-open
button. Other link schemes are denied. No browser is opened automatically.

Sender approvals are private 0600 `html-senders.ini` preferences, keyed by an
account/address SHA256 binding. Ambiguous From addresses cannot be approved.
The UI states From is not verified. Approving/unchecking affects future messages;
current-message image consent is separate. Explicit offline always overrides
approval and disables remote-image loading. Selecting another message/account
or closing the EFL window cancels the sole helper process and its worker.

Software painting is selected: actual desktop GBM buffer allocation failed with
the default accelerated path, producing a blank window despite a valid internal
snapshot. The actual desktop-window capture after the fix shows the table, inline
styling, text and green CID image. Internal snapshots alone are not visual proof.
Artifacts: `/tmp/eflmail-a7-input/html-default.png.window.ppm` and
`html-process-metrics.json` (temporary validation files, not user mail).

The native Xvfb fixture passes ten scenarios: nonpersistent image consent,
subsequent default block, sender approval/revocation, other sender/account and
offline isolation, missing-filter fail-closed, user-activated link confirmation,
strict HTTP endpoint/header monitoring and no surviving child processes. Xvfb
fonts differ from the desktop; its stable native link target uses explicit CSS
bounds. A subsequent user-assisted manual check on Enlightenment passed all
five stages: window activation and full layout visibility; embedded green image
visible with remote blue image absent; link click offers the exact loopback URI
and enables external-open without launching a browser; explicit image-load button
displays the blue image; normal window close. The local HTTP monitor recorded
only `/remote.png`, and the helper exited 0. No automatic clicks were injected.

This completes A7's outstanding desktop interaction gate. The earlier failed
XTest activation/click sequence is an automated-injection discrepancy which did
not reproduce with the user's manual actions; its exact cause remains unresolved.
No code or renderer protections were changed for this acceptance. Existing
Xvfb tests separately establish sender/account/offline isolation and hostile
resource blocking. Private GIO recorder tests verify external-link and attachment
dispatch; installed user browser interoperability remains untested. Subsequent
A8 user-assisted Gmail checks validated selected-message HTML layout, offline
reading and remote-image consent/denial; this is not all real-world MIME layouts.

A benign, actual-desktop capture-only run generated zero HTTP requests. Whole
helper tree peak RSS sum: 394,088 KiB (shared pages counted more than once);
readable PSS peak: 216,955 KiB with one unreadable process, so PSS is incomplete.
Eight processes at peak; idle CPU was 0.35% of one core over 2.83 seconds after
warm-up; zero surviving children. These are one fixture/environment measurement,
not an agreed performance budget or evidence of lower memory than Thunderbird.
The engine cost is substantial; it exists only while the explicit HTML window
is open. A second benign desktop fixture measured the **EFL application plus its actual
HTML helper and all descendants**: peak RSS sum 438,908 KiB, complete sampled PSS
240,751 KiB (no unreadable process), nine processes, idle 0.35% of one core over
2.86 seconds after warm-up, zero survivors. This fixture uses
`EFLMAIL_MEASURE_RENDERER=1 build/test_mime_ui` and
`/tmp/eflmail-a7-ui/combined-process-metrics.json`. It keeps the synthetic HTML
window open long enough to sample, then verifies cancellation. RSS includes
shared-page duplication; the measurement is a short fixture run, not a budget
or a long-term stability claim.

The request-filter shared module is not sanitizer-instrumented when loaded into
vendor WebKit subprocesses; its same C gate is covered by the separate instrumented
`html-filter` unit. Main application, MIME/storage workers and helper UI are built
with the selected normal/sanitizer configurations. No sandbox setting is disabled
for tests and no system packages are changed.
