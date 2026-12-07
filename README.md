# Scratch

A quiet, tabbed scratchpad for Omarchy. Plain text, instant, and it never
loses a note: unsaved notes are kept between runs, closed tabs go to a trash.
Colors, monospace font and corner rounding follow the Omarchy theme and
Hyprland live. English only. Qt Widgets, no QML, to stay light.

## How notes are kept

- A **never-saved** note lives in `~/.local/state/scratch/` and is restored on
  every start. Its tab title is its first line.
- **Ctrl+S** on it opens "Save as" in `~/Notes` and links the tab to the `.txt`.
- A **saved** note keeps further edits as a draft (a dot on its tab) until you
  press Ctrl+S again.
- Closing a tab moves it to a trash (30 days, 100 notes); Ctrl+Shift+T brings
  back the last one, at its old position.

## Keys

| Key | Action |
| --- | --- |
| Ctrl+N | New note (double click on the empty tab bar too) |
| Ctrl+W, middle click, × on hover | Close note |
| Ctrl+Shift+W | Close and delete for good (no trash) |
| Ctrl+Shift+T | Reopen closed note |
| Ctrl+S / Ctrl+Shift+S | Save / Save as… |
| Ctrl+O | Open a `.txt` |
| Ctrl+F | Find (plain text, case-insensitive); Enter / Shift+Enter or F3 / Shift+F3 next / previous, Esc closes |
| Ctrl+Tab, Ctrl+Shift+Tab, Alt+1…9 | Switch note |
| Ctrl+ + / − / 0, Ctrl+wheel | Zoom |
| Ctrl+Shift+M | Toggle monospace / proportional (system UI font) |
| F1 or Ctrl+/ | Help |

Plain letters type text, so unlike other Omarchy apps `?` and `Q` are not
shortcuts. Closing the window loses nothing. The top right shows the cursor
line and column, or the character and word count of the selection. Only one instance runs: launching again hands files to it.

## Build

```sh
bin/build      # build/scratch
bin/test       # offscreen tests
bin/install    # makepkg -fsi, adds Scratch to the launcher
```
