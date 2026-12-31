#!/usr/bin/env python3
"""Tests the release archive and the install scripts, in a throwaway directory.

A fake sudo runs commands as the current user, and DESTDIR keeps everything in that directory.
"""
import os
import pty
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
failures = []


def check(name, condition, detail=""):
    print(f"{'ok  ' if condition else 'FAIL'} {name}" + (f" : {detail}" if detail and not condition else ""), flush=True)
    if not condition:
        failures.append(name)


def run(args, env, input_text=None):
    result = subprocess.run(args, env=env, capture_output=True, text=True, input=input_text)
    return result.returncode, result.stdout + result.stderr


def accented(text):
    """French text left in an English display."""
    return any(c in "éèêàçùîôÉÀ«»" for c in text)


def mode(path):
    return os.stat(path).st_mode & 0o7777


def run_in_terminal(args, env):
    """Runs a script in a pseudo-terminal, to exercise the full display."""
    master, slave = pty.openpty()
    process = subprocess.Popen(args, env=env, stdin=slave, stdout=slave, stderr=slave)
    os.close(slave)
    output = b""
    while True:
        try:
            data = os.read(master, 65536)
        except OSError:
            break
        if not data:
            break
        output += data
    os.close(master)
    return process.wait(), output.decode(errors="replace")


