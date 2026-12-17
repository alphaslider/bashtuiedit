#!/usr/bin/env bash
set -u

ORIG_STTY=""
ORIG_TERM="${TERM:-}"
export TERM=xterm-256color

RST=$'\e[0m'
BG=$'\e[48;5;234m'
BAR=$'\e[48;5;236m'
SEL=$'\e[48;5;238m'
FG=$'\e[38;5;252m'
DIM=$'\e[38;5;242m'
AMB=$'\e[1;38;5;214m'
DIR_C=$'\e[1;38;5;75m'
EXE_C=$'\e[1;38;5;114m'
TITLE_C=$'\e[1;38;5;220;48;5;236m'
STAT_C=$'\e[38;5;250;48;5;236m'

enter_raw() {
    ORIG_STTY=$(stty -g 2>/dev/null || true)
    stty -echo -icanon -ixon min 1 time 0 2>/dev/null || true
    printf '\e[?25l%s%s\e[2J\e[H' "$BG" "$FG"
}

restore_term() {
    printf '\e[?25h%s\e[2J\e[H' "$RST"
    if [[ -n "$ORIG_STTY" ]]; then
        stty "$ORIG_STTY" 2>/dev/null || true
    fi
    if [[ -n "$ORIG_TERM" ]]; then
        export TERM="$ORIG_TERM"
    fi
}

trap restore_term EXIT

get_size() {
    local r c
    read -r r c < <(stty size 2>/dev/null || echo "24 80")
    ROWS=${r:-24}
    COLS=${c:-80}
    (( ROWS < 6 )) && ROWS=24
    (( COLS < 20 )) && COLS=80
}

fit_pad() {
    local s="$1" w="$2"
    (( w <= 0 )) && return
    if (( ${#s} > w )); then
        if (( w <= 3 )); then
            s="${s:0:w}"
        else
            s="${s:0:w-3}..."
        fi
    fi
    printf '%-*s' "$w" "$s"
}

read_key() {
    local ch seq1 seq2
    IFS= read -rsn1 ch || { REPLY="EOF"; return; }
    if [[ "$ch" == $'\e' ]]; then
        if IFS= read -rsn1 -t 0.03 seq1 && [[ "$seq1" == "[" ]]; then
            if IFS= read -rsn1 -t 0.03 seq2; then
                case "$seq2" in
                    A) REPLY="UP"; return ;;
                    B) REPLY="DOWN"; return ;;
                    C) REPLY="RIGHT"; return ;;
                    D) REPLY="LEFT"; return ;;
                esac
            fi
        fi
        REPLY="ESC"
        return
    fi
    if [[ "$ch" == "" || "$ch" == $'\n' || "$ch" == $'\r' ]]; then
        REPLY="ENTER"
        return
    fi
    if [[ "$ch" == $'\x7f' || "$ch" == $'\b' ]]; then
        REPLY="BS"
        return
    fi
    if [[ "$ch" == $'\x13' ]]; then
        REPLY="CTRL_S"
        return
    fi
    REPLY="$ch"
}

