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
| torii | Wu Hsien Yu | https://unsplash.com/photos/2gGPUM_z1XA |
| karst_hills | Willian Justen de Vasconcellos | https://unsplash.com/photos/hBEIZOrIpRs |
| autumn_pavilion | Ken Cheung | https://unsplash.com/photos/ME5iYXcTlLc |
| snow_shrine | Julien | https://unsplash.com/photos/7ddfSxTiCAs |
| stone_pillars | Robynne O | https://unsplash.com/photos/CRvaC071ZXo |
| hanok_roof | Clark Gu | https://unsplash.com/photos/k0iw0jMnuCQ |
| koi_pond | Sora Sagano | https://unsplash.com/photos/Dksk8szLRN0 |
| winter_lake | Chaofeng | https://unsplash.com/photos/3iAkDtsoS28 |
| blue_ridges | Karl Hedin | https://unsplash.com/photos/cOci1-Hnkxo |
| pagoda | Manuel Cosentino | https://unsplash.com/photos/n--CMLApjfI |
| garden_pond | Sergio Li | https://unsplash.com/photos/SP7r0cIq1zQ |
| misty_pines | Minku Kang | https://unsplash.com/photos/oLMfGXRw048 |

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
