# shellcheck shell=bash
# Language of the install and uninstall scripts: French on a French system, English otherwise.

# Same precedence as the C library: the first non-empty variable wins.
UI_LANG=en
case "${LC_ALL:-${LC_MESSAGES:-${LANG:-}}}" in
    fr | fr[_.@]*) UI_LANG=fr ;;
esac

# msg "English" "French": prints the text in the chosen language.
msg() {
    if [[ $UI_LANG == fr ]]; then printf '%s\n' "$2"; else printf '%s\n' "$1"; fi
}