prompt_name() {
    local label="$1" input="" k
    while true; do
        get_size
        printf '\e[%d;1H%s%s' "$ROWS" "$AMB" "$BAR"
        fit_pad " ${label}${input}" "$COLS"
        printf '%s' "$RST"
        read_key
        k="$REPLY"
        case "$k" in
            ESC) REPLY=""; return ;;
            ENTER) REPLY="$input"; return ;;
            BS) [[ -n "$input" ]] && input="${input%?}" ;;
            *)
                if [[ ${#k} -eq 1 && "$k" =~ [[:print:]] ]]; then
                    input+="$k"
                fi
                ;;
        esac
    done
}

edit_file() {
    local target="$1"
    local -a lines=()
    if [[ -f "$target" ]]; then
        mapfile -t lines < "$target"
    fi
    (( ${#lines[@]} == 0 )) && lines=("")

    local cx=0 cy=0 top_row=0 dirty=0
    local status="Ctrl+S: Save | Esc: Back to FM"
    local view_rows gutter_w text_w r idx line_str lnum row_bg k line_len rest prev_len

    while true; do
        get_size
        view_rows=$(( ROWS - 2 ))
        (( view_rows < 1 )) && view_rows=1
        gutter_w=5
        text_w=$(( COLS - gutter_w ))
        (( text_w < 1 )) && text_w=1

        (( cy < top_row )) && top_row=$cy
        (( cy >= top_row + view_rows )) && top_row=$(( cy - view_rows + 1 ))

        line_str="${lines[$cy]:-}"
        line_len=${#line_str}
        (( cx < 0 )) && cx=0
        (( cx > line_len )) && cx=$line_len

        local mod_tag=""
        (( dirty == 1 )) && mod_tag=" [*]"

        printf '\e[H%s' "$TITLE_C"
        fit_pad " EDIT :: $(basename "$target")${mod_tag}" "$COLS"
        printf '%s\n' "$BG"

        for (( r=0; r<view_rows; r++ )); do
            idx=$(( top_row + r ))
            if (( idx < ${#lines[@]} )); then
                printf -v lnum '%4d ' "$(( idx + 1 ))"
                if (( idx == cy )); then
                    row_bg="$SEL"
                else
                    row_bg="$BG"
                fi
                printf '%s%s%s%s' "$DIM" "$lnum" "$row_bg" "$FG"
                fit_pad "${lines[$idx]}" "$text_w"
                printf '\n'
            else
                printf '%s     %s%s' "$DIM" "$BG" "$DIM"
                fit_pad "~" "$text_w"
                printf '\n'
            fi
        done

        printf '%s' "$STAT_C"
        fit_pad " ${status} | Ln $(( cy + 1 ))/${#lines[@]}, Col $(( cx + 1 ))" "$COLS"
        printf '%s\e[%d;%dH\e[?25h' "$RST" "$(( cy - top_row + 2 ))" "$(( cx + gutter_w + 1 ))"

        read_key
        k="$REPLY"
        printf '\e[?25l'

        case "$k" in
            ESC)
                if (( dirty == 1 )); then
                    FM_STATUS="Closed $(basename "$target") (unsaved changes discarded)"
                else
                    FM_STATUS="Closed $(basename "$target")"
                fi
                return
                ;;
            CTRL_S)
                if printf '%s\n' "${lines[@]}" > "$target" 2>/dev/null; then
                    dirty=0
                    status="Saved $(basename "$target")"
                else
                    status="Error saving $(basename "$target")"
                fi
                ;;
            UP|k)
                if (( cy > 0 )); then
                    (( cy-- ))
                    (( cx > ${#lines[$cy]} )) && cx=${#lines[$cy]}
                fi
                ;;
            DOWN|j)
                if (( cy + 1 < ${#lines[@]} )); then
                    (( cy++ ))
                    (( cx > ${#lines[$cy]} )) && cx=${#lines[$cy]}
                fi
                ;;
            LEFT|h)
                if (( cx > 0 )); then
                    (( cx-- ))
                elif (( cy > 0 )); then
                    (( cy-- ))
                    cx=${#lines[$cy]}
                fi
                ;;
            RIGHT|l)
                if (( cx < ${#lines[$cy]} )); then
                    (( cx++ ))
                elif (( cy + 1 < ${#lines[@]} )); then
                    (( cy++ ))
                    cx=0
                fi
                ;;
            ENTER)
                line_str="${lines[$cy]}"
                rest="${line_str:$cx}"
                lines[$cy]="${line_str:0:$cx}"
                lines=("${lines[@]:0:$(( cy + 1 ))}" "$rest" "${lines[@]:$(( cy + 1 ))}")
                (( cy++ ))
                cx=0
                dirty=1
                ;;
            BS)
                if (( cx > 0 )); then
                    line_str="${lines[$cy]}"
                    lines[$cy]="${line_str:0:$(( cx - 1 ))}${line_str:$cx}"
                    (( cx-- ))
                    dirty=1
                elif (( cy > 0 )); then
                    prev_len=${#lines[$(( cy - 1 ))]}
                    lines[$(( cy - 1 ))]="${lines[$(( cy - 1 ))]}${lines[$cy]}"
                    lines=("${lines[@]:0:$cy}" "${lines[@]:$(( cy + 1 ))}")
                    (( cy-- ))
                    cx=$prev_len
                    dirty=1
                fi
                ;;
            *)
                if [[ ${#k} -eq 1 && "$k" =~ [[:print:]] ]]; then
                    line_str="${lines[$cy]}"
                    lines[$cy]="${line_str:0:$cx}${k}${line_str:$cx}"
                    (( cx++ ))
                    dirty=1
                fi
                ;;
        esac
    done
}

run_binary() {
    local bin="$1"
    restore_term
    printf '%s[EXEC]%s %s\n\n' "$AMB" "$RST" "$bin"
    "$bin"
    local rc=$?
    printf '\n%s[Exited with %d - press Enter to return]%s ' "$AMB" "$rc" "$RST"
    IFS= read -r _
    enter_raw
    FM_STATUS="$(basename "$bin") exited with code $rc"
}

load_entries() {
    local dir="$1"
    ENTRIES=()
    if [[ "$dir" != "/" ]]; then
        ENTRIES+=("..")
    fi
    local p base
    shopt -s nullglob dotglob
    for p in "$dir"/*; do
        base="${p##*/}"
        [[ "$base" == "." || "$base" == ".." ]] && continue
        ENTRIES+=("$base")
    done
    shopt -u nullglob dotglob
}

main() {
    enter_raw
    local cwd
    cwd="$(pwd)"
    local cursor=0 scroll=0
    local -a ENTRIES=()
    FM_STATUS="j/k or Arrows: Move | Enter: Open/Exec | BS: Up | n: New | q: Quit"
    load_entries "$cwd"

    local list_rows r idx name full_path row_bg prefix tag clr meta left avail k chosen

    while true; do
        get_size
        list_rows=$(( ROWS - 3 ))
        (( list_rows < 1 )) && list_rows=1

        if (( ${#ENTRIES[@]} == 0 )); then
            cursor=0
        else
            (( cursor < 0 )) && cursor=0
            (( cursor >= ${#ENTRIES[@]} )) && cursor=$(( ${#ENTRIES[@]} - 1 ))
        fi

        (( cursor < scroll )) && scroll=$cursor
        (( cursor >= scroll + list_rows )) && scroll=$(( cursor - list_rows + 1 ))

        printf '\e[H%s' "$TITLE_C"
        fit_pad " BASH FM  ::  ${cwd}" "$COLS"
        printf '%s\n' "$BG"

        for (( r=0; r<list_rows; r++ )); do
            idx=$(( scroll + r ))
            if (( idx < ${#ENTRIES[@]} )); then
                name="${ENTRIES[$idx]}"
                if [[ "$name" == ".." ]]; then
                    full_path="$(dirname "$cwd")"
                else
                    full_path="${cwd%/}/${name}"
                fi

                if (( idx == cursor )); then
                    row_bg="$SEL"
                    prefix="${AMB} > "
                else
                    row_bg="$BG"
                    prefix="${row_bg}   "
                fi

                if [[ -d "$full_path" ]]; then
                    tag="[DIR] "
                    clr="$DIR_C"
                    meta=""
                    name="${name}/"
                elif [[ -f "$full_path" && -x "$full_path" ]]; then
                    tag="[EXE] "
                    clr="$EXE_C"
                    meta="$(wc -c < "$full_path" 2>/dev/null || echo 0) B"
                else
                    tag="      "
                    clr="$FG"
                    meta="$(wc -c < "$full_path" 2>/dev/null || echo 0) B"
                fi

                avail=$(( COLS - 3 - ${#meta} - 1 ))
                (( avail < 0 )) && avail=0
                left=$(fit_pad "${tag}${name}" "$avail")
                printf '%s%s%s%s%s%s%s \n' "$row_bg" "$prefix" "$row_bg" "$clr" "$left" "$DIM" "$meta"
            else
                printf '%s%*s\n' "$BG" "$COLS" ""
            fi
        done

        printf '%s%s%*s\n' "$BG" "$DIM" "$COLS" "" | tr ' ' '-'
        printf '%s' "$STAT_C"
        fit_pad " ${FM_STATUS}" "$COLS"
        printf '%s' "$RST"

        read_key
        k="$REPLY"
        case "$k" in
            q|Q) break ;;
            UP|k) (( cursor > 0 )) && (( cursor-- )) ;;
            DOWN|j) (( cursor + 1 < ${#ENTRIES[@]} )) && (( cursor++ )) ;;
            BS|h)
                if [[ "$cwd" != "/" ]]; then
                    cwd="$(cd "${cwd}/.." && pwd)"
                    load_entries "$cwd"
                    cursor=0
                    scroll=0
                fi
                ;;
            n)
                prompt_name "New file: "
                if [[ -n "$REPLY" ]]; then
                    : > "${cwd%/}/${REPLY}"
                    load_entries "$cwd"
                    FM_STATUS="Created ${REPLY}"
                fi
                ;;
            ENTER|RIGHT|l)
                if (( ${#ENTRIES[@]} > 0 )); then
                    chosen="${ENTRIES[$cursor]}"
                    if [[ "$chosen" == ".." ]]; then
                        full_path="$(cd "${cwd}/.." && pwd)"
                    else
                        full_path="${cwd%/}/${chosen}"
                    fi
                    if [[ -d "$full_path" ]]; then
                        cwd="$(cd "$full_path" && pwd)"
                        load_entries "$cwd"
                        cursor=0
                        scroll=0
                    elif [[ -f "$full_path" && -x "$full_path" ]]; then
                        run_binary "$full_path"
                        load_entries "$cwd"
                    elif [[ -f "$full_path" ]]; then
                        edit_file "$full_path"
                        load_entries "$cwd"
                    fi
                fi
                ;;
        esac
    done
}

main
