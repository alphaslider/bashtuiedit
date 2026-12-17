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
