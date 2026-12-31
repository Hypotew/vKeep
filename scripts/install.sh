#!/usr/bin/env bash
# Installs vKeep, from source or from a release archive. See usage below, or --help.
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=lib/i18n.sh
. "$HERE/scripts/lib/i18n.sh"

usage() {
    if [[ $UI_LANG == fr ]]; then
        cat <<'HELP'
Installe vKeep, depuis les sources ou depuis une archive de release.

Usage : scripts/install.sh [--no-camera] [--no-deps]
  --no-camera   n'installe pas ffmpeg : vkeep -a fonctionnera, sans photo
  --no-deps     n'installe aucun paquet (à toi de fournir ce qui manque)

Ce que le script fait (rien d'autre) :
  1. les paquets qui manquent : ffmpeg et, depuis les sources, le compilateur et les en-têtes PAM ;
  2. depuis les sources : la compilation ;
  3. /usr/local/bin/vkeep et /etc/pam.d/vkeep (PREFIX change le premier).

scripts/uninstall.sh annule tout ça, sauf les paquets.
HELP
    else
        cat <<'HELP'
Installs vKeep, from source or from a release archive.

Usage: scripts/install.sh [--no-camera] [--no-deps]
  --no-camera   does not install ffmpeg: vkeep -a will work, without photos
  --no-deps     does not install any package (you provide whatever is missing)

What the script does (nothing else):
  1. missing packages: ffmpeg and, from source, the compiler and PAM headers;
  2. from source: the build;
  3. /usr/local/bin/vkeep and /etc/pam.d/vkeep (PREFIX changes the former).

scripts/uninstall.sh undoes all of this, except the packages.
HELP
    fi
}

CAMERA=1
DEPS=1
for arg in "$@"; do
    case "$arg" in
        --no-camera) CAMERA=0 ;;
        --no-deps) DEPS=0 ;;
        -h|--help) usage; exit 0 ;;
        *) msg "Unknown option: $arg (see --help)" "Option inconnue : $arg (voir --help)" >&2; exit 2 ;;
    esac
done

if ((EUID == 0)); then
    msg "Run this script from your own account, without sudo: it will ask for it when needed." \
        "Lance ce script avec ton compte, sans sudo : il le demandera quand il en aura besoin." >&2
    exit 1
fi

UI_LOG_NAME=install
# shellcheck source=lib/ui.sh
. "$HERE/scripts/lib/ui.sh"

DESTDIR="${DESTDIR:-}"
PREFIX="${PREFIX:-/usr/local}"
BINARY="$HERE/build/vkeep"
FROM_SOURCE=0
[[ -f $HERE/src/main.cpp ]] && FROM_SOURCE=1
if ((!FROM_SOURCE)) && [[ ! -x $BINARY ]]; then
    msg "Neither sources nor binary in $HERE: incomplete archive?" \
        "Ni sources ni binaire dans $HERE : archive incomplète ?" >&2
    exit 1
fi

FAMILY=""
if [[ -r /etc/os-release ]]; then
    # shellcheck disable=SC1091
    . /etc/os-release
    FAMILY="${ID:-} ${ID_LIKE:-}"
fi

if ((FROM_SOURCE)); then
    ui_banner "$(msg "Installation from source" "Installation depuis les sources")"
else
    ui_banner "Installation · $("$BINARY" --version 2>/dev/null || msg "unknown version" "version inconnue")"
fi
ui_steps 4

# --- 1. your machine ----------------------------------------------------------------------
ui_step "$(msg "Your machine" "Ta machine")"
ui_kv "$(msg "System" "Système")" "${PRETTY_NAME:-$(msg unknown inconnu)} · $(msg kernel noyau) $(uname -r)"
ui_kv "Source" "$( ((FROM_SOURCE)) && msg "local build" "compilation locale" || msg "binary from the archive" "binaire de l'archive")"
if ((CAMERA)); then
    if compgen -G "/dev/video*" >/dev/null; then
        ui_kv "Webcam" "$(msg "detected, photos with vkeep -a" "détectée, photos avec vkeep -a")"
    else
        ui_kv "Webcam" "$(msg "none for now, vkeep -a will work without photos" "aucune pour l'instant, vkeep -a marchera sans photo")"
    fi
else
    ui_kv "Webcam" "$(msg "no (--no-camera)" "non (--no-camera)")"
fi

# --- 2. packages --------------------------------------------------------------------------
ui_step "$(msg "Packages" "Paquets")"
MISSING=()
needs_build_tools() { ((FROM_SOURCE)); }
if needs_build_tools; then
    command -v make >/dev/null || MISSING+=(make)
    command -v g++ >/dev/null || command -v clang++ >/dev/null || MISSING+=(g++)
    [[ -f /usr/include/security/pam_appl.h ]] || MISSING+=(pam-headers)
fi
if ((CAMERA)) && ! command -v ffmpeg >/dev/null; then
    MISSING+=(ffmpeg)
fi