def main():
    with tempfile.TemporaryDirectory() as tmp:
        shims = os.path.join(tmp, "shims")
        os.mkdir(shims)
        with open(os.path.join(shims, "sudo"), "w") as f:
            f.write('#!/bin/bash\n[[ $1 == -* ]] && exit 0\nexec "$@"\n')
        os.chmod(os.path.join(shims, "sudo"), 0o755)

        dest = os.path.join(tmp, "dest")
        state = os.path.join(tmp, "state")
        env = {"PATH": f"{shims}:{os.environ['PATH']}", "HOME": tmp, "DESTDIR": dest, "XDG_STATE_HOME": state,
               "LANG": "C.UTF-8", "TERM": "xterm-256color", "CXX": os.environ.get("CXX", "g++")}
        # LC_MESSAGES alone: the French locale does not have to exist on the machine.
        french = dict(env, LC_MESSAGES="fr_FR.UTF-8")
        binary = os.path.join(dest, "usr/local/bin/vkeep")
        pam = os.path.join(dest, "etc/pam.d/vkeep")

        # A copy of the repository: the version built into the archive must not pollute build/.
        source = os.path.join(tmp, "source")
        shutil.copytree(ROOT, source, ignore=shutil.ignore_patterns(".git", "build", "__pycache__"))
        code, output = run(["make", "-C", source, "-j8", "VERSION=9.9.9", "dist"], env)
        check("make dist construit l'archive", code == 0, output[-400:])
        archive = os.path.join(source, "build/dist/vkeep-9.9.9-linux-" + os.uname().machine + ".tar.gz")
        check("make dist donne une empreinte", os.path.exists(archive + ".sha256"))

        extract = os.path.join(tmp, "extract")
        with tarfile.open(archive) as tar:
            tar.extractall(extract, filter="tar")
        unpacked = os.path.join(extract, os.listdir(extract)[0])
        for needed in ("build/vkeep", "pam/vkeep", "scripts/install.sh", "scripts/uninstall.sh",
                       "scripts/lib/ui.sh", "scripts/lib/i18n.sh", "LICENSE", "README.md"):
            check(f"l'archive contient {needed}", os.path.exists(os.path.join(unpacked, needed)))
        check("l'archive ne contient pas les sources", not os.path.exists(os.path.join(unpacked, "src")))

        # Installing from the archive
        code, output = run([os.path.join(unpacked, "scripts/install.sh"), "--no-deps", "--no-camera"], env)
        check("install.sh réussit depuis l'archive", code == 0, output[-500:])
        check("install.sh annonce la version de l'archive", "vKeep 9.9.9" in output, output[:200])
        check("n'a pas compilé depuis l'archive", "binary from the archive" in output, output[:300])
        check("install.sh est en anglais hors d'un système français", not accented(output), output)
        check("installe le binaire", os.path.exists(binary) and mode(binary) == 0o755)
        check("le binaire n'a pas de setuid", os.path.exists(binary) and not mode(binary) & 0o6000)
        check("installe le fichier PAM", os.path.exists(pam) and mode(pam) == 0o644)
        check("le fichier PAM n'utilise pas system-auth", "system-auth" not in
              "".join(l for l in open(pam) if not l.startswith("#")))
        code, output = run([binary, "--version"], env)
        check("le binaire installé donne sa version", code == 0 and "9.9.9" in output, output)
        code, _ = run([os.path.join(unpacked, "scripts/install.sh"), "--no-deps", "--no-camera"], env)
        check("install.sh peut être relancé", code == 0)

        # Uninstalling: photos are kept, except with --purge
        os.makedirs(os.path.join(state, "vkeep"))
        photo = os.path.join(state, "vkeep", "photo.jpg")
        open(photo, "w").close()
        config = os.path.join(tmp, ".config", "vkeep", "config")
        os.makedirs(os.path.dirname(config))
        open(config, "w").close()
        uninstall = os.path.join(unpacked, "scripts/uninstall.sh")
        code, output = run([uninstall], env)
        check("uninstall.sh réussit", code == 0, output[-400:])
        check("uninstall.sh est en anglais hors d'un système français", not accented(output), output)
        check("retire le binaire et le fichier PAM", not os.path.exists(binary) and not os.path.exists(pam))
        check("garde les photos par défaut", os.path.exists(photo))
        check("garde la configuration des alertes par défaut", os.path.exists(config))
        code, _ = run([uninstall], env)
        check("uninstall.sh peut être relancé", code == 0)
        code, _ = run([uninstall, "--purge"], env, input_text="n\nn\n")
        check("--purge respecte un refus", code == 0 and os.path.exists(photo) and os.path.exists(config))
        code, _ = run([uninstall, "--purge"], env, input_text="y\nn\n")
        check("--purge supprime après confirmation", code == 0 and not os.path.exists(photo) and os.path.exists(config))
        os.makedirs(os.path.join(state, "vkeep"))
        code, _ = run([uninstall, "--purge", "--yes"], env)
        check("--purge --yes ne demande rien", code == 0 and not os.path.exists(os.path.join(state, "vkeep"))
              and not os.path.exists(os.path.dirname(config)))

        # From source
        code, output = run([os.path.join(source, "scripts/install.sh"), "--no-deps", "--no-camera"], env)
        check("install.sh réussit depuis les sources", code == 0 and os.path.exists(binary), output[-500:])
        check("indique la compilation locale", "local build" in output, output[:300])
        run([os.path.join(source, "scripts/uninstall.sh")], env)

        # Full display in a terminal, with the logo and summary
        code, output = run_in_terminal([os.path.join(unpacked, "scripts/install.sh"), "--no-deps", "--no-camera"], env)
        check("affichage complet dans un terminal", code == 0 and "██╗" in output and "[4/4]" in output
              and "╭" in output and "vKeep is installed" in output, output[-400:])
        code, output = run_in_terminal([uninstall], env)
        check("désinstallation complète dans un terminal", code == 0 and "vKeep is uninstalled" in output, output[-300:])

        # French system
        install = os.path.join(unpacked, "scripts/install.sh")
        code, output = run_in_terminal([install, "--no-deps", "--no-camera"], french)
        check("install.sh en français", code == 0 and "vKeep est installé" in output and "Ta machine" in output
              and "Your machine" not in output, output[-400:])
        os.makedirs(os.path.join(state, "vkeep"))
        code, output = run([uninstall, "--purge"], french, input_text="o\n")
        check("uninstall.sh en français, confirmé par « o »", code == 0 and "vKeep est désinstallé" in output
              and not os.path.exists(os.path.join(state, "vkeep")), output[-400:])
        for script in (install, uninstall):
            name = os.path.basename(script)
            code, output = run([script, "--help"], env)
            check(f"{name} --help en anglais", code == 0 and "Usage: " in output and not accented(output), output)
            code, output = run([script, "--help"], french)
            check(f"{name} --help en français", code == 0 and "Usage : " in output, output)
        _, output = run([install, "--help"], dict(french, LC_ALL="C.UTF-8"))
        check("LC_ALL passe avant LC_MESSAGES", "Usage: " in output, output)
        _, output = run([install, "--help"], dict(env, LC_MESSAGES="de_DE.UTF-8"))
        check("une autre langue donne l'anglais", "Usage: " in output, output)

        # Error cases, without installing anything
        code, output = run([os.path.join(unpacked, "scripts/install.sh"), "--inconnu"], env)
        check("rejette une option inconnue", code == 2 and not os.path.exists(binary))
        code, output = run([uninstall, "--inconnu"], env)
        check("uninstall rejette une option inconnue", code == 2)

        broken = os.path.join(tmp, "broken")
        shutil.copytree(unpacked, broken)
        with open(os.path.join(broken, "build/vkeep"), "w") as f:
            f.write("#!/bin/false\n")
        code, output = run([os.path.join(broken, "scripts/install.sh"), "--no-deps", "--no-camera"], env)
        check("refuse un binaire qui ne démarre pas", code == 1 and "install from source" in output and not os.path.exists(binary), output[-300:])

        empty = os.path.join(tmp, "empty")
        shutil.copytree(unpacked, empty)
        os.remove(os.path.join(empty, "build/vkeep"))
        code, output = run([os.path.join(empty, "scripts/install.sh"), "--no-deps"], env)
        check("signale une archive incomplète", code == 1 and "incomplete" in output, output)

    print(f"\n{len(failures)} échec(s)" if failures else "\nTous les tests passent")
    sys.exit(1 if failures else 0)


main()
