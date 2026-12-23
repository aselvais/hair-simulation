# Hair simulation

A real-time 3D hair simulation in C++: a mannequin head with thousands of simulated
strands, and a control panel to change the hair and the physics while it runs.

**Live demo:** https://aselvais.github.io/hair-simulation/

![Curly hair while the head turns](docs/curly.png)

## Build and run (macOS)

Needs the Xcode command line tools and SDL3 (`brew install sdl3`).

```bash
make run
```

## Controls

| Input | Action |
| --- | --- |
| Left-drag | Orbit the camera |
| Scroll | Zoom (scrolls the panel when the pointer is over it) |
| Right-drag, or Shift + left-drag | Grab the head and turn / tilt it |
| Space | Pause |
| R | Reset the hair |
| H | Hide / show the panel |
| Esc | Quit |

Panel sections:

- **Hair type** – Straight, Wavy, Curly, Coily. Each sets typical curl, frizz, stiffness and hold values.
- **Shape** – length, length variation, curl size and spacing, frizz, how far the roots are combed back,
  number of strands and points per strand. Length and curl changes are live: the hair grows or curls in place.
- **Physics** – gravity (can be negative), bending stiffness, style hold, air drag,
  cohesion (strands dragging their neighbours along) and volume (strands pushing apart).
- **Wind** – speed, direction, turbulence.
- **Head motion** – turn, nod or shake automatically.
- **Look** – colour, strand thickness, shine.

## How it works

- `src/hair_sim.*` – the physics. Each strand is a chain of particles moved with Verlet integration
  and position-based constraints: fixed segment lengths, bending springs that remember the strand's
  rest shape (straight line, wave or helix), and an optional pull toward the styled pose.
  Hair-hair interaction uses a 48³ voxel grid of density and velocity rather than strand-strand contacts.
  The head, jaw, neck and shoulders are simple collision shapes (`src/head.h`).
- `src/renderer.*` – OpenGL 4.1. Strands are smoothed with Catmull-Rom splines and drawn as
  camera-facing ribbons with Kajiya-Kay style shading. Self-shadowing is ray-marched through the
  same density grid the physics uses.
- `src/ui.*` – a small immediate-mode panel; text is rasterised with CoreText.
- `src/main.cpp` – window, input, main loop.

The window, text and OpenGL setup are macOS-specific.

## Web version

`web/index.html` is the same simulation for the browser, as one self-contained page
(no server needed — open the file, or host it anywhere).

```bash
make web
```

This needs Emscripten (`brew install emscripten`). It compiles `src/hair_sim.cpp` — the same
physics the native app runs — to WebAssembly, and embeds it into `web/template.html`.

- `web/wasm_api.cpp` – the C entry points the page calls.
- `web/template.html` – the page: WebGL 2 renderer (a port of `src/renderer.cpp`), HTML controls,
  and the loader. Edit this, not `index.html`, which is generated.
- The physics is spread over background workers, each running its own copy of the WebAssembly
  on a share of the strands. Without workers the page simulates on one thread with less hair.
- The starting strand count depends on the device, and drops once if the device cannot keep up.
- `web/js-port.html` is an earlier version with the physics hand-ported to JavaScript.
  It needs no compiler but is slower and can drift from the C++.

## Screenshot mode

```bash
./hairsim --shot out.bmp --frames 300 --type 2 --length 40 --color 3 --wind 6
```

Runs the given number of frames, saves a BMP and exits. Options: `--type 0-3`, `--length cm`,
`--strands n`, `--points n`, `--gravity`, `--wind`, `--stiffness`, `--hold`, `--volume`,
`--cohesion`, `--motion 0-3`, `--color 0-6`, `--camyaw radians`.
