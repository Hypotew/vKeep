#!/usr/bin/env bash
# Uninstalls vKeep. See usage below, or --help.
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=lib/i18n.sh
. "$HERE/scripts/lib/i18n.sh"

usage() {
    if [[ $UI_LANG == fr ]]; then
        cat <<'HELP'
Désinstalle vKeep.

Usage : scripts/uninstall.sh [--purge] [--yes]
  --purge   supprime aussi les photos, le journal des tentatives et la configuration des alertes
  --yes     ne demande pas de confirmation pour --purge

Les paquets installés (ffmpeg, compilateur) restent : d'autres programmes s'en servent peut-être.
HELP
    else
        cat <<'HELP'
Uninstalls vKeep.

Usage: scripts/uninstall.sh [--purge] [--yes]
  --purge   also deletes the photos, the attempt log and the alert configuration
  --yes     does not ask for confirmation with --purge

Installed packages (ffmpeg, compiler) are kept: other programs may be using them.
HELP
    fi
}

PURGE=0
UI_YES=0
for arg in "$@"; do
    case "$arg" in
        --purge) PURGE=1 ;;
        --yes) UI_YES=1 ;;
        -h|--help) usage; exit 0 ;;
        *) msg "Unknown option: $arg (see --help)" "Option inconnue : $arg (voir --help)" >&2; exit 2 ;;
    esac
done

if ((EUID == 0)); then
    msg "Run this script from your own account, without sudo: it will ask for it when needed." \
        "Lance ce script avec ton compte, sans sudo : il le demandera quand il en aura besoin." >&2
    exit 1
fi

UI_LOG_NAME=uninstall
# shellcheck source=lib/ui.sh
. "$HERE/scripts/lib/ui.sh"

DESTDIR="${DESTDIR:-}"
PREFIX="${PREFIX:-/usr/local}"
TARGETS=("$DESTDIR$PREFIX/bin/vkeep" "$DESTDIR/etc/pam.d/vkeep")
STATE_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/vkeep"
CONFIG_DIR="${XDG_CONFIG_HOME:-$HOME/.config}/vkeep"

ui_banner "$(msg "Uninstallation" "Désinstallation")"
ui_steps 3

ui_step "$(msg "vKeep files" "Fichiers de vKeep")"
EXISTING=()
for target in "${TARGETS[@]}"; do
    [[ -e $target ]] && EXISTING+=("$target")
done
if ((${#EXISTING[@]} == 0)); then
    ui_ok "$(msg "Already uninstalled" "Déjà désinstallé")"
else
    ui_sudo "$(msg "Removal requires administrator rights." "La suppression demande les droits administrateur.")" || exit 1
    for target in "${EXISTING[@]}"; do
        ui_run "$(msg Removing "Suppression de") ${target#"$DESTDIR"}" sudo rm -f "$target" || exit 1
    done
fi

ui_step "$(msg "Photos and log" "Photos et journal")"
if [[ ! -d $STATE_DIR ]]; then
    ui_ok "$(msg "Nothing to delete" "Rien à supprimer")"
elif ((PURGE)); then
    if ui_confirm "$(msg "Permanently delete $STATE_DIR?" "Supprimer définitivement $STATE_DIR ?")"; then
        rm -rf -- "$STATE_DIR"
        ui_ok "$(msg "Deleted" "Supprimés")"
    else
        ui_info "$(msg "Kept in $STATE_DIR" "Gardés dans $STATE_DIR")"
    fi
else
    ui_info "$(msg "Kept in $STATE_DIR (--purge to delete them)" "Gardés dans $STATE_DIR (--purge pour les supprimer)")"
fi

ui_step "$(msg "Alert configuration" "Configuration des alertes")"
if [[ ! -d $CONFIG_DIR ]]; then
    ui_ok "$(msg "Nothing to delete" "Rien à supprimer")"
elif ((PURGE)); then
    if ui_confirm "$(msg "Delete $CONFIG_DIR (and your webhook URL)?" "Supprimer $CONFIG_DIR (et l'adresse de ton webhook) ?")"; then
        rm -rf -- "$CONFIG_DIR"
        ui_ok "$(msg "Deleted" "Supprimée")"
    else
        ui_info "$(msg "Kept in $CONFIG_DIR" "Gardée dans $CONFIG_DIR")"
    fi
else
    ui_info "$(msg "Kept in $CONFIG_DIR (--purge to delete it)" "Gardée dans $CONFIG_DIR (--purge pour la supprimer)")"
fi

ui_box "$(msg "Done" "C'est fait")" "${GREEN}✔${R} $(msg "vKeep is uninstalled." "vKeep est désinstallé.")"
