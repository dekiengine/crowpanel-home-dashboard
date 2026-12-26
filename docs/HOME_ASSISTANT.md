# Set up the panel

The panel shows and controls your own home, with
[Home Assistant](https://www.home-assistant.io). You need no code and no
computer. A new panel starts with the two steps to do.

## What you need

- Home Assistant, running in your home network, with its address, such as
  `http://192.168.1.20:8123`. An `https://` address works too, such as the one
  of Home Assistant Cloud, when its certificate is from a known authority. A
  certificate Home Assistant made itself cannot be checked: use the `http://`
  address then.
- The name and password you sign in to it with.

## Connect it

1. Tap **Choose Wi-Fi**. Two ways to join:
   - **Scan it from your phone**: let your phone show the QR code of your Wi-Fi
     and hold it in front of the panel's camera. On Android it is under Wi-Fi
     settings, your network, *Share*. On an iPhone it is in the *Passwords*
     app, under Wi-Fi. The camera is on only while that page is open, and its
     pictures are never kept.
   - Or tap your network and type its password.
2. Tap **Connect**. The panel looks for Home Assistant by itself. Tap yours, or
   **Type the address** if it is not there.
3. The panel shows a QR code. Point your phone's camera at it and open the
   link: it is Home Assistant's own sign-in page, so your phone can fill in the
   password it has kept. The phone must be on the same Wi-Fi. You
   can also type the address next to the code in its browser, with the
   `http://` in front. Home Assistant
   names the address that wants to come in; that is the panel, and the panel's
   screen shows the same one.
4. Look at the panel. It has filled in your rooms. Tap **Done** to see your
   home.

No phone at hand? **Type it here instead** asks for your name and password on
the panel, and for the code of your second step if you use one.

With the phone your password never comes to the panel. Typed on the panel it is
used once, to sign in, and is not kept. Either way the panel gets a key of its
own. In Home Assistant it is in the list of long-lived access
tokens, on the **Security** tab of your profile, as *Home panel* and a number.
Delete it there and the panel is locked out.

## Change it

You can change how the panel shows your home. What there is, its names and
its rooms are Home Assistant's (see
[Home Assistant decides what there is](#home-assistant-decides-what-there-is)).
One thing you can change there from here: the name of a device.

**Hold the menu on the left** for half a second: the page whose button you hold
opens, ready to be changed. Or **hold a tile**: it comes off its place at once,
and you can move it with the same finger. Everything you can change gets a
pencil, and **Done** at the top ends it. A short guide shows the first time; the
gear at the foot of the menu has it too, under **Help and reset**:

- **Drag** a tile to where you want it. The others make room. Where there are
  more tiles than fit, hold it for a moment first, as a quick move up or down
  scrolls.
- **Pull the corner** of a tile to make it larger or smaller: one place, two side
  by side, two above each other, or two by two. A frame goes with your finger, and the tile in it
  already shows the size it will get. Rooms, the devices inside a room and every other page
  work the same.

- Tap a **room** for which of its lights and devices show, and the
  thermostat and sensors of its tile. Its name, and what is in it, you change
  in Home Assistant.
- Tap a **button at the bottom** to change what it does.
- The **button in the menu** with the pencil is the page you are on. Tap it to
  rename it, give it another icon or hide it.
- The tile with a **+** puts more on that page, as **Show more** at the top does.
- Tap a **device** on a page for its size and place, and **Rename** to give it
  another name. The new name is Home Assistant's own, so it is the same everywhere. The
  user the panel signed in with has to be an administrator for that.

You can go from page to page meanwhile. Nothing is switched by accident: while
the pencils show, a tap only opens settings. **Done** at the top ends it.

**Home** starts filled with what your home has: a camera, the clock and the
weather, music, a to-do list, your scenes, a lamp, the heating. Change it as you
like. **Rooms** fills itself with the rooms of Home Assistant: there you only
choose how they look and their order.

**Show more** at the top is for the page you are on, and has the same on every
page but **Rooms**: all that is in Home Assistant, by kind. Tick what you want to
see on that page, or take the tick away. What came to Home Assistant lately is at
the top. A new device is not added here but in Home Assistant.

A long list of devices opens with the kinds there are, such as **Lights** or
**Cameras**, and how many of each. Tap one to see only those.

It has **Search devices** at the top, for all kinds at once. Type part of a name
or of a room: the line under the box says at every letter how many fit, and
which. Capitals and accents do not matter, so "lampara" finds "Lámpara".
**Show** gives the list of those, and the cross all of them again.

The arrow at the top left always takes you one step back. **Done**, or the arrow
on the first page, keeps what you changed. Only a new name for a
device changes Home Assistant. Something new at home has to be in Home Assistant first, and
then it is on the panel by itself.

The bell at the top has the notifications: water, smoke or gas that goes on, new
devices that wait for a place, and a sign-in that is needed again. A dot on it says
there is one, and the bell is red for water, smoke and gas. Tap a line to see to
it; it goes from the list once that is done.

The gear at the foot of the menu has all the settings, in six parts:

- **Pages and rooms**: the rooms, the pages of the menu, the scene buttons, the
  weather, lock and vacuum at the top of the screen, the blinds, and the meters
  that count for the energy.
- **Colours**: one for the tiles and one for the buttons, out of six each or any
  of your own. Beside them you see at once how it looks.
- **Screen**: how bright it is, what it does at night, and the art it shows while
  nobody uses it.
- **Warnings**: which sensors for water, smoke and gas the panel warns of.
- **Connection**: Wi-Fi and Home Assistant.
- **Help and reset**: the short guide, and **Reset to default**. That puts the
  pages, tiles and settings of the panel back as they came, after it has asked.
  Wi-Fi and your sign-in stay, and nothing changes in Home Assistant.

## Home

What you use most, on one screen. A larger tile does more:

- A **lamp** or a **blind** two tiles tall has a bar: slide it up and down. A lamp
  with colours has three of them to tap, and the button at the top switches it.
- The **heating** has a dial, with a button for cooler and one for warmer.
- A **to-do list** has boxes to tick. What is ticked has a cross beside it, which
  takes it off the list.
- **Scenes** has your first four scene buttons.
- A **camera** shows its picture. Your front door's lock is a button on the camera
  you chose for it. To open the door you tap twice, so that nobody does by accident.
- The **clock** has the weather too. Tap it for the days to come.

## Your rooms

- **Rooms** has a tile for every room, with a button for each of its lights, blinds,
  plugs and speakers. What is on is lit; a tap switches it. The heating's button
  opens the room, and so does the last one when there are more. A garage door or a
  gate that is open, or a door that is unlocked, is named on the tile.
- Tap the tile to go into the room. All its devices are there: lamps, heating,
  blinds, plugs, the music. The arrow at the top goes back.
- Tap a device and the right side of the screen has all there is to set on it:
  how bright a lamp is and how warm its white or which colour, the dial of a
  thermostat and
  whether it heats or cools, how far a blind is open, the speed of a fan, the
  volume of a speaker. A lamp with colours has a field of all of them: slide a
  finger over it, paler colours are lower down. The dots under it are the ones
  picked most. Blinds, curtains, windows, doors and gates have a drawing
  that opens and closes with the real one.
- The round button on a tile switches that device at once.
- More than fits? Slide the tiles up and down.
- More than one level? Their names above the rooms change between them.

### Home Assistant decides what there is

The panel keeps no list of its own that could say something else. What your
home has, what each thing is called and which room it is in are Home
Assistant's, always:

- The rooms are Home Assistant's **areas**, by their names there. An area with
  nothing to switch or read in it is no room.
- A device is in the room of its area. Move it to another area, rename it, or
  rename the area, and the panel follows in a few seconds, without anybody
  doing anything on it.
- A lamp, plug, blind or other device you add shows by itself: in its room, and
  on **Lights** or the other page of its kind, also when you arranged that page
  yourself. One you delete is gone from the panel too.
- While Home Assistant starts, the panel waits until it has all its devices.
- A device with no area is in no room. It is on the page of its kind, and the
  line under the greeting says **1 new device**. Tap it to see which, to show it
  in more places or to hide it. The line stays until somebody did.
- Only what you switch or work counts as a device: the sensors, buttons and
  settings one brings along do not.

What is yours on the panel is how it shows all that: the order of the rooms and
their pictures, the pages and what is on them, the size of a tile, the buttons
at the bottom. What you take off a page stays off, also when
the home changes.

While a blind moves, or a lamp is dimmed from somewhere else, the bars and
numbers count every percent on the way instead of jumping. Some blinds only tell
Home Assistant where they are once they stop. When you open or close one of
those on the panel, the panel shows about where it is, from how long it took
before, and puts it right as soon as Home Assistant knows. A small white mark on
the bar is where it goes, and the picture shows that too, faintly.

How long each blind takes is kept in Home Assistant, with the user the panel
signed in as. Set the panel up anew, or use another one with the same user, and
it is known again. Nothing has to be installed for that, and it is in Home
Assistant's own backups.

### The menu on the left

**Lights**, **Climate**, **Blinds**, **Security**, **Media** and **Switches**
each show all there is of one kind, from every room. **Security**
has the locks, alarm, sirens, cameras and doorbell, and **Media** what plays
music or films.

None of them is there at first: every device is in its room, and the menu stays
short, with **Home** and **Rooms**.

To arrange it as you like, tap the gear, then **Pages and rooms** and **Pages**.

- Tap a button in the list to rename it, give it another icon, or hide it. The
  arrows move it.
- **Add a page** has **Lights**, **Blinds** and the like ready made, with all
  there is of that kind.
- Every page but **Rooms** is yours to arrange. Hold its button in the menu: drag a
  tile to move it, pull its corner to resize it, tap it to take it off, or tap
  **Show more**. The
  first change makes a page of a kind your own, with the devices it has then;
  from there on it stays as you arrange it and no longer changes with the home.
  **Choose what it shows** in this list is the same as **Show more**.
- There is room for eight buttons. **Start the menu again**
  leaves only **Home**.

### Pages of your own

Put what you like together on a page: the garden, the laundry, all your cameras.

1. Hold the menu and tap **Add page** at its end. With
   cameras at home there is also **Cameras**, ready made.
2. Give it a name. Its icon goes by the name, and you can pick another. Then find
   the devices for it. Any of these can be on it: lamps, plugs, fans, heaters, blinds, garage doors, locks,
   cameras, scenes, buttons, music players, and sensors such as windows, leaks,
   the washing machine or the power it uses.
3. To arrange the page, hold its button in the menu. Drag the tiles and pull their
   corners, or tap one and choose below: **Rename**, **Replace** to put another
   device in its place, or **Remove**.

Some show more on a larger tile:

- A **music player** has the cover, the title and its buttons, and on a big tile
  how far the song is.
- **Energy today** has a bar for every hour, from the grid and from your solar
  panels. It is there once the meters are picked under **Pages and rooms**,
  **Energy**.
- The **power** you use now has a line of the last minutes.

Up to four music players on a page show their cover; more than that have a plain
tile.

On the page a camera shows what it sees on its tile, moving; tap it to see it
large. A camera Home Assistant has no moving picture of gives a new picture
every few seconds instead. A sensor only shows how it is. A lock or a garage door
takes two taps to open, and so does sounding a siren. An alarm system asks for
its code to arm or disarm it, if it has one.

Tap a device for the rest it has: the mode of a water heater or a humidifier
and how damp the air is to be, the value of a number or the choice of a list,
an update to install or skip, an automation to run now, what is coming on a
calendar, a to-do list to add to, tick off and clear, and for a music player,
what to play from its playlists and favourites.

### The buttons at the bottom

They set many things at once, such as *Good night*. There is room for four.

1. Set your home as you like it: lights, heating, blinds.
2. Hold one of the buttons, or tap **New scene**.
3. Pick what it is to set, and tap **Keep my home as it is now**.

On that same card you can rename the button or remove it. A button can also run
a scene or script of Home Assistant: tap the gear and pick it
under **Pages and rooms**, **Scene buttons**. Lamps keep their colour too.

### The front door

Put your door camera, the lock and the doorbell on a page with **Show more**. The
camera shows what it sees, the doorbell says when it last rang, and the lock's
tile locks and unlocks the door. You cannot talk through it.

While the door is not locked, the top of the screen says so on every page: a tap
there locks it. If your lock wants a code, the
panel asks for it. It sends it to Home Assistant once and does not keep it. Do
you not want to type it each time? Then set a default code for the lock in Home
Assistant, in the lock's own settings. Know that anybody at the panel can open
the door then.

### Water, smoke and gas

A leak sensor that gets wet, or a smoke or gas alarm that goes off, takes the
whole screen: what it is, in which room and since when. It comes up over
everything, also when the screen is off at night. **I have seen it** puts it
away.

- While it goes on, a red card stands at the top left in place of the greeting.
  Tap it to see the warning again.
- If it is over before anybody saw it, the warning stays and says so.
- There is nothing to set up. The panel takes the sensors of the kinds moisture,
  smoke, gas and carbon monoxide from Home Assistant, also those you hid. To get
  no warning from one, such as a rain sensor, take its tick away under
  **Warnings** in the settings.
- It makes no sound. It needs Home Assistant and your Wi-Fi to work, so it is no
  replacement for a smoke alarm that is loud by itself.

## Good to know

- What you do not have is not shown, and nothing is made up.
- Energy and solar come from the meters you picked for the **Energy** page in
  Home Assistant. Set that page up first and the panel fills them in by itself.
  What a home battery takes and gives is not counted.
- The time comes from your Home Assistant, which knows where you live. There is
  nothing to set, not for summer time either.
- Tap the weather at the top for the next hours and days, from Home Assistant's
  own forecast.
- If Home Assistant does not answer, the tiles turn dim and keep what they last
  showed, and the line under the greeting says since when. The panel keeps
  trying until it is back.
- Unlocking the front door takes two taps, so nobody does it by accident.
- With an `http://` address the link is not encrypted, and neither is signing
  in: use it in a network you trust. With an `https://` address both are.
- **Disconnect from Home Assistant**, under **Connection**, forgets the
  address, the key and your rooms. The panel starts again with its two steps.
