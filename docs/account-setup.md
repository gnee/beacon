# Automatic account setup

Open **Add/configure…**, enter the complete email address and password, then
choose **Connect and save account**. The native Elementary wizard searches:

1. Matching server/identity metadata in the default Thunderbird profile.
2. Thunderbird's HTTPS ISPDB service, using only the address domain.
3. HTTPS autoconfig endpoints on the provider's domain.

Thunderbird lookup reads profiles.ini and whitelisted prefs.js values only. It
does not execute JavaScript, import messages, read saved Thunderbird passwords,
or access its login/key databases. The password comes from the wizard. Metadata
is copied into eflmail's own profile; subsequent startup does not depend on
Thunderbird remaining installed or retaining those settings.

Provider requests contain the domain only, never the entered password or full
email address. HTTPS verification stays enabled, redirects are not followed,
response size and request time are bounded, and XML external entities/DTDs are
rejected. The discovery worker performs no IMAP login or SMTP submission. After
saving and registering the profile, the normal account session connects over
verified TLS. Closing setup cancels discovery without registering a new account.

Gmail/googlemail addresses show **Continue with Google** instead of a password
field. The primary action opens browser sign-in, including when retrying a saved
account; Google Workspace discovery follows the same flow. Progress and errors
remain visible in the dialog. Saved-account connection controls remain in Advanced.
A Google password is never persisted as a generic IMAP password.

When another Google account is already configured, setup can reuse its protected
OAuth application registration (client ID and client secret). This lookup runs on
a worker and validates its saved identity. The existing account's refresh token
is never copied or refreshed for the new account: each account receives its own
browser consent and grant. Explicit client configuration in Advanced takes
priority. The first Google account still requires an application registration.
Retrying an existing account preserves its account ID and cached mail.

The supported generic setup uses implicit SSL/TLS for both IMAP and SMTP,
password authentication, and the same complete email address as both usernames
and sending identity. Ordinary ASCII email addresses and DNS server names are
supported. STARTTLS-only providers, different incoming/outgoing usernames and
non-Google OAuth require further protocol/identity work. Unsupported or
conflicting discovered settings show an error instead of guessing. Advanced
settings allow verified implicit-TLS hostnames and ports to be entered directly;
opening an existing configuration remains available for earlier accounts.

Generic credentials are saved in an owner-only profile under the application's
profiles directory (directory mode0700, files0600). password_base64 preserves
literal spaces, # and other special characters; it is encoding, not encryption.
The account registry contains the profile reference, not the password. Repeating
setup for an existing account updates its password atomically at the same path,
keeps its identity/cache, and reconnects. Cancelled updates preserve the existing
profile. Once registration is queued, its private file is retained even on a
later error: the registry may already have committed its reference. This allows
recovery rather than leaving a saved account pointing at a deleted credential
file. Do not copy private profiles into source control or shared logs.

Local acceptance covers metadata parsing, malformed/oversize XML, verified and
rejected HTTPS certificates, cancellation, private profile persistence and update,
and native email/password add, wrong-password correction, restart without
Thunderbird preferences cancel and partial registration failure. All tests use disposable profiles and local
servers. Actual provider login/sending and physical-desktop review are separate
acceptance checks.

Protocol references: [Thunderbird autoconfig repository](https://github.com/thunderbird/autoconfig)
and [Thunderbird XML reader](https://github.com/mozilla/releases-comm-central/blob/master/mail/components/accountcreation/modules/readFromXML.sys.mjs).

## Separate provider acceptance

On the actual desktop, use the wizard with the provider's address and password.
Check that the discovered IMAP/SMTP hostnames, ports and SSL/TLS mode match the
provider's documented settings, that the server certificate is accepted, and
that the expected folder tree and one selected message appear. Restart and check
that the same account reconnects without address re-entry. Reject a bad password
and correct it through setup, preserving the existing account and cache. Check
that other configured accounts continue receiving mail during that failure.

For an explicitly authorized test send, verify the intended From identity,
recipient, MIME content and attachments at the destination, and confirm the
provider's advertised SMTP authentication is supported. A successful IMAP login
alone does not validate SMTP sending or resolve a certificate-chain failure.
