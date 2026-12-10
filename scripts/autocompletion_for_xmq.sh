# libxmq - Copyright (C) 2023-2026 Fredrik Öhrström (spdx: MIT)
# Bash completion for xmq. make install (or make install_user, into ~/.local) installs it
# as share/bash-completion/completions/xmq, where the bash-completion package loads it the
# first time xmq is completed, so nothing is needed in ~/.bashrc. Without bash-completion,
# or to use it from the source tree, source it in ~/.bashrc:
#   source /path/to/xmq/scripts/autocompletion_for_xmq.sh
# xmqj is completed too, but when the file is loaded by bash-completion only after xmq
# has been completed once.
#
# The words come from xmq itself (xmq :complete), which knows the commands and the
# options of every command from its command registry: a word that starts with a colon
# completes to a command, a word that starts with a minus to an option of the current
# command (or a global or parse option before the first command). Other words are
# completed as file names.

_xmq()
{
    local prog="${COMP_WORDS[0]}"
    # The whole word before the cursor, bash splits it at : and = (COMP_WORDBREAKS).
    local line="${COMP_LINE:0:COMP_POINT}"
    local word="${line##* }"
    local IFS=$'\n'
    local words=( $("$prog" :complete --line="$COMP_LINE" --point="$COMP_POINT" 2>/dev/null) )

    if [ ${#words[@]} -eq 0 ]
    then
        # Not a command or an option, complete a file name.
        compopt -o default
        COMPREPLY=()
        return 0
    fi

    # Bash only replaces the part of the word after the last : or =, remove the part before.
    local cut="${word%"${word##*[:=]}"}"
    COMPREPLY=( "${words[@]#"$cut"}" )

    if [ ${#words[@]} -eq 1 ] && [[ "${words[0]}" == *[:=] ]]
    then
        # Do not add a space after --name= or :xsl:
        compopt -o nospace
    fi
    return 0
}

complete -F _xmq xmq
complete -F _xmq xmqj
