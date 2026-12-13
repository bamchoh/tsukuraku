# Security

## Reporting a vulnerability

Please do not open a public issue for something that can be exploited. Use GitHub's private reporting instead:
**Security → Report a vulnerability** on this repository (<https://github.com/bamchoh/tsukuraku/security/advisories/new>).

Say what you found, in which version (commit), and how to reproduce it. A project file, a screen JSON or a short
script that shows the problem helps most.

What to expect (aims, not promises: this is a small project kept by one person):

- **A first answer within 14 days** of the report: that it was received, and whether it is taken as a vulnerability.
- **A fix as soon as it can be made.** There is no fixed deadline. A fix goes into `main` and into the next release, which
  comes out early for it when the problem is serious.
- **The advisory is published once the fix is released**, on this repository's Security tab (a GitHub Security Advisory).
  A CVE is requested through GitHub for a vulnerability that the released versions have. The reporter is named in it,
  unless they ask not to be.

## Supported versions

| Version | Security fixes |
| --- | --- |
| The newest release (and `main`) | yes |
| Older releases | no: update to the newest release (the README's "Changes since ..." says what to look at before) |

A fix is not carried back to an older release. The runtime on a device and the designer on the PC are updated together.

While the version is 0.x, a release may change how a project is read as well as fix a vulnerability: there are no releases
with security fixes alone. Whether 1.0 brings such patch releases, and for how long a release is supported, is decided at 1.0.

## What to keep in mind when using Tsukuraku

A project is a program, not a picture. It can write values to a PLC, send data to other machines, open ports and run
scripts on its own. Run only projects from people you trust, and look at what a project can do before you run it:

```
hml_runtime <project.json> --capabilities
```

See "A project somebody else made" in the README for what the runtime and the designer do to limit a project, and what
they cannot.

## Known limitations

- **Secrets are stored unencrypted on the device and the PC**, protected only by file access rights (the owner alone):
  the private keys of the device and the designer (`device.key`, `designer.key`: deploy, and the certificate of the
  encrypted remote display), and the passwords in `project.local.json` (mail, uploads, the remote display, OPC UA).
  Anybody who can read these files - for example by taking the SD card out of a Raspberry Pi - can read them and pose as
  the device. Keep the device physically closed; delete its keys and `project.local.json` before giving it away.
  Encrypting them at rest is discussed in #629.

日本語: 悪用できる問題は、公開の issue ではなく、このリポジトリの **Security → Report a vulnerability** から知らせてください。
目安（約束ではありません）: 受け取りの返事は 14 日以内、修正はできるだけ早く出します。修正を出したら advisory を公開し、
リリース済みの版にある脆弱性には GitHub 経由で CVE を取ります。サポートするのは最新のリリースだけで、古い版には戻しません。
プロジェクトは絵ではなくプログラムです。信頼できる人のプロジェクトだけを動かし、動かす前に
`hml_runtime <project.json> --capabilities` で、そのプロジェクトができることを確かめてください。
既知の制限: 装置と PC の秘密鍵（`device.key`、`designer.key`）と、`project.local.json` のパスワード（メール、アップロード、
遠隔表示、OPC UA）は、暗号化せずに保存しています。守っているのはファイルの権限だけです。Raspberry Pi の SD カードを抜けば読めるので、
装置は開けられない場所に置き、人に譲る前に鍵と `project.local.json` を消してください。保存時の暗号化は #629 で検討しています。
