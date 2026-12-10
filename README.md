# Lost Temple Escape

A 3D escape game built from scratch in **C++ and OpenGL (GLUT)**. Find the keys, survive the traps and get out of the lost temple, across two levels, in first or third person.

> Course project for DMET502 Computer Graphics, German University in Cairo.
> Team: [add teammates' names, or remove this line if it was solo work]

| Level 1: Jungle Ruins | Rolling boulder and collapsing bridge |
|---|---|
| ![Jungle ruins](screenshots/level1_jungle_ruins.png) | ![Boulder and bridge](screenshots/level1_boulder_bridge.png) |
| **Level 2: Temple Interior** | **Escape: keys on the altars** |
| ![Temple with lava pit](screenshots/level2_temple_lava.png) | ![Escaped](screenshots/level2_escape.png) |

## Gameplay

**Level 1: Jungle Ruins**
- Explore ruins with Egyptian pyramids, Greek columns and an Aztec temple.
- Collect the golden keys and dodge a **rolling boulder trap**.
- Open the gate and cross a **collapsing bridge**.

**Level 2: Temple Interior**
- Place the keys on the **glowing altars**.
- Avoid the **lava pit** and **moving walls**.
- Step on **pressure plates** to open the inner door, then reach the final door to escape.

## Features

- **First- and third-person camera**, switched with the right mouse button, with mouse look.
- **Player physics**: walking, sprinting, jumping with gravity, and respawning after a trap.
- **Dynamic lighting** with two OpenGL lights: sunlight in the jungle, torchlight in the temple, and a golden light when you win.
- **Procedural textures** for grass and stone, generated in code with no image files.
- **Scenery built from primitives** (cubes, spheres, cones, cylinders): pyramids, columns, temples, torches and altars.
- **HUD** showing the level, key count, controls and objectives.
- **Sound effects** for key pickup, gate and final door (Windows only).

## Controls

| Key | Action |
|---|---|
| W A S D | Move |
| Space | Jump |
| Shift | Sprint |
| Mouse drag | Look around |
| Right click | Switch first / third person |
| P | Interact (altars, pressure plates) |
| R | Respawn / restart |
| Esc | Quit |

## Building and running

**macOS** (the code includes `<GLUT/glut.h>`):

```bash
clang++ -std=c++17 lost_temple_escape.cpp -framework OpenGL -framework GLUT -o lost_temple_escape
./lost_temple_escape
```

Apple has deprecated OpenGL, so the compiler prints deprecation warnings, but the game still builds and runs. Add `-Wno-deprecated-declarations` to hide them.

**Linux / Windows:** install freeglut and change the include to `<GL/glut.h>`. On Windows, keep the `.wav` files next to the executable to hear the sound effects.

## Tech

C++ · OpenGL (fixed-function pipeline) · GLUT · 3D transformations · lighting · texturing · collision detection · game state logic
