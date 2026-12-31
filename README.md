<p align="center"><img src="docs/logo.png" alt="vKeep logo: a padlock whose body is a clock" width="128"></p>

# vKeep

[![CI](https://github.com/Hypotew/vKeep/actions/workflows/ci.yml/badge.svg)](https://github.com/Hypotew/vKeep/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

**The Linux console lock that tells you who tried to get in.**

vKeep protects your consoles while you are away. In the spirit of `vlock`, it stays simple to use, with
a polished screen on top. And if someone tries their luck, it logs the attempt and takes their picture.

![The vKeep lock screen](docs/screenshot.png)

## Features

- **All your consoles protected**: with `-a`, switching to another virtual console is impossible.
- **Photos of attempts**: with `-a`, every wrong password and every refused console switch triggers a
  photo, using an automatically detected webcam.
- **Alerts on your phone**: locking, attempts (with the photo) and unlocking show up live in a Discord
  channel, wherever you are.
- **A report when you return**: as soon as you unlock, you see what happened while you were away.
- **A screen that is nice to look at**: gradient logo, large clock, and a display that adapts to both
  the console and graphical terminals.
- **No special privileges**: vKeep runs under your account and checks the password through PAM, the
  standard Linux authentication system.
- **A lock that does not depend on the camera**: if the webcam is missing or broken, the lock stays
  active and unlocks normally.

## Installation

Download the latest archive from the [Releases](https://github.com/Hypotew/vKeep/releases) page, then:

```sh
tar xzf vkeep-*-linux-x86_64.tar.gz
cd vkeep-*-linux-x86_64
scripts/install.sh
```

The script installs `ffmpeg` if it is missing (`--no-camera` to skip it), then `vkeep` and its PAM
file. It asks for your password when needed. To remove everything, run `scripts/uninstall.sh`, adding
`--purge` to also delete your photos, your log and your alert configuration.

The archive is built for recent x86_64 Linux systems. If the binary does not start on yours, or if you
would rather compile it yourself, install from source:

```sh
git clone https://github.com/Hypotew/vKeep.git
vKeep/scripts/install.sh
```

## Usage

| Command | Effect |
|---|---|
| `vkeep` | Locks the current console |
| `vkeep -a` | Locks all virtual consoles and photographs attempts |
| `vkeep -a --camera=/dev/video2` | Same, with the webcam of your choice |
| `vkeep --test-notify` | Sends a test message to your Discord channel |

To unlock, type your account password. `vkeep -a` must be run from a virtual console (`Ctrl-Alt-F3`,
for example), not from a graphical terminal.

vKeep and its install scripts follow your system language: French on a French system, English otherwise.

## Discord alerts

vKeep can alert you on your phone, through the Discord app:

1. Create a private Discord server, with a channel for vKeep.
2. In the channel settings, go to **Integrations** › **Webhooks** › **New Webhook**, then
   **Copy Webhook URL**.
3. Save it so that only you can read it:

   ```sh
   mkdir -p ~/.config/vkeep
   echo 'discord_webhook = https://discord.com/api/webhooks/…' > ~/.config/vkeep/config
   chmod 600 ~/.config/vkeep/config
   vkeep --test-notify
   ```

4. To be notified of every message, set the channel's notifications to **All Messages**.

You then receive a message on locking, one for each attempt (with its photo when `-a` takes one), and
one on unlocking with the report. Messages are sent in the background: without a network connection,
the lock works exactly the same, and errors are logged in `notify-errors.log`.

Anyone who knows the webhook URL can post to your channel, so keep it to yourself. If it leaks, delete
the webhook in Discord and create a new one.

## Your data

The photos and the `attempts.log` file stay on your machine, in `~/.local/state/vkeep/`, a directory
only you can access. vKeep never deletes them: clearing them out is up to you.

Without Discord alerts, nothing leaves your machine. With them, messages and photos of attempts are
also sent to Discord, and kept on its servers like any other message in the channel.

Photographing people without their knowledge may be illegal. Inform the people concerned, and check the
rules that apply before using `-a` anywhere other than at home.

## What vKeep does not protect

Like any software lock, vKeep has its limits:

- **The graphical session**: vKeep protects consoles. In a graphical terminal, only that window is
  locked, and the rest of your desktop remains accessible.
- **Physical access**: someone at the machine can always power it off or restart it. That does not open
  your session, but unsaved work is lost, with no photo or trace.
- **Kernel shortcuts**: depending on your configuration, `Ctrl-Alt-Del` can restart the machine, and
  `SysRq` can kill vKeep. For a stronger lock, keep `SysRq` restricted (`kernel.sysrq=16`) and disable
  the shortcut with `sudo systemctl mask ctrl-alt-del.target`.
- **Your own account**: a program running under your account, for example over SSH, can stop vKeep.

## Development

```sh
make test       # tests in a pseudo-terminal
make coverage   # same tests, failing below 80% line coverage (requires uv)
make vm-test    # real consoles in a QEMU VM
```

## License

Distributed under the [MIT](LICENSE) license.
