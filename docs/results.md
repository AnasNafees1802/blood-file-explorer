# Benchmark results

Measured on 31 December 2026 with `bench/bench.py`, version 0.1. Seconds, except memory in MB.
The programs took turns, and every run is listed. "Processor busy" is what other programs were using
just before each run.

## Version 0.1, busy computer (the figures in the README)

| Job | Program | Middle | Every run | Processor busy |
|---|---|---:|---|---|
| Copy 5,000 small files | Blood File Explorer | 5.42 | 19.46, 4.89, 5.16, 5.85, 5.42 | 95%, 97%, 74%, 88%, 100% |
| Copy 5,000 small files | Windows File Explorer | 91.36 | 73.85, 91.36, 104.82, 96.74, 91.26 | 88%, 94%, 75%, 100%, 100% |
| Open a folder with 40 folders in it | Blood File Explorer | 0.67 | 0.81, 0.51, 0.70, 0.67, 0.48 | 89%, 80%, 97%, 97%, 94% |
| Open a folder with 40 folders in it | Windows File Explorer | 5.99 | 5.99, 5.91, 7.97, 7.07, 5.66 | 93%, 81%, 100%, 100%, 99% |
| Open a folder with 100,000 files | Blood File Explorer | 0.74 | 0.74, 0.75, 0.68, 0.74, 0.74 | 88%, 97%, 97%, 99%, 89% |
| Open a folder with 100,000 files | Windows File Explorer | 8.10 | 8.27, 11.24, 7.91, 6.31, 8.10 | 96%, 100%, 97%, 98%, 76% |
| Find one file by name among 125,000 | Blood File Explorer | 1.25 | 1.45, 1.24, 1.25 | 35%, 58%, 100% |
| Find one file by name among 125,000 | Windows File Explorer | 54.10 | 54.10, 68.06, 51.97 | 97%, 27%, 95% |
| Memory for a window on 100,000 files | Blood File Explorer | 26.26 | 26.23, 26.26, 26.29 | 94%, 92%, 91% |
| Memory for a window on 100,000 files | Windows File Explorer | 91.77 | 90.55, 91.77, 92.23 | 82%, 76%, 93% |

## An earlier build, quieter computer

How busy the processor was had not been recorded yet.

| Job | Program | Middle | Every run |
|---|---|---:|---|
| Open a folder with 40 folders in it | Blood File Explorer | 0.28 | 0.18, 0.28, 0.31, 0.28, 0.31 |
| Open a folder with 40 folders in it | Windows File Explorer | 2.65 | 2.24, 2.65, 4.04, 3.40, 2.54 |
| Open a folder with 100,000 files | Blood File Explorer | 0.44 | 0.35, 0.43, 0.47, 0.47, 0.44 |
| Open a folder with 100,000 files | Windows File Explorer | 3.77 | 3.08, 3.77, 4.11, 5.19, 3.61 |
| Find one file by name among 125,000 | Blood File Explorer | 0.16 | 0.15, 0.16, 0.17 |
| Find one file by name among 125,000 | Windows File Explorer | 17.83 | 17.83, 27.86, 16.17 |
| Memory for a window on 100,000 files | Blood File Explorer | 26.11 | 26.11, 26.27, 26.11 |
| Memory for a window on 100,000 files | Windows File Explorer | 53.20 | 92.30, 53.20, 39.91 |

## Copying 20,000 small files

These runs took so long that the load from other programs changed a lot between them, so they are
kept out of the README. Blood File Explorer took 36, 42 and 20 s. Windows File Explorer took 495 and
318 s, and its third run was stopped after 500 s.
