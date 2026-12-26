# Credits

CrowPanel Home Dashboard started as a copy of the Smart Home panel (same code,
art and tools), made for the Elecrow CrowPanel Advanced 9" showcase.

## Art

The panel's pictures, but for the photos below, were made by DevKirbyrawr with AI
assistance. They are drawn by the scripts in `tools/` and written to `assets/sprites/home/`. The ceramic
of the tiles (`src/common/Glaze.cpp`) and the blinds, windows and doors that open and close are
drawn by the panel itself (`src/art/OpeningArt.cpp`), made the same way.

## Photos

The photos the panel shows while nobody uses it are by these photographers, on
[Unsplash](https://unsplash.com). Their names are on the photos too.

| Photo | By | Page |
| --- | --- | --- |
| blue_mountains | Alessio Soggetti | https://unsplash.com/photos/PdGBci-4jR8 |
| aurora | Jonatan Pie | https://unsplash.com/photos/EvKBHBGgaUo |
| night_dune | Mike Iukhtenko | https://unsplash.com/photos/a2kD4b0KK4s |
| sea | Harli Marten | https://unsplash.com/photos/n7a2OJDSZns |
| castle | Andreas Slotosch | https://unsplash.com/photos/CEX9Y1gZQjg |
| autumn | Aaron Burden | https://unsplash.com/photos/Qy-CBKUg_X8 |
| dune | Tim Arterbury | https://unsplash.com/photos/hoT_2bL5LxU |
| pier | Fabrice Villard | https://unsplash.com/photos/k87jn9fnYdY |
| blossom | Annie Spratt | https://unsplash.com/photos/r9eIL7jtenc |
| red_dune | Mikk Tõnissoo | https://unsplash.com/photos/PWf-Dr2qpOo |
| forest_lights | Vincent Guth | https://unsplash.com/photos/62V7ntlKgL8 |
| daisies | Wyxina Tresse | https://unsplash.com/photos/CoG1AXUsylg |

They are used under the [Unsplash License](https://unsplash.com/license): free to
use, also commercially. They may not be sold without significant changes, nor
collected to build a service like Unsplash. `tools/make_pictures.py` makes
`assets/pictures/` from `tools/photos/`: cut to the screen's shape, in 256
colours.

## Fonts

Nunito (Medium, SemiBold and Bold), by The Nunito Project Authors
(https://github.com/googlefonts/nunito). The three weights are cut from the
variable font, with another line height. Licensed under the SIL Open Font
License 1.1: see `LICENSES/Nunito-OFL.txt`.

Jost (Book), by The Jost Project Authors
(https://github.com/indestructible-type/Jost), for the names and the time on the
photos. Licensed under the SIL Open Font License 1.1: see `LICENSES/Jost-OFL.txt`.

## Code

CrowPanel Home Dashboard is built on the Deki engine (https://github.com/dekiengine).

The camera's pictures and the album covers are read with stb_image
(https://github.com/nothings/stb), by Sean Barrett and contributors, in
`src/vendor/stb_image.h`. Public domain or MIT, as you choose: see `LICENSES/stb_image.txt`.

## Licence

CrowPanel Home Dashboard's code and art are licensed under the Apache License 2.0: see
`LICENSE`. The photos are not: they keep the Unsplash License. The fonts keep their
own licences (`LICENSES/Nunito-OFL.txt`, `LICENSES/Jost-OFL.txt`).
