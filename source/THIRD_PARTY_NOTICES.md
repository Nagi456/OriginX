# Third-party notices

MyClientLauncher uses **nlohmann/json v3.12.0 (MIT)** to read installation and
version metadata. The unmodified single header is vendored at
`launcher/vendor/nlohmann/json.hpp`, from the pinned JSON dependency below.
Its MIT license is supplied beside that header and in `licenses/nlohmann-json/`.
MyClientLauncher also uses **TinyXML2 11.0.0 (zlib license)** for the original
MicrosoftGame.config XML. Its unmodified source/license are vendored at
`launcher/vendor/tinyxml2/`, with source archive and file hashes recorded in
`launcher/runtime.lock.json`. The license is also supplied in `licenses/tinyxml2/`.
MyClientLauncher also uses **Monocypher 4.0.2 (CC0-1.0 or BSD-2-Clause, at the user's
choice)** to check the Ed25519 signatures of the update lists. Its unmodified source and licence are
vendored at `launcher/vendor/monocypher/` (source archive monocypher-4.0.2.tar.gz, SHA256
38d07179738c0c90677dba3ceb7a7b8496bcfea758ba1a53e803fed30ae0879c). The licence is also supplied in
`licenses/monocypher/`.

The links on the launcher's home page show the marks of Discord, YouTube, X and TikTok, drawn from the outlines of
**Simple Icons (CC0-1.0)** in `launcher/SocialLinks.h`. The marks belong to their owners.

Standalone setup downloads the official, unmodified runtime dependencies at the
URLs and SHA256 hashes in `launcher/runtime.lock.json`: LeviLamina Client 26.51.6,
PreLoader 1.16.3, PeEditor 3.9.1, bedrock-runtime-data 26.51.1-client.7,
CrashLogger 1.3.3 and levilamina-loc 1.6.4. No such runtime binaries or Minecraft
files are bundled. The placements and PeEditor command follow their official
package manifests. PreLoader is proprietary software governed by its upstream
terms; PeEditor is GPL-3.0-or-later and is executed as a separate downloaded tool.
Upstream source/package references are included in the lockfile. No PreLoader,
PeEditor, lip or LeviLauncher implementation source was incorporated into the
MyClient launcher.

MyClientData dynamically links to **LeviLamina Client v26.51.6**, maintained by LiteLDev:

- Source: https://github.com/LiteLDev/LeviLamina/tree/32fcaa02baa38371b705358801c7d185c284233e
- License: LGPL-3.0 (COPYING.LESSER and accompanying GPL terms in COPYING).
- The SDK is used without source modifications. Its headers and required memory-operator definitions are compiled into the mod; the loader DLL is installed separately and is not bundled here.
- Full MyClient adapter source and rebuild instructions are supplied. You can rebuild/relink the adapter with a modified SDK. The exact loader version check in `client/MyClientData.cpp` and manifest must agree with your compatible development loader.
- Nothing in this distribution restricts reverse engineering for debugging modifications to the LGPL-covered library.

The SDK's header dependencies are downloaded from their upstream repositories at the revisions and SHA-256 hashes in `tools/client-sdk.lock.json`. Their license files are included in the binary distribution's `mods/MyClientData/licenses/` directory. They include EnTT (MIT), GLM (MIT), Microsoft GSL (MIT), LevelDB (BSD-3-Clause), RapidJSON (MIT and bundled notices), type_safe/debug_assert (MIT), expected-lite (BSL-1.0), fmt (MIT), ConcurrentQueue (BSD-2-Clause), stb (public domain/MIT), parallel-hashmap (Apache-2.0), nlohmann/json (MIT), PCG (Apache-2.0/MIT), Boost.PFR (BSL-1.0), magic_enum (MIT), and CTRE (Apache-2.0).

No Latite, Lamium, or MCBE_DX12_ModBase source was incorporated. Those repositories were consulted during SDK research. The integration uses the official LeviLamina API directly; no third-party project license is imposed on the existing MyClient UI by copying its implementation.

Microsoft's runtime and Windows SDK are build prerequisites subject to their own license terms; they are not included in this distribution. LLVM and xwin are build tools, not bundled runtime dependencies.

## Game Launch Helper (gamelaunchhelper.dll)

MyClientLauncher.exe embeds `gamelaunchhelper.dll`, built from the unchanged source in
`source/launcher/vendor/gamelaunchhelper` (https://github.com/flarialmc/gamelaunchhelper, commit 7fc59f5).
The launcher writes it into the Minecraft folder after installing a version, replacing the PC Bootstrapper.
The fork is licensed under the GNU General Public License v3 (`LICENSE-GPL.md` in that folder); the original
work by Aetopia is under the MIT License (`LICENSE-MIT.md`). Its source is available at the links above.

## MinHook (MyClientData.dll)

MyClientData.dll puts its function hooks in with **MinHook** (https://github.com/TsudaKageyu/minhook, commit
8af6b4a), Copyright (C) 2009-2017 Tsuda Kageyu, including the Hacker Disassembler Engine 64 by Vyacheslav
Patkov. The unchanged x64 source is vendored at `source/client/vendor/minhook` and compiled into the DLL. It is
distributed under the BSD 2-Clause license (`LICENSE.txt` there, and `mods/MyClientData/licenses/minhook/`).

## Lucide (the menu's module icons)

Most of the module icons in the OriginX menu (`tools/module_icons.json`, `ModuleIcons.h`) are shapes from
**Lucide** (https://lucide.dev), some of them changed or put together. Its license, as shipped with the icons:

```
ISC License

Copyright (c) 2026 Lucide Icons and Contributors

Permission to use, copy, modify, and/or distribute this software for any
purpose with or without fee is hereby granted, provided that the above
copyright notice and this permission notice appear in all copies.

THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.

---

The following Lucide icons are derived from the Feather project:

airplay, alert-circle, alert-octagon, alert-triangle, aperture, arrow-down-circle, arrow-down-left, arrow-down-right, arrow-down, arrow-left-circle, arrow-left, arrow-right-circle, arrow-right, arrow-up-circle, arrow-up-left, arrow-up-right, arrow-up, at-sign, calendar, cast, check, chevron-down, chevron-left, chevron-right, chevron-up, chevrons-down, chevrons-left, chevrons-right, chevrons-up, circle, clipboard, clock, code, columns, command, compass, corner-down-left, corner-down-right, corner-left-down, corner-left-up, corner-right-down, corner-right-up, corner-up-left, corner-up-right, crosshair, database, divide-circle, divide-square, dollar-sign, download, external-link, feather, frown, hash, headphones, help-circle, info, italic, key, layout, life-buoy, link-2, link, loader, lock, log-in, log-out, maximize, meh, minimize, minimize-2, minus-circle, minus-square, minus, monitor, moon, more-horizontal, more-vertical, move, music, navigation-2, navigation, octagon, pause-circle, percent, plus-circle, plus-square, plus, power, radio, rss, search, server, share, shopping-bag, sidebar, smartphone, smile, square, table-2, tablet, target, terminal, trash-2, trash, triangle, tv, type, upload, x-circle, x-octagon, x-square, x, zoom-in, zoom-out

The MIT License (MIT) (for the icons listed above)

Copyright (c) 2013-present Cole Bemis

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```
