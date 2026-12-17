# tui-fm-edit

A zero-dependency C++17 terminal file manager and built-in text editor with a dark gunmetal/amber 256-color TUI, SGR mouse support, slide-in/slide-out editor wipe, marquee header bar, and modular syntax coloring.

## Build and Launch (With Colors)

Run with `TERM=xterm-256color` so 256-color UI elements and syntax highlighting display properly:

```bash
TERM=xterm-256color make -C ~/fm && TERM=xterm-256color ~/fm/tui_fm
```

Or from inside the project folder:

```bash
make clean && make
TERM=xterm-256color ./tui_fm
```

Optional Bash alias for quick launching:

```bash
echo 'export TERM=xterm-256color' >> ~/.bashrc
echo "alias tfm='TERM=xterm-256color make -C ~/fm && TERM=xterm-256color ~/fm/tui_fm'" >> ~/.bashrc
source ~/.bashrc
```

## Files

* `tui_fm_edit.cpp` — Terminal UI, raw `termios` input + SGR mouse handling, directory browser, binary runner, slide-in/slide-out transition, marquee header, and built-in text editor.
* `syntax_color.hpp` / `syntax_color.cpp` — Standalone syntax tokenizer/colorizer for C/C++, Python, shell scripts, and plain text.
* `Makefile` — Builds `tui_fm` using `g++ -std=c++17 -O2 -Wall -Wextra`.

## Controls

### File Manager
* **Move / Scroll:** `j` / `k`, `Up` / `Down` arrows, or mouse wheel
* **Select / Open / Run:** Click a row to select; click the selected row again (or press `Enter` / `l` / `Right`) to enter a directory, execute a binary, or open a file in the editor
* **Parent Directory:** `h` or `Backspace`
* **New File:** `n`
* **Quit:** `q`

### Text Editor
* **Move Cursor:** Arrow keys or click inside the editor text area
* **Scroll:** Mouse wheel
* **Save:** `Ctrl+S`
* **Back to File Manager:** `Esc` (slides out; discards unsaved changes)

## Known Limitations

* Exiting the editor with `Esc` discards unsaved changes (`[*]`) without a confirmation prompt.
* Column width and cursor calculations assume single-byte ASCII characters.
Quick Launch Command
Bash
TERM=xterm-256color make -C ~/fm && TERM=xterm-256color ~/fm/tui_fm



# bash-fm-edit

A zero-dependency pure Bash terminal file manager and built-in text editor with a dark gunmetal/amber 256-color TUI, executable binary runner, and token syntax coloring for shell and C/C++ files.

## Requirements & Setup (With Colors)

No compilation is required because it is a pure Bash script (`bash_fm_edit.sh`), though it needs `TERM=xterm-256color` so 256-color UI elements and syntax tokens render properly. Make the script executable and run it:

```bash
chmod +x ~/fm/bash_fm_edit.sh
TERM=xterm-256color ~/fm/bash_fm_edit.sh
```

To keep `TERM=xterm-256color` enabled and add a quick `bfm` shortcut in Bash:

```bash
echo 'export TERM=xterm-256color' >> ~/.bashrc
echo "alias bfm='TERM=xterm-256color ~/fm/bash_fm_edit.sh'" >> ~/.bashrc
source ~/.bashrc
```

Then type `bfm` from anywhere to launch.

## Monkey-Patch Add-On (Custom Colors, Keywords, or File Extensions)

Because `bash_fm_edit.sh` is plain Bash, you can monkey-patch its colors, keywords, or extension mapping without rewriting the core loop—either by editing the variables/functions directly or sourcing a small patch file (`patch_colors.sh`) after loading `bash_fm_edit.sh` in a wrapper script.

### Example Monkey-Patch (`~/fm/patch_colors.sh`)

```bash
# Override palette colors or syntax token colors
TOK_KW=$'\e[1;38;5;208m'   # Bright orange keywords
TOK_STR=$'\e[38;5;120m'   # Mint green strings
TOK_CMT=$'\e[38;5;245m'   # Lighter gray comments
TOK_NUM=$'\e[38;5;221m'   # Gold numbers

# Wrap is_kw_word to add extra keywords on top of the existing ones
orig_is_kw_word=$(declare -f is_kw_word)
eval "${orig_is_kw_word/is_kw_word()/base_is_kw_word()}"

is_kw_word() {
    local lang="$1" w="$2"
    if base_is_kw_word "$lang" "$w"; then
        return 0
    fi
    if [[ "$lang" == "cpp" ]]; then
        case "$w" in
            uint8_t|uint16_t|uint32_t|uint64_t|int32_t|int64_t|std|string|vector)
                return 0 ;;
        esac
    fi
    return 1
}
```

### Running With the Monkey-Patch

Source `bash_fm_edit.sh` (if guarded or via a small runner) or append/source `patch_colors.sh` before calling `main`:

```bash
bash -c '
  export TERM=xterm-256color
  source <(sed "/^main$/d" ~/fm/bash_fm_edit.sh)
  source ~/fm/patch_colors.sh
  main
'
```

## Controls

### File Manager
* **Move:** `j` / `k` or `Up` / `Down` arrows
* **Open / Execute:** `Enter`, `l`, or `Right` arrow (enters folders, runs `+x` executables, or opens files in the editor)
* **Parent Directory:** `h` or `Backspace`
* **New File:** `n`
* **Quit:** `q`

### Text Editor
* **Move Cursor:** Arrow keys or `h` / `j` / `k` / `l`
* **Save:** `Ctrl+S`
* **Back to File Manager:** `Esc` (discards unsaved changes)

## Known Limitations

* Large files or big directories redraw more slowly in pure Bash than in compiled C++.
* Pressing `Esc` in the editor discards unsaved edits (`[*]`) without a confirmation prompt.
* Line width and cursor column math assume single-byte characters.
