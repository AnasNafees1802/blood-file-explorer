<p align="center"><img src="docs/banner.png" alt="Blood File Explorer: a fast file manager for Windows with photo, PDF and undo tools built in"></p>

<p align="center">
<b>Windows File Explorer took 91 seconds to copy 5,000 small files. This took 5.</b><br>
A fast file manager in one 1.4 MB file, with the jobs you normally need a website for built in.
</p>

<p align="center">
<a href="LICENSE"><img alt="MIT License" src="https://img.shields.io/badge/license-MIT-b3121d"></a>
<img alt="Windows 11" src="https://img.shields.io/badge/platform-Windows_11-b3121d">
<img alt="1.4 MB" src="https://img.shields.io/badge/size-1.4_MB-b3121d">
<a href="https://blood-lang.org"><img alt="Written in Blood" src="https://img.shields.io/badge/written_in-Blood-b3121d"></a>
</p>

<p align="center">
<a href="#get-it">Get it</a> · <a href="#benchmarks">Benchmarks</a> · <a href="#the-jobs-built-in">Built-in jobs</a> · <a href="#keys">Keys</a> · <a href="#known-limits">Known limits</a> · <a href="docs/architecture.md">How it works</a>
</p>

![Shrinking a photo, renaming 12 files, making a PDF, tidying a folder, and undoing each one](docs/demo.gif)

- **Get a photo under 50 KB** for that form that refuses anything bigger.
- **Turn 12 photos into one PDF** without uploading them anywhere.
- **Find out which program** is "using" the file you can't delete.
- **Undo all of it.** Copies, moves, renames, even deletes.

## Get it

