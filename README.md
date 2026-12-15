# Ashwa

*Ashwa* (अश्व) is Sanskrit for horse. In this open-world game you **are** the horse. Pick a breed, wander a big valley of meadows, lakes, villages and ruins, and graze. There are no enemies and no timer: it's a calm game for passing the time.

Written in C++20 with SDL2 and OpenGL. All 3D models (horses, animals, people, trees, buildings) are generated procedurally by Blender scripts in [`assets/blender`](assets/blender). It runs on desktop Linux and on Android. The CMake build is portable, but Windows and macOS haven't been tested.

![A Marwari in the morning meadow](docs/images/morning.jpg)

| | |
|---|---|
| ![Golden hour](docs/images/golden_hour.jpg) | ![Galloping across a trail](docs/images/gallop_dust.jpg) |
| ![The village well](docs/images/village.jpg) | ![The wild herd](docs/images/wild_herd.jpg) |
| ![Moonlit sheep and fireflies](docs/images/night.jpg) | ![Android, touch controls](docs/images/android.jpg) |

## What's in the valley

- **10 horse breeds.** Each has its own shape, coat, speed, stamina and size:
  - Marwari, with its curled ears
  - Arabian
  - Thoroughbred
  - Mustang
  - Friesian
  - Clydesdale
  - Appaloosa
  - Palomino
  - Pinto
  - Shetland pony
- **Grazing.** Hold *Eat* where the grass is tall. Your belly fills, the grass you eat is cropped short, and it regrows over the next few minutes.
- **12 landmarks to discover:**
  - Windmill Hill
  - Lotus Lake
  - Stone Circle
  - Great Banyan
  - Hillside Village
  - Temple Ruins
  - Sunflower Fields
  - Old Orchard
  - Watchtower Ridge
  - Shepherd's Camp
  - Wild Horse Valley
  - Moonlit Pond
- **Animals and people:**
  - chital deer, zebu cattle, sheep, foxes, village dogs, hares and mynas
  - villagers who wave and sometimes hold out an apple for you
  - a wild herd that will follow you once it trusts you
- **A full day and night cycle** (24 real minutes): sunrise, golden hour, blue twilight, then a moonlit night with fireflies.

## Graphics

- **Sky:** physically based single-scattering atmosphere, with drifting clouds, stars and moon.
- **Shadows:** cascaded shadow maps.
- **GPU grass:** hundreds of thousands of blades.
  - Colour patches, clumps and height that vary across the field
  - Rounded blades with light shining through them
  - Wind gusts that roll across the meadow
  - Grass that bends away from hooves
- **Skeletal animation:** walk, trot, canter and gallop gaits, plus jumping, rearing and grazing. Animals and people are animated too.
- **Water:** refraction and screen-space reflections.
- **Atmosphere:** height fog, ray-marched light shafts, and eye adaptation as the light changes.
- **Post-processing:** ambient occlusion, bloom, ACES tone mapping and FXAA.
- **Particles:**
  - hoof dust that billows on trails
  - clods and torn grass at a gallop
  - splashes
  - pollen, fireflies and campfire smoke
- **Trees and buildings:** three levels of detail for distant trees.
- **Quality presets:** high, low and phone.

## Controls

| | Keyboard / mouse | Gamepad | Touch |
|---|---|---|---|
| Move | **W** go, **A / D** turn, **S** turn back | left stick | left-side joystick |
| Gallop / walk | hold **Shift** / hold **Ctrl** | RB / LB | **RUN** |
| Graze | hold **E** or right mouse | X | **EAT** |
| Jump | **Space** | A | **JUMP** |
| Look around | drag with left mouse, wheel to zoom, **Q / Z** | right stick | drag on the right |
| Neigh / rear | **N** / **R** | B / Y | **NEIGH** / **REAR** |
| Map, time, HUD | **M**, hold **T**, **H** | | |
| Pause | **Esc** | Back | **II** |

The keyboard steers relative to the horse, the way a rider would. The stick and touch joystick steer relative to the camera.

## Building

### Desktop (Linux)

You need CMake 3.22+, a C++20 compiler, SDL2 and GLM.

```sh
sudo apt install cmake ninja-build libsdl2-dev libglm-dev   # Debian / Ubuntu
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/ashwa
```

On a laptop with two GPUs, run the game on the discrete one, for example on Linux with NVIDIA:
`__NV_PRIME_RENDER_OFFLOAD=1 __GLX_VENDOR_LIBRARY_NAME=nvidia ./build/ashwa`.
For reference, it averages about 200 fps at 1080p on high quality on an RTX 4050 Laptop GPU.

`./build/ashwa --help` lists the options: quality, breed, time of day, start position, screenshot, benchmark, autopilot and scripted input.

### Android

You need the Android SDK with NDK r26 and JDK 17.

```sh
cd android
./gradlew assembleRelease
adb install -r app/build/outputs/apk/release/app-release.apk
```

The APK targets Android 7.0+ (OpenGL ES 3.0) on arm64 and x86_64 devices. It is signed with a local key; set `ASHWA_KEYSTORE` and `ASHWA_KEYSTORE_PASSWORD` to use your own.

### Models

The `.glb` files in `assets/models` are committed, but you can rebuild them all with Blender 4.x or later:

```sh
blender -b --python assets/blender/horse.py   -- assets/models
blender -b --python assets/blender/animals.py -- assets/models
blender -b --python assets/blender/people.py  -- assets/models
blender -b --python assets/blender/props.py   -- assets/models
```

## Testing

```sh
ctest --test-dir build --output-on-failure
```

The test suite covers:
- world generation: determinism, spawn point, lakes, mountains, collision, and grazing with regrowth
- horse physics: gaits, stamina, jumping, deep water, the valley edge, breeds
- animation poses
- NPC behaviour: fleeing, populating the valley, villagers offering treats
- the day/night atmosphere
- synthesised audio
- validation of every model file and rig
- the touch layout on different screen shapes

The game also has hooks for testing on a real GPU:

```sh
./build/ashwa --benchmark 30 --autopilot            # prints a BENCHMARK line
./build/ashwa --breed arabian --input-script "w:0.5:4,shift:1:4,d:2:3" \
              --screenshot drive.png --screenshot-delay 5   # presses real keys, logs where the horse went
```

## Layout

```
src/core    window, input, logging, maths
src/gfx     renderer, shaders, post-processing, particles, UI
src/anim    skeletons and procedural animators (quadruped, biped, bird)
src/world   terrain, biomes, trails, lakes, props, grazing
src/game    game loop, horse, NPCs, camera, atmosphere, HUD
src/audio   mixer and synthesised sounds and music
assets      shaders, generated models, Blender scripts
android     Gradle project wrapping the same sources
tests       unit and integration tests
```

## License

MIT, see [LICENSE](LICENSE).