if ((${#MISSING[@]} == 0)); then
    ui_ok "$(msg "Nothing to install" "Rien à installer")"
elif ((!DEPS)); then
    ui_warn "$(msg "Packages not installed (--no-deps): ${MISSING[*]}" "Paquets non installés (--no-deps) : ${MISSING[*]}")"
else
    PACKAGES=()
    for item in "${MISSING[@]}"; do
        case "$item:$FAMILY" in
            make:*) PACKAGES+=(make) ;;
            g++:*arch*) PACKAGES+=(gcc) ;;
            g++:*) PACKAGES+=(g++) ;;
            pam-headers:*arch*) PACKAGES+=(pam) ;;
            pam-headers:*) PACKAGES+=(libpam0g-dev) ;;
            ffmpeg:*) PACKAGES+=(ffmpeg) ;;
        esac
    done
    if [[ $FAMILY == *arch* ]]; then
        INSTALL=(sudo pacman -S --needed --noconfirm "${PACKAGES[@]}")
    elif [[ $FAMILY == *debian* || $FAMILY == *ubuntu* ]]; then
        INSTALL=(sudo apt-get install -y "${PACKAGES[@]}")
    else
        ui_err "$(msg "Unrecognized distribution: install ${MISSING[*]} manually, then run again with --no-deps." "Distribution non reconnue : installe à la main ${MISSING[*]}, puis relance avec --no-deps.")"
        exit 1
    fi
    ui_sudo "$(msg "Installing packages requires administrator rights." "Les paquets s'installent avec les droits administrateur.")" || exit 1
    ui_note "${PACKAGES[*]}"
    if ! ui_run "$(msg "Installing packages" "Installation des paquets")" "${INSTALL[@]}"; then
        # ffmpeg alone must not prevent the lock from being installed.
        if [[ ${MISSING[*]} == ffmpeg ]]; then
            ui_warn "$(msg "ffmpeg not installed: vkeep -a will work without photos." "ffmpeg non installé : vkeep -a marchera sans photo.")"
        else
            ui_err "$(msg "Packages not found or refused." "Paquets introuvables ou refusés.")"
            exit 1
        fi
    fi
fi

# --- 3. build -----------------------------------------------------------------------------
ui_step "$(msg "Build" "Compilation")"
if ((FROM_SOURCE)); then
    ui_run "$(msg "Building vKeep" "Compilation de vKeep")" make -C "$HERE" -j"$(nproc)" all || {
        ui_err "$(msg "The build failed." "La compilation a échoué.")"
        exit 1
    }
else
    ui_ok "$(msg "Nothing to build, the binary is included" "Rien à compiler, le binaire est fourni")"
fi
if ! "$BINARY" --version >/dev/null 2>&1; then
    ui_err "$(msg "The binary does not start on this system: install from source." "Le binaire ne démarre pas sur ce système : installe depuis les sources.")"
    ui_note "git clone https://github.com/Hypotew/vKeep.git && vKeep/scripts/install.sh"
    exit 1
fi

# --- 4. installation ----------------------------------------------------------------------
ui_step "Installation"
ui_sudo "$(msg "Installing vKeep requires administrator rights." "vKeep s'installe avec les droits administrateur.")" || exit 1
ui_run "$PREFIX/bin/vkeep" sudo install -Dm755 "$BINARY" "$DESTDIR$PREFIX/bin/vkeep" || exit 1
ui_run "/etc/pam.d/vkeep" sudo install -Dm644 "$HERE/pam/vkeep" "$DESTDIR/etc/pam.d/vkeep" || exit 1

# Without the password module, nobody could unlock: vkeep -a only finds out when used.
if ! compgen -G "/usr/lib*/security/pam_unix.so" >/dev/null \
        && ! compgen -G "/lib*/security/pam_unix.so" >/dev/null \
        && ! compgen -G "/usr/lib/*/security/pam_unix.so" >/dev/null \
        && ! compgen -G "/lib/*/security/pam_unix.so" >/dev/null; then
    ui_warn "$(msg "pam_unix module not found: test unlocking in a terminal before relying on it." "Module pam_unix introuvable : teste le déverrouillage dans un terminal avant de t'en servir.")"
fi
command -v curl >/dev/null || ui_warn "$(msg "curl is missing: Discord alerts cannot be sent." "curl absent : les alertes Discord ne pourront pas partir.")"
[[ -z $DESTDIR ]] && ! command -v vkeep >/dev/null && ui_warn "$(msg "$PREFIX/bin is not in your PATH." "$PREFIX/bin n'est pas dans ton PATH.")"

# --- summary ------------------------------------------------------------------------------
if [[ $UI_LANG == fr ]]; then
    LINES_OUT=("${GREEN}✔${R} vKeep est installé." ""
        "vkeep      verrouille cette console"
        "vkeep -a   verrouille toutes les consoles et photographie"
        "           les tentatives" ""
        "Alertes Discord : voir le README, puis vkeep --test-notify" ""
        "Essaie d'abord vkeep dans un terminal : au pire, ferme-le.")
else
    LINES_OUT=("${GREEN}✔${R} vKeep is installed." ""
        "vkeep      locks this console"
        "vkeep -a   locks all consoles and photographs attempts" ""
        "Discord alerts: see the README, then vkeep --test-notify" ""
        "Try vkeep in a terminal first: at worst, just close it.")
fi
for warning in "${UI_WARNINGS[@]+"${UI_WARNINGS[@]}"}"; do
    LINES_OUT+=("${YELLOW}!${R} $warning")
done
ui_box "$(msg "All set" "C'est prêt")" "${LINES_OUT[@]}"
