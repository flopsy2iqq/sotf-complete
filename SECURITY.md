# Security

## Report a problem

If you find something in sotf-complete that could harm the people who use it, please do not open a public issue. Use **Report a vulnerability** on the [Security page](https://github.com/flopsy2iqq/sotf-complete/security) of this repository. Only the maintainer sees such a report.

This is a hobby project of one person, so there is no promised response time. Only the latest release gets fixes.

## What the programs do on your PC

- `hid.dll` runs inside the game, with the rights of the game. It opens no network connections.
- `sotf-complete-setup.exe` writes only into the game folder you choose, and puts the log archive on your desktop. It downloads nothing, writes nothing into the registry and does not start with Windows. It asks for administrator rights only when the game folder cannot be written without them.
- Neither of them is signed. [docs/INSTALL.md](docs/INSTALL.md#windows-warns-about-the-program) shows how to check a download.

Get the mod only from the [release page](https://github.com/flopsy2iqq/sotf-complete/releases) of this repository. A copy from anywhere else may have been changed.
