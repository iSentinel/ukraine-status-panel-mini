#pragma once
// Host-only stand-in for the SPI library: src/Gfx.cpp only asks for the
// SPI mode of the panel. Never on target include paths.
#define SPI_MODE3 3
