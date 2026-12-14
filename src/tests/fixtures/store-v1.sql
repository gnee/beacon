-- Historical A2 schema 1: nonsecret account metadata only.
PRAGMA application_id=1162235212;
PRAGMA user_version=1;
CREATE TABLE accounts(
 id TEXT PRIMARY KEY CHECK(length(id)=32 AND id NOT GLOB '*[^0-9a-f]*'),
 label TEXT NOT NULL, provider INTEGER NOT NULL CHECK(provider IN(0,1)),
 username TEXT NOT NULL, imap_host TEXT NOT NULL,
 imap_port INTEGER NOT NULL CHECK(imap_port BETWEEN 1 AND 65535),
 imap_tls INTEGER NOT NULL CHECK(imap_tls IN(0,1)), smtp_host TEXT NOT NULL,
 smtp_port INTEGER NOT NULL CHECK(smtp_port BETWEEN 1 AND 65535),
 smtp_tls INTEGER NOT NULL CHECK(smtp_tls IN(0,1))
) STRICT;
INSERT INTO accounts VALUES(
 '11111111111111111111111111111111','Legacy synthetic',0,'legacy@example.invalid',
 'imap.example.invalid',993,1,'smtp.example.invalid',465,1
);
