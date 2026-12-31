# How it is built

Blood File Explorer is about 5,900 lines of [Blood](https://blood-lang.org) and 1,150 lines of C.
Blood holds everything that decides something; C only talks to Windows.

```
 mouse, keys, folder changes                         files, pictures, PDFs
            |                                                  |
     native/window.c  --events-->  main -> act -> app     work (6 workers) -> tools, copy, search
            ^                               |                  |
            +------ list of shapes ------- view  <--results----+
```

## One frame

1. The window thread (C) puts what happens into a queue. It never calls into Blood.
2. `main` takes an event and hands it to `act`, which changes the state in `app`.
3. `view` turns the state into a flat list of shapes, text and pictures, together with the places
   that can be clicked. It changes nothing on disk.
4. The window thread paints the list.

Nothing on that path touches a disk, so a slow drive cannot freeze the window. Anything that can
take time is sent to a worker as a `Job` and comes back as a `Done`. Each pane counts its requests:
an answer to an old one is dropped, and long searches and size counts stop as soon as they are
no longer wanted.

## The files

| File | What it does |
|---|---|
| `main` | Start, event loop, settings |
| `app` | The state, and the list of commands |
| `act` | What each click, key and result does |
| `view`, `draw` | What is on the screen, and the colours |
| `edit` | The text box |
| `folder` | A folder's listing: one block of names plus small rows, sorted by an index |
| `work` | The workers: listing, searching, sizes, copying, undo |
| `copy` | The fast copier |
| `rename`, `pdf`, `tools` | Rename together, PDFs, fit pictures, zip, duplicates, tidy |
| `text`, `shard`, `query`, `office`, `db` | The index behind searching the words inside files |
| `win`, `format` | The Windows functions used, and how sizes and dates are written |
| `native/window.c` | Window, input queue, painter, drag and drop |
| `native/shell.c` | Recycle Bin, clipboard, thumbnails, picture encoding, drives, "who is using this" |

## Decisions worth knowing

- **Big folders.** Names sit one after another in one block, and rows are fixed-size. 100,000 files
  need about 26 MB for the whole program. Only the rows in view are ever drawn.
- **Copying.** Windows' own copier is slow with many small files. `copy` first lists everything,
  makes the folders, then copies 16 small files at once and large ones one by one. It steps aside
  and lets Windows do the job whenever a name is already taken, something is a link or is only
  online, or a folder would go into itself. It opens every new file with "fail if it exists", so it
  cannot replace anything even if another program gets there first.
- **Undo.** Every change reports what went where, and undo reverses that list. Deleting always goes
  through the Recycle Bin, and undo brings the files back out of it.
- **PDFs.** Written and joined directly in Blood, with no library and nothing sent anywhere.
- **Paths that are not folders.** `home:`, `recent:`, `shelf:`, `find:FOLDER|WORDS` and `same:FOLDER`
  (duplicates) are shown like folders, so every command works on them too.

## Building

`build.sh` runs in Ubuntu under WSL and makes the Windows program: Blood writes LLVM IR, Clang
compiles it with the C files, and `lld-link` joins them. It uses the Windows SDK and Visual C++
libraries already on the computer and downloads nothing. `native/compat` holds small stand-ins for
the Visual C++ headers that the SDK expects. `tools/resources.py` packs the icon and manifest.
