# Fowl Planning Permission

*The council wants to fence off the lagoon. The geese object.*

A third-person goose-defence strategy game made in **Unreal Engine 5.8** with gameplay written entirely in C++.

![Honking workers off a boardwalk](media/shot1.jpg)

## About

The council is building a lagoon on the park's three nesting islands, and its workers are already walking out to fence them in. You're the goose. Honk them off the boardwalks and they drop bread; spend the bread on reed screens that block a path, consultation signs that make them queue, and sprinklers that soak whole crowds (and the signs). The meeting's agenda keeps changing the rules: gates shut, influencers turn up, and a swan arrives that removes unauthorised structures.

**Goal:** Keep at least one nest unfenced until the planning meeting ends (2 minutes).

![Gameplay](media/gameplay.gif)

**[Watch the full gameplay video (MP4, with sound)](media/gameplay.mp4)**

## Controls

| Key | Action |
|---|---|
| W A S D | Waddle and swim |
| Space | Honk (scare them off, drop bread) |
| Left click | Place the chosen defence |
| Right click | Tear up a sign (half the bread back) |
| 1 2 3 / mouse wheel | Choose reed screen, sign or sprinkler |
| R | Restart |
| Esc | Menu |

## Highlights

- Honk-driven economy: scared visitors drop the bread you build with
- Three defences that work on lanes: screens block, signs queue, sprinklers soak
- A meeting agenda that shuts gates, opens new routes and sends in a swan
- Three islands, each with a fence that rises post by post

## Screenshots

| | |
|---|---|
| ![The start screen](media/shot2.jpg)<br>The start screen | ![A sprinkler soaks the crowd](media/shot3.jpg)<br>A sprinkler soaks the crowd |
| ![Signs make them queue](media/shot4.jpg)<br>Signs make them queue | ![One nest left to hold](media/shot5.jpg)<br>One nest left to hold |
| ![Application refused](media/shot6.jpg)<br>Application refused |  |

## Play it

1. Install **Unreal Engine 5.8** (Epic Games Launcher) and **Visual Studio 2022** with the *Game development with C++* workload.
2. Download `FowlPlanningPerm-UE5.8-project.zip` from the [Releases](../../releases) page and unzip it.
3. Double-click `FowlPlanningPerm.uproject` and say **Yes** when it asks to build the modules.
4. Press **Play** in the editor, or right-click the `.uproject` and choose *Launch game*.

This repository holds the source and config. The levels, art and audio (`Content/`) are only in the release zip, because they are too large for git.

## Project layout

| Folder | What's in it |
|---|---|
| `Source/FowlPlanningPerm/` | all gameplay code (C++) |
| `Config/` | engine, input and game settings, including tuning values |
| `media/` | screenshots for this page |

## Credits and licence

Third-party assets (all free to use and redistribute) are listed with their authors and licences in [CREDITS.md](CREDITS.md). The licence and notice files that came with them are in [licenses/](licenses/) and in the release zip.
The code and original content are **all rights reserved**: see [LICENSE](LICENSE).
