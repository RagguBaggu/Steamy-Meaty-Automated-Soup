# Licensing and attribution

## This project

Copyright (C) 2026 RagguBaggu

Licensed under the **GNU General Public License, version 3 or later**.
The full text is in [LICENSE](LICENSE).

## What that license does and does not cover

This matters, so it is spelled out rather than left implied.

The GPL applies to **the original work in this repository**: the C++
translation itself, `libSoup` (the SNES hardware abstraction under
`Source/Core/`), the asset pipeline (`Source/Assets/`), the tools under
`Tools/`, and the documentation.

It **does not** and **cannot** apply to the underlying game logic and data
of *Super Mario All-Stars*, which are the copyright of Nintendo. Nobody
involved in this project holds those rights, and applying a free-software
license to this repository is not a claim to them. This port is a
functional re-implementation; the rights in the original work are
unaffected by it, and the GPL grant here extends only as far as the
contributions actually owned by the contributors.

**No game assets are distributed in this repository.** Graphics, audio,
level data, and every other ROM-resident blob are extracted at runtime
from a copy of the game that the user must supply themselves. See the
asset pipeline in `Source/Assets/`.

## Upstream

This port is hand-translated from the
[`Yoshifanatic1/SMW-SMAS-SMASW-Disassembly`](https://github.com/Yoshifanatic1/SMW-SMAS-SMASW-Disassembly)
disassembly, which is itself licensed GPL-3.0 for the disassembly authors'
original contribution — the labels, symbol names, comments, structural
decomposition, and build tooling, as distinct from the disassembled code.

This port deliberately preserves that naming and structure (`CODE_03AD74`,
`SMB1_HandlePlayerLevelCollision`, `ROUTINE_SMAS_InitAndMainLoop`, and so
on) because doing so is what makes byte-exact verification against the
real cartridge tractable. That annotation layer is the disassembly
authors' own copyrightable work, so this port is treated as a derivative
of it and carries the same copyleft terms. That is both the legally
conservative reading and the outcome their choice of license asks for.

The disassembly is *not* vendored or redistributed here. It is a separate
local checkout used as a porting reference.

## Third-party components

| Component | Location | License |
|---|---|---|
| snes_spc (SPC-700 + DSP core, by blargg) | `ThirdParty/snes_spc/` | LGPL-2.1-or-later |
| SDL3 | via vcpkg | Zlib AND MIT AND Apache-2.0 AND BSD-3-Clause |
| Dear ImGui | via vcpkg | MIT |
| vcpkg | `ThirdParty/vcpkg/` (build tooling) | MIT |
| apclientpp (Archipelago client, by black-sliver et al.) | `ThirdParty/apclientpp/` (submodule) | MIT |
| wswrap (websocket wrapper, by black-sliver) | `ThirdParty/wswrap/` (submodule) | MIT |
| WebSocket++ 0.8.1 (with its bundled base64, SHA-1, MD5 and UTF-8 validation) | `ThirdParty/websocketpp/` (submodule) | BSD-3-Clause (bundled parts: Zlib, BSD-3-Clause, Zlib, MIT) |
| Asio 1.12.2 (standalone) | `ThirdParty/asio/` (submodule) | BSL-1.0 |
| nlohmann/json | via vcpkg | MIT |
| OpenSSL 3 | via vcpkg | Apache-2.0 |
| zlib | via vcpkg | Zlib |
| CA certificate bundle (curl's extract of Mozilla's root certificates) | `ThirdParty/cacert/cacert.pem` (data, copied beside the executable) | MPL-2.0 |

All of the above are compatible with GPL-3.0. Two notes on why:

- `snes_spc` is offered as "version 2.1 of the License, or (at your
  option) any later version", so it may be taken under LGPL-3.0, which is
  compatible with GPL-3.0. A hypothetical LGPL-2.1-**only** version would
  not have been.
- SDL3 includes Apache-2.0 components. Apache-2.0 is compatible with
  GPL-3.0 but **not** with GPL-2.0, so version 3 is the only workable GPL
  version for this project independent of the upstream question.

`ThirdParty/snes_spc/` retains its own `LICENSE.txt` and per-file notices;
nothing here relicenses it.

The Archipelago client's components (added for AP1, docs/AP1_PLAN.md) were
checked against their own licence files: `apclientpp/LICENSE` and
`wswrap/LICENSE` (MIT), `websocketpp/COPYING` (BSD-3-Clause for the
library; its bundled base64 and MD5 under Zlib-style terms, SHA-1 under
BSD-3-Clause, UTF-8 validation under an MIT-style licence),
`asio/asio/LICENSE_1_0.txt` (BSL-1.0). OpenSSL 3 is Apache-2.0, which, like
SDL3's parts, is compatible with GPL-3.0 only. MPL-2.0 (the CA bundle) is
GPL-3.0-compatible through its secondary-licence clause, and the bundle is
data the client reads, not code linked in.
