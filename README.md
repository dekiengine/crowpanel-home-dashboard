# CrowPanel Home Dashboard

A wall panel for your home, on a microcontroller. It shows and controls your own
[Home Assistant](https://www.home-assistant.io) on the
[Elecrow CrowPanel Advanced 9"](https://www.elecrow.com/crowpanel-advanced-9inch-esp32-p4-hmi-ai-display-1024x600-ips-touch-screen-wifi-6-support.html?idd=5) (ESP32-P4, 1024 x 600, touch).
Made with [Deki Engine](https://dekiengine.com).

![The Home page on the panel](docs/home.png)

## What it does

- **Home on one screen.** Camera, clock and weather, music, to-do list, scenes, a
  lamp and the heating, to use right there. Move and resize them as you like.
- **Your rooms, by floor.** Lights, heating and cooling, blinds, locks, sensors
  and more, read from Home Assistant. Nothing to write by hand.
- **Always your home as it is.** Rooms are Home Assistant's areas. Add, rename
  or move a device there and the panel follows by itself.
- **Pages of their own:** lights, climate, blinds, and pages you make yourself.
- **Edit on the panel.** Arrange how it shows: move, resize, hide and show
  tiles, make pages and scene buttons, with a finger.
- **In your colours.** Pick one for the tiles and one for the buttons; the rest
  follows.
- **Cameras** as moving video on a tile.
- **Art on the wall.** While nobody uses it, the panel shows a photo: yours from
  Home Assistant, or one of those that come with it. The first
  touch brings it back.
- **Set up on the panel:** Wi-Fi by QR code or password, sign-in from your phone.
  No computer and no cloud of ours. Your password stays with Home Assistant.

## Build it

You need the [Deki Editor](https://dekiengine.com), version 0.70 or newer, and
the panel on a USB-C data cable.

1. Open this folder in the Deki Editor. It fetches the engine packages.
2. Open **Build → Build Panel** and choose **Elecrow CrowPanel Advanced 9" (ESP32-P4)**.
3. Choose the panel under **Deploy To** and press **Build & Flash**.

To try it without a panel, press Play in the editor: it runs on the PC the same
way.

## Use it

- [Set up the panel](docs/HOME_ASSISTANT.md): connect it, arrange rooms, edit pages.
- [Art on the wall](docs/ART.md): the photos, and how to add your own.

## What is where

| Folder | What |
| --- | --- |
| `src/` | The app, in C++: `ha/` Home Assistant, `live/` cameras, `cards/` and `screen/` the pages, `setup/` the setup screens, `art/` pictures |
| `assets/` | Scenes, icons, fonts and photos |
| `tools/` | Python scripts that make the scenes and the art |
| `platforms/` | Settings for the panel and for the PC |
| `tests/` | Tests of the app's own code |

## Licence

Code and art: Apache 2.0, see [LICENSE](LICENSE). The photos and fonts keep their
own licences. Who made what is in [CREDITS.md](CREDITS.md).