Download the zip from [Releases](https://github.com/AnasNafees1802/blood-file-explorer/releases/latest), unpack it and
open `Blood File Explorer.exe`. That's all: no account, no administrator rights, and it never goes
online by itself.

To put it in your Start menu and on the desktop, run this in the unpacked folder. Adding `-Remove`
takes it out again.

```powershell
powershell -ExecutionPolicy Bypass -File install.ps1
```

**Needs:** 64-bit Windows 11 and a processor with AVX2, which nearly every PC since about 2015 has.
Windows 10 should work but has not been tried.

**A blue "Windows protected your PC" box?** That is because the program is not signed yet. If you
downloaded it from this page, choose *More info*, then *Run anyway*. The release lists a SHA-256
checksum to compare, and you can also [build it yourself](#building-it).

## Benchmarks

| | Blood File Explorer | Windows File Explorer | |
|---|---:|---:|---:|
| Open a folder with 40 folders in it | 0.7 s | 6.0 s | **9× faster** |
| Open a folder with 100,000 files | 0.7 s | 8.1 s | **11× faster** |
| Find one file by name among 125,000, in a folder Windows has not indexed | 1.2 s | 54.1 s | **43× faster** |
| Copy 5,000 small files | 5.4 s | 91.4 s | **17× faster** |
| Memory for a window on 100,000 files | 26 MB | 92 MB | **3.5× less** |

<sub>Middle result of 3 to 5 rounds on one laptop, taking turns, with other programs keeping it busy.</sub>

<details>
<summary><b>What these numbers do and don't say</b></summary>

- **This is one computer:** a 2018-class laptop with an Intel i7-8550U, 16 GB of memory, an SSD, Windows 11 Home and Windows' own virus scanner on. Yours will differ.
- **The computer was busy**, with other programs using most of the processor. That slows both, and
  is why they took turns. On a quieter PC an earlier build opened the 100,000 files in 0.4 s
  against 3.8 s. [Those results](docs/results.md) are listed too.
- "Open" is a head start for Explorer: it is always running and only opens a window, while Blood
  File Explorer is started from nothing.
- The search was in a folder Windows has not indexed. In folders it has indexed, such as
  Documents, Explorer can answer much faster.
- Memory is what opening the window added. Explorer's figure varies a lot because it is also the
  taskbar and desktop.
- Copying was many small files, which is where Explorer is slowest. For one big file the disk is
  the limit, so expect no real difference. That was not measured.

</details>

[Every single run](docs/results.md) is listed. To try it on your computer:

```powershell
pip install pywin32 psutil
python bench/fixtures.py C:\bench
python bench/bench.py C:\bench copy
```

If your results differ, please open an issue. If they don't, a star helps others find this.

## The jobs built in

| Job | How it works |
|---|---|
| **Fit pictures under a file size** | Type `50 KB`. Saves the best-looking JPG that fits, for forms and portals that refuse anything bigger. |
| **Pictures into one PDF** | Select photos or scans, get one PDF in the order shown. |
| **Join PDFs** | Several PDFs become one. |
| **Convert pictures** | To JPG or PNG. |
| **Who is using this?** | Names the program that keeps a file from being deleted, and can ask it to close. |
| **Find duplicate files** | Compares whole contents, not names. Keeps the oldest of each and selects the rest, so you can look before deleting. |
| **Tidy up this folder** | Sorts loose files into Pictures, PDFs, Documents and so on. Shows the plan first. |
| **Rename together** | `Trip ##` turns 12 photos into Trip 01 to Trip 12, with every new name shown before you agree. |
| **Zip and unzip** | Never replaces anything already there. |
| **SHA-256 checksum** | Copied, ready to compare with a download page. |

![Renaming twelve files together](docs/rename.png)

**And undo for all of it.** `Ctrl+Z` takes back copies, moves, renames, tidying and deletes, and
brings deleted files back out of the Recycle Bin.

## Everyday file management

- **Folder sizes, without asking.** Every folder shows its size, like every file does.
- **The shelf.** Press `Ctrl+B` on files in any folder to collect them, then copy or move them all
  to one place. No more windows side by side.
- **Two folders side by side**, tabs, and a list or a picture grid.
- **Just type** to narrow a folder down to matching names.
- **Search inside files.** Once you choose *Make the words inside this folder searchable*, search
  finds text in documents as well as names. It understands `"exact words"`, `ext:pdf` and `in:folder`.
- **Recent files** from Desktop, Downloads, Documents and Pictures in one list.
- **Preview** of pictures and text, with the jobs that suit the selected file beside it.
- **Everything by name.** `Ctrl+K` lists every command.
- **Copies that never replace silently.** If a name is taken, Windows asks you what to do.
- **Lives with Windows.** The usual clipboard, the Recycle Bin, *Open with*, *Properties* and the full Windows menu.

![Two folders side by side, one as a picture grid](docs/grid.png)

![The command list](docs/commands.png)

## Keys

| Key | Does | Key | Does |
|---|---|---|---|
| `Ctrl+K` | Every command | `Ctrl+Z` | Undo |
| `Ctrl+F` | Search | `Ctrl+L` | Type a path |
| `Ctrl+B` | Put on the shelf | `Ctrl+D` | Two folders side by side |
| `Ctrl+T` / `Ctrl+W` | New / close tab | `Tab` | Other side |
| `Ctrl+G` | Picture grid | `Ctrl+P` | Preview panel |
| `F2` | Rename | `Ctrl+Shift+R` | Rename together |
| `Ctrl+Shift+N` | New folder | `Ctrl+Shift+T` | Terminal here |
| `Ctrl+Shift+C` | Copy path | `Ctrl+H` | Hidden files |
| `Alt+Left` | Back | `Alt+Enter` | Properties |

`Ctrl+C`, `Ctrl+X`, `Ctrl+V`, `Ctrl+A`, `Delete` and `F5` do what you expect.

## Your files stay yours

Nothing is sent anywhere, and there is no tracking. Settings and the search index are kept in
`%APPDATA%\Blood File Explorer`; delete that folder and nothing is left behind.

## What has been tested

- **49 checks on the real program.** A script works the actual window through the jobs above and
  checks the files on disk: `python tests/run.py`. PDFs are read back with a second PDF program.
- **19 tests** of the parts inside: `blood test`.
- **A stress run:** 160 quick actions (jumping between folders, scrolling, resizing, tabs) while another program kept adding and removing files. No crash, no leaked drawing handles..

## Known limits

- It has only been compared with Windows File Explorer, not with other file managers.
- It is new (0.1) and has been run on one Windows 11 computer. Keep backups, as with any young program.
- Copying and dragging files to and from *other* programs is built, but has not been tested yet.
- PDFs locked with a password cannot be joined.
- Dark theme only. Screen readers are not supported yet.
- Closing the window stops a running copy. The originals are safe, but the copy is left unfinished.

## Building it

`build.sh` runs in Ubuntu under WSL and makes the Windows program. It needs Blood 0.0.23, Clang 18
with `lld`, Python 3, the Windows SDK and the Visual Studio 2022 C++ libraries, and downloads nothing.

```
./build.sh
```

How it all fits together: [docs/architecture.md](docs/architecture.md).

## Author

**Anas Nafees**

- Website: [anasnafees.com](https://www.anasnafees.com/)
- LinkedIn: [anas-nafees](https://www.linkedin.com/in/anas-nafees)

## Licence

[MIT](LICENSE). Use it, change it and share it; just keep the notice. The program contains parts of
Blood's standard library, whose notices are in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
Include both files when you share the program.
