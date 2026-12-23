# Art on the wall

While nobody uses the panel it can be a picture on the wall. The first touch
brings the panel back, and does nothing else: it never switches a light.

Tap the gear at the top, then **Screen**, then **Art**.

- **Show art when nobody uses the panel**: on or off. It is on once the panel is
  connected to your home.
- **When it starts**: from 1 minute to an hour after the last touch.
- **Photos from**: Home Assistant, a folder of it you pick, or the panel. See
  below.
- **Pictures**: with the panel's own, tap one to leave it out. Twelve photos
  come with it.
- **A new picture**: from every minute to once a day, or never.
- **Around the picture**: nothing, a white mat, or a dark one.
- **Brightness**: less than the panel's own, or the same. What happens at night
  is under **Screen and night**, below.
- **Show the time on it**: with the degrees outside.

- **Photographers**: who took them.

**Show it now** shows how it looks. The photographer's name is in the top right
corner.

## Your photos, from Home Assistant

In Home Assistant open **Media**, then **My media**, and upload your photos
there. The panel shows them by itself, in place of its own. Take one out there,
and it is gone from the panel too. While a picture is on the wall the panel
looks every 20 seconds: a new photo is the next to show.

- Is there a folder named **Photos** (or Pictures, Fotos, Bilder...) in My
  media with photos in it, only that one shows, with the folders in it. So pictures a camera saves
  in My media stay off the wall.
- **Photos from > Another folder in Home Assistant** has all there is in Media:
  your folders, and albums of Google Photos, Immich, Synology and others, once
  they are set up in Home Assistant. In those the panel looks every 15 minutes.
- JPG and PNG, up to 12 MB each. HEIC, as iPhones save them, and WebP cannot be
  read: let the phone save or send them as JPG ("Most Compatible").
- Wide photos fill the screen. Upright ones show whole.
- While Home Assistant is away the panel's own photos show.

Is there no My media, or does it say that the folder does not exist? Then Home
Assistant has no `media` folder yet: make one beside `configuration.yaml`, or
where [its guide](https://www.home-assistant.io/more-info/local-media/setup-media)
says.

## Screen and night

Tap the gear at the top and then **Screen**.

- **Brightness**: full, medium, soft, or **By the light in the room**. For that
  the panel's camera looks for two seconds, three times a minute. Each picture
  is boiled down to one number inside the panel: none is kept, shown or sent. It
  is off until you pick it, and there only with a camera.
- **At night**: the screen dims, goes off, or stays as by day, a minute after the
  last touch. The first touch brings it back, and does nothing else.
- **The night starts** and **ends** when you say. The panel has the time from
  Home Assistant.
- **Screen off now**: until you touch it.

## Pictures on an SD card

They show with the panel's own, when Home Assistant has no photos or **Photos
from** says **The panel**.

Put them in a folder named `pictures` on an SD card, as PNG files, and put the
card in the panel. 1024 x 600 fills the screen exactly. Others are made smaller
to fit, with their edges cut where they have another shape; on a mat they show
whole. Phone photos are mostly JPG: save them as PNG first. PNG files saved as
"interlaced" cannot be read.

On a computer the folder is
`%LOCALAPPDATA%\CrowPanelHomeDashboard\pictures`.
