# Doomenstein-3D Project Overview

## Purpose
A demo project showcasing raycasting techniques used in classic games like DOOM and Wolfenstein 3D.

## Tech Stack
- Language: C (C2x standard)
- Graphics: SDL2
- Build: Make
- Platform: macOS/Linux

## Source Files
- `src/main_doom.c` - DOOM-style software renderer with sectors and portals
- `src/main_wolf.c` - Wolfenstein 3D-style grid-based renderer

## Resources
- `res/level.txt` - Level data for DOOM renderer (sectors and walls)

## Code Style
- Custom type aliases (f32, u32, v2, etc.)
- GNU C extensions used (statement expressions, compound literals)
- Macro-heavy for vector operations
- No line comments unless explaining complex logic
