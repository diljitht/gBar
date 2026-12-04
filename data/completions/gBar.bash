# bash completion for gBar
# Installed to /usr/share/bash-completion/completions/gBar

_gbar_monitors()
{
    command -v hyprctl >/dev/null 2>&1 && hyprctl monitors 2>/dev/null | awk '/^Monitor /{print $2}'
}

_gbar_plugins()
{
    local dir f
    for dir in "$HOME/.local/lib/gBar" /usr/local/lib/gBar /usr/lib/gBar; do
        for f in "$dir"/lib*.so; do
            [[ -e $f ]] || continue
            f=${f##*/lib}
            printf '%s\n' "${f%.so}"
        done
    done
}

_gBar()
{
    local cur prev words cword
    _init_completion || return

    case $prev in
        -c|--config)
            _filedir -d
            return
            ;;
    esac

    if [[ $cur == -* ]]; then
        mapfile -t COMPREPLY < <(compgen -W '-h --help -c --config' -- "$cur")
        return
    fi

    # Find the widget/command word (the first word that is not an option or an option argument)
    local i widget=
    for ((i = 1; i < cword; i++)); do
        case ${words[i]} in
            -c|--config) ((i++)) ;;
            -*) ;;
            *) widget=${words[i]}; break ;;
        esac
    done

    if [[ -z $widget ]]; then
        local plugins
        plugins=$(_gbar_plugins)
        mapfile -t COMPREPLY < <(compgen -W "bar audio mic toggle show hide $plugins" -- "$cur")
    else
        case $widget in
            bar|audio|mic|toggle|show|hide)
                mapfile -t COMPREPLY < <(compgen -W "$(_gbar_monitors)" -- "$cur")
                ;;
        esac
    fi
}

complete -F _gBar gBar
