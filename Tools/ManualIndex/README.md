# ManualIndex

Builds a searchable plain-text index of the two SNES Development Manual
PDFs in `docs/` (`book1.pdf` = Book I, `book2.pdf` = Book II), so that
`docs/HARDWARE_FIDELITY_PLAN.md`'s page citations can be checked without
paging through 653 scanned images by hand.

Both PDFs are image scans with **no text layer**, so this is an OCR step,
not a text extraction. It uses the OCR engine already built into Windows
(`Windows.Media.Ocr`) — no install, no extra dependency, no network.

## Why the output isn't committed

`.gitignore` excludes the two PDFs (they're Nintendo's confidential
developer documentation, not ours to redistribute — see the
`smas_github_remote` memory note). Text extracted from them is the same
content in another encoding, so it's excluded too. This script is
committed; its output is not. Regenerate it locally when you need it.

## Usage

Needs [poppler](https://poppler.freedesktop.org/)'s `pdftoppm` on PATH to
rasterize, then the script to OCR:

```powershell
# 1. rasterize (150 DPI is plenty for this typeface)
pdftoppm -png -r 150 docs/book1.pdf $env:TEMP/b1/p
pdftoppm -png -r 150 docs/book2.pdf $env:TEMP/b2/p

# 2. OCR each page into one file, with <<<PAGE p-NNN>>> separators
./Tools/ManualIndex/Ocr.ps1 -Dir $env:TEMP/b1 -Out $env:TEMP/book1.txt
./Tools/ManualIndex/Ocr.ps1 -Dir $env:TEMP/b2 -Out $env:TEMP/book2.txt
```

Then `grep` the result. The `<<<PAGE p-NNN>>>` marker is the **PDF** page
number (1-based), which is what `Read`/any PDF viewer wants — not the
manual's own `2-27-17`-style section numbering.

## Accuracy

Body text OCRs cleanly. **Register bit tables and diagrams do not** — the
engine reads them column-by-column and scrambles row order, and it
routinely confuses `0`/`O`, `1`/`I`/`l`, and `µs`/`gs`/`ps`. Treat the
text index as a *finding aid only*: use it to locate the page, then read
that page as an image before trusting any bit assignment, coefficient, or
timing number from it.

## Book I → PDF page map

| Manual section | PDF pages | Contents |
| --- | --- | --- |
| §2-1 … §2-20 | 59–92 | PPU features: OBJ, BG, mosaic, Mode 7, window, main/sub screen + colour math, CG direct select, H-pseudo-512, H/V latch, offset change, DMA, interlace, H-512, OBJ per-line limits |
| §2-21 … §2-23 | 93–103 | CPU clock + memory map, functional block diagram, boot flowchart |
| §2-24 … §2-26 | 104–114 | Programming cautions, documented hardware problems, register clear |
| §2-27 | 115–139 | **PPU register reference ($2100–$2183)** |
| §2-28 | 140–152 | **CPU register reference ($4200–$43xA)** |
| §3-1 … §3-6 | 153–167 | APU outline, BRR, $2140-3 ports, SPC control register, timers, DSP interface |
| §3-7 | 168–179 | **S-DSP register map + BRR source format** |
| §3-8 … §3-9 | 180–195 | SPC700 CPU organisation, sound programming cautions |
| §4 | 196 onward → | 65816 CPU reference (reading aid for the disassembly; nothing to implement) |
| Appendix A | 196–218 | **PPU data tables** (OAM format, BG mode summary, VRAM remap, CHR layout, offset-change format, CG-RAM map, priority, screen timing, colour-math block diagram) |
| Appendix B | 219–226 | DMA/H-DMA data formats, V-blank detection, register summary |
| Appendix C | 227–236 | SPC700 instruction set |
| Appendix D | 237–240 | **CPU↔APU IPL upload protocol** |

## Book II → PDF page map

| Manual section | PDF pages | Contents |
| --- | --- | --- |
| §1 | 10–90 | SA-1 |
| §2 | 91–280 | Super FX (GSU) |
| §3 | 281–326 | DSP1 maths coprocessor |
| §4 | 327–404 | Accessories: Super Scope, mouse, MultiPlayer 5 |
| — | 405–413 | Parts list, index |

None of this is used by SMAS. Note the "DSP" in §3 is the **DSP1 maths
coprocessor**, not the S-DSP sound chip; the sound DSP is Book I §3-7.
The three coprocessor sections are kept on the radar because libSoup is
meant to become a reusable library — see
`docs/HARDWARE_FIDELITY_PLAN.md` §H6.

Its table of contents lists three supplements — Game Content Guidelines,
**Super NES Video Timing Information**, and Bulletins — that are **not
present in this scan**: it ends at the parts list (p405–406) and index
(p407–413). The video timing supplement is the one piece of Book II that
would have mattered here; see `docs/HARDWARE_FIDELITY_PLAN.md` §H5.
