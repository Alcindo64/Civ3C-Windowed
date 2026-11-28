# Civ3C-Windowed

**Play Sid Meier's Civilization III: Conquests (Steam) in a sharp, scaled window instead of full screen.**

A small drop-in `wsock32.dll` for *Civilization III Complete* / *Conquests* that:

- runs the game in a **normal, movable Windows window** (title bar, minimise, close),
- **never changes your screen resolution**,
- enlarges the picture by a **whole number (integer scaling)**, so every game pixel becomes a crisp 2×2 or 3×3 block: **pixel-perfect, no blur**,
- stays **sharp on high-DPI / 4K monitors** by switching off Windows' own display scaling for the game,
- adds a working **close button** with a "Quit?" confirmation.

Example: the game runs at 1024×768 and is shown in a 2048×1536 window, which fits nicely on a 3840×2160 (4K) screen at 150% or 200% Windows scaling.

No game files are replaced, nothing is patched on disk, and no DirectDraw wrapper (cnc-ddraw, dgVoodoo2, DxWnd) is needed.

> Keywords: Civilization 3 windowed mode, Civ3 window mode, Civ 3 Conquests full screen fix, Civilization III 4K, Civ3 high DPI blurry, integer scaling, pixel perfect, nearest neighbour, Windows 10, Windows 11, Steam.

## Download and install

1. Download `Civ3C-Windowed-<version>.zip` from the [Releases](../../releases) page.
2. Copy `wsock32.dll` and `civ3win.ini` into the game's **Conquests** folder (the one with `Civ3Conquests.exe`). For Steam this is normally
   `C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization III Complete\Conquests`
   (Steam: right-click the game › Manage › Browse local files).
3. Open `conquests.ini` in that folder with Notepad and add these two lines at the end:
   ```
   KeepRes=1
   Video Mode=1024
   ```
4. Start the game as usual.

Leave the compatibility and "high DPI" settings of `Civ3Conquests.exe` at their defaults. **To uninstall**, delete `wsock32.dll` (and `civ3win.ini`).

Full instructions are in [docs/INSTALL.txt](docs/INSTALL.txt), the same text as the `README.txt` in the zip.

## Settings

`civ3win.ini`, section `[civ3win]`; changes apply at the next start.

| Setting | Default | Meaning |
|---|---|---|
| `Windowed` | `1` | `1` = run in a window, `0` = original full-screen behaviour (the DLL then does nothing) |
| `Scale` | `2` | Integer pixel scale, 1–8. `0` = the largest scale whose window fits on the monitor |
| `ClipCursor` | `0` | `1` = let the game confine the mouse to its window. `0` = the mouse can leave the window (recommended) |
| `Log` | `1` | `1` = write `civ3win.log` next to the exe (overwritten at each start), `2` = also log mouse positions and window messages, `0` = off |
| `Trace` | `0` | `1` = diagnostics: only log the game's window and drawing calls, no window mode |

## Requirements

- *Sid Meier's Civilization III Complete*, Steam version, game version 1.22. Only `Civ3Conquests.exe` (Conquests) is supported.
- Windows 10 version 1703 or newer, or Windows 11 (per-monitor DPI awareness v2 is required).

## How it works

The game loads the Windows network library `wsock32.dll` at start-up and looks in its own folder first. Civ3C-Windowed uses that name: it passes all network functions on to the real Windows DLL, and patches the game's calls that create its window, draw and read the mouse. The game keeps drawing at 1024×768; the DLL scales the output and translates the mouse. Details and the reasons behind each choice are in **[docs/DESIGN.md](docs/DESIGN.md)**.

## Build from source

Requires Visual Studio (2019 or newer) with the *Desktop development with C++* workload (x86 compiler).

```powershell
.\build.ps1             # builds build\wsock32.dll
.\build.ps1 -Install    # builds and copies it into the Steam game folder (-GameDir to change)
.\build.ps1 -Package    # builds dist\Civ3C-Windowed-<version>.zip
```

### In VS Code

Open the folder in VS Code (the C/C++ extension is recommended automatically). The game folder is set once in `.vscode/settings.json` (`civ3win.gameDir`).

| What | How |
|---|---|
| Build | Ctrl+Shift+B (task **build**) |
| Install into the game | task **build + install** (close the game first) |
| Debug | F5 **Debug Civ3 with civ3win**: builds an unoptimised DLL with symbols, installs it and starts the game under the debugger; breakpoints in `src/*.cpp` work. Afterwards run **build + install** again for a normal build |
| Attach | **Attach to running Civ3** (game started from Steam or the **start game** task) |
| Release zip | task **package** (asks for the version) |
| Log | task **show civ3win.log** |

## Known limitations

- Tested with the Steam version 1.22 of Conquests at `Video Mode=1024`. Other resolutions, other releases (GOG, CD) and the original *Civilization III* / *Play the World* executables are not tested.
- In-game movies and multiplayer are not tested; network calls are passed through unchanged.
- Some antivirus programs distrust a DLL with a Windows name next to a game. Build it yourself from this source if you prefer.

## Licence and disclaimer

MIT, see [LICENSE](LICENSE). This is an unofficial fan project, not affiliated with or endorsed by Firaxis Games, 2K or Take-Two Interactive. *Sid Meier's Civilization* is a trademark of Take-Two Interactive Software, Inc. The repository contains no game files.
