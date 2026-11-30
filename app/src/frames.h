// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtGlobal>

// What files-decode writes to its standard output, in the byte order of the machine
namespace Frames {

constexpr quint32 Magic = 0x31504641;

struct Header
{
    quint32 magic;
    quint32 sourceWidth;
    quint32 sourceHeight;
};

// Pixels follow, as premultiplied ARGB32 without padding. A width of 0 is the end.
struct Frame
{
    quint32 width;
    quint32 height;
    quint32 delay; // ms; at the end, 1 if there were more frames than are shown
};

// How it leaves
enum Exit { Good = 0, Broken = 2, TooLarge = 3, NoDecoder = 4, Refers = 5 };

constexpr int MostEdge = 2048; // of a still picture, as decoded
constexpr int MostMovingEdge = 450; // of one that moves
constexpr qint64 MostMovingBytes = 48 << 20;
constexpr int MostFrames = 300;
constexpr qint64 MostFile = 64 << 20;
constexpr qint64 MostSvgFile = 2 << 20;
constexpr qint64 MostPixels = 32 << 20;
constexpr qint64 MostMovingPixels = 4 << 20;
constexpr int MostSourceEdge = 32767;

}
