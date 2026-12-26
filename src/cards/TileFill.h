#pragma once

// How what is on a tile fills it, whatever size somebody gave it: the buttons
// for what is in a room, and the icon and the words of a plain device. In
// pixels, and without the engine, so that it is checked on a computer.

namespace Home
{

// The buttons of a room's tile: as large as they can be, in rows and columns
struct PartGrid
{
    // The most a tile has
    static constexpr int kMost = 6;

    int shown = 0;
    int columns = 1;
    int rows = 1;
    // Of a button
    float side = 0.0f;
    // Its words are at its right, rather than under it
    bool beside = false;
    // There is room for how it is, under its name
    bool says = false;
    // They have their names. In a small room with much in it they have not:
    // all of it at a glance says more than one device and "6 more"
    bool names = true;
    float cellWide = 0.0f;
    float cellTall = 0.0f;

    // For `count` devices, in a room of that size.
    static PartGrid Of(float wide, float tall, int count);

    // The middle of a button and of its words, from the top left of the room
    struct Spot
    {
        float x = 0.0f;
        float y = 0.0f;
        float left = 0.0f;
        float right = 0.0f;
        float name = 0.0f;
        float under = 0.0f;
    };
    Spot SpotOf(int part) const;
    int NamePixels() const { return side >= 84.0f ? beside ? 22 : 17 : side >= 72.0f ? 16 : 13; }
    int SaysPixels() const { return side >= 84.0f ? beside ? 17 : 15 : 14; }
};

// A device that has nothing more to show than its name and how it is
struct PlainFill
{
    float badge = 48.0f;
    float badgeX = 40.0f;
    float badgeY = 40.0f;
    // The words, and whether they are in the middle of the tile
    float left = 18.0f;
    float right = 0.0f;
    bool middle = false;
    float nameY = 0.0f;
    float saysY = 0.0f;
    int name = 17;
    int says = 13;

    // `measures`: what it says is a number, and all there is to it. `silent`:
    // it says nothing.
    static PlainFill Of(float width, float height, bool measures, bool silent);
};

}
