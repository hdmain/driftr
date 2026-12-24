<div align="center">

<img src="SourceArt/T_Wolf.png" alt="" width="110">

# DRIFTR

**Grip when you want it. Slide when you ask.**

A drift and road game with its own tyre and drivetrain simulation, ten cars, eight maps and online lobbies.<br>
It runs as a Windows game in Unreal Engine 5 **and** in the browser, and both play together on the same server.

![Unreal Engine 5.8](https://img.shields.io/badge/Unreal_Engine-5.8-0E1128?logo=unrealengine&logoColor=white)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![Go server](https://img.shields.io/badge/Server-Go-00ADD8?logo=go&logoColor=white)
![WebAssembly](https://img.shields.io/badge/Browser-WebAssembly-654FF0?logo=webassembly&logoColor=white)

<img src="Docs/docks.jpg" alt="An orange coupe drifting at 49 degrees past stacked containers" width="100%">

</div>

## What is in it

- **A real simulation.** Tyre slip, temperature and load, turbo, clutch, gearbox, differentials, ABS, traction and stability control, all in plain C++ that does not depend on the engine.
- **Eight maps, five moods.** Golden hour, night, clear day, rain and snow. Cars leave tracks in the snow and it blows off the bodywork as you speed up.
- **Three modes.** Free roam, a 90-second score attack, and one timed pass of the course.
- **Traffic** on the expressway, with points for close passes.
- **First person** with working mirrors, and mouse look in every camera.
- **Garage and tuning.** Paint, liveries, body kits, wings, wheels, underglow and stickers, plus the setup of the car itself.
- **Online lobbies** for up to 12 players, with chat, collisions and shared traffic.
- **Steering wheels.** Made for the Logitech G29 with pedals and H-shifter. Every control can be rebound, and one control can do two things.

| | |
|:---:|:---:|
| ![Drifting on a snowy car park](Docs/biedronka.jpg) | ![First person on the expressway at night](Docs/cockpit.jpg) |
| Snow on the car park | First person at 200 km/h |
| ![Garage](Docs/garage.jpg) | ![Choosing a map](Docs/drive.jpg) |
| Garage | Choosing where to drive |

## Maps

| | | | |
|:---:|:---:|:---:|:---:|
| ![](Docs/map-kurokami.jpg) | ![](Docs/map-shinmachi.jpg) | ![](Docs/map-kamome.jpg) | ![](Docs/map-bayline.jpg) |
| **Kurokami Pass**<br>Wide mountain road with big hairpins | **Shinmachi Ward**<br>Tight downtown corners | **Kamome Docks**<br>Open harbour lot, best for learning | **Bayline Expressway**<br>Eight lanes of live traffic |
| ![](Docs/map-hoshino.jpg) | ![](Docs/map-shirayuki.jpg) | ![](Docs/map-tsubame.jpg) | ![](Docs/map-biedronka.jpg) |
| **Hoshino Circuit**<br>A real race track | **Shirayuki Snowfield**<br>Packed snow round a frozen lake | **Tsubame Airfield**<br>Room for top speed and huge drifts | **Biedronka**<br>Supermarket car park and patched Polish streets |

## Cars

| Car | Drive | Character |
|---|:---:|---|
| Tofu 86 | RWD | Featherweight coupe. Momentum is everything |
| Sylph S | RWD | The drift classroom: neutral and forgiving |
| Rotor 7 | RWD | Low, sharp, screaming rotary |
| Raijin R | AWD | All-wheel-drive thunder |
| Oni Tourer | RWD | Four doors, straight six, big lazy angle |
| Mame Type-F | FWD | Front-drive hatch. Lift, flick, handbrake |
| Tengu Evo | AWD | Rally-bred turbo sedan |
| Kei-Tora GT | RWD | A farm truck with a superbike engine |
| **Kaiju 2000** | RWD | Big single turbo, 2000 hp, set up to go sideways |
| **Kaiser M4 Comp** | AWD | Twin turbo. Grips, launches, never lets go |

## Controls

| | Keyboard | Gamepad |
|---|---|---|
| Drive | <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> or arrows | RT, LT, left stick |
| Handbrake (starts a drift) | <kbd>Space</kbd> | A or RB |
| Clutch kick | <kbd>Shift</kbd> | LB |
| Gear up, down | <kbd>E</kbd> <kbd>Q</kbd> | B, X |
| Look around | Mouse | Right stick |
| First person | <kbd>V</kbd> | |
| Next camera | <kbd>C</kbd> | Y |
| Look back | <kbd>B</kbd> | Right stick click |
| Back to the road | <kbd>R</kbd> | D-pad up |
| Chat (online) | <kbd>T</kbd> | |
| Menu | <kbd>Esc</kbd> | Start |

Set up a steering wheel under **Settings → Steering wheel**. With the shifter and clutch both in use, a gear only goes in when the clutch is down.

## Hosting a server

One program holds all the lobbies and also serves the browser version. Players of both kinds meet in the same lobbies.

```sh
./DriftrServer-linux            # lobbies for everybody
./DriftrServer-linux -help      # all options
```

Open port **7777 for UDP** (Windows game) and **7777 for TCP** (browser). Then:

- in the browser, open `http://your-server:7777`
- in the Windows game, choose **Online → Direct play** and write the address under **Lobbies are at**

`-port` changes both ports, `-web 0` turns the browser version off, `-lobbies` limits how many lobbies may be open. `-single` runs one fixed game instead, for example:

```sh
./DriftrServer-linux -single -map docks -mood midnight -max 8 -code secret
```

## Building

The scripts expect Windows and Unreal Engine 5.8 in `C:\Program Files\Epic Games\UE_5.8`.

**Windows game**

```bat
Scripts\BuildEditor.bat
Play.bat
```

**Browser version**, from Git Bash. It needs Python and ffmpeg, and Zig as the compiler:

```sh
pip install --target Web/.tools ziglang==0.17.1
bash Scripts/BuildWeb.sh
```

**Server** with the browser version inside. It needs Go 1.24 or newer. Without `-tags web` it builds without the browser version:

```sh
cd Server && go build -tags web -o DriftrServer.exe .
```

**Everything at once.** Build the browser version first, then `Scripts\Package.bat` puts the packed game and both servers (Windows and Linux) into `Build\Windows`.

**Tests**

```bat
Tests\run_sim_tests.bat
Tests\run_turn_tests.bat
Tests\run_wheel_tests.bat
Tests\run_net_tests.bat
```

## How it is put together

| Folder | |
|---|---|
| `Source/Driftr/Sim` | Vehicle, tyres, courses and traffic, with no engine code |
| `Source/Driftr/Car`, `World`, `UI`, `Game` | Cars, maps and interface, all built from code at run time |
| `Source/Driftr/Net` | Protocol and client |
| `Server` | The Go server: lobbies, traffic, WebSocket and web page |
| `Web` | The same C++ compiled to WebAssembly on a thin stand-in for Unreal, with its own WebGL 2 renderer |
| `Scripts` | Building, and the generators for textures, materials and music |
| `Tests` | Simulation, steering, wheel and network tests |

## Credits

Fonts: Roboto and Droid Sans Fallback by Google, under the Apache License 2.0. Unreal Engine is a trademark of Epic Games.

This is a fan project. The Biedronka name and logo belong to their owner, and the project is not connected with them or with any car maker.
