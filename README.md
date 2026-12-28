# Touching You for SkyrimNet

Lets SkyrimNet's NPCs know what happens in Touching You: that you touched them, how they took it, and who saw it.

## You need

- [SkyrimNet](https://github.com/FatelessAI/SkyrimNet-GamePlugin) 1.5 (0.30 or later may work, with no promise)
- [Touching You](https://www.nexusmods.com/skyrimspecialedition/mods/205109) 0.4.0 and everything it needs

## Install

Install the zip with Mod Organizer 2 or Vortex, like any mod. It has no plugin file (.esp) and needs no place in the load order. Start the game, then open SkyrimNet's page and look for **TouchingYou** under Settings > Plugins.

## What NPCs are told

- A touch or a kiss, and whether the NPC welcomed it, allowed it, warned you or pushed your hand away. Touches a few seconds apart are told as one.
- A hand taken, let go or pulled free.
- An NPC who has had enough and steps back.
- A thrown object that hits someone.
- Clothes taken off or put back at the touch screen.
- While it lasts, a line in the prompts of the two of you, so an NPC who talks knows what is going on.

After a strong moment (a warning, a refusal, a kiss, a hand pulled free, a hit) the NPC answers out loud, at most once every 45 seconds.

## Settings

| Setting | Default | What it does |
|---|---|---|
| Intimate details | Blurred | *Blurred* says a touch was intimate and no more, *Plain* names it, *Left out* tells nothing intimate |
| Touches, Holding hands, Thrown objects, Clothes | on | Each kind on its own |
| Touches told together | 4 seconds | Longer means fewer events |
| Who gets to know | Whoever can see it | Or only the two of you |
| Answer out loud | Strong moments | Or never, or every touch |

## Good to know

- NPCs can't start or stop a touch themselves: Touching You has no way for another mod to ask for that.
- The bridge reads `hcInteraction.log`. Don't write-protect it.
- If NPCs seem to know nothing, turn on *Write events to the log* and read `TouchingYouSkyrimNet.log` in `Documents/My Games/Skyrim Special Edition/SKSE`.

## How it listens

Touching You has no API and sends no events, but writes a line to `hcInteraction.log` for everything it does. The bridge reads the lines as they are added. At the start it looks in the mod's DLL for the wording of the lines it reads, and warns in its own log when a version words them otherwise.

It changes no file, record or script of Touching You.

## Rules it keeps

- **Children are never part of it.** Anyone the game flags as a child, or of a child race, is refused as the subject, as the other person and for every action; they are left out of the audience of anything intimate. Whoever can't be read is refused too.
- **Blurred by default.** An intimate touch is told in discreet words. The settings page has Plain and Left out as well.
- **Only facts.** An event says what happened and who could see it, never what an NPC should feel or say.
- **Short.** Touches close together are one event, and the prompt has one line, only while something is going on.

## Build and check

On Linux, the core and its tests, and a check of the manifest, settings page and prompt:

```
cmake -S . -B build && cmake --build build && ctest --test-dir build
python3 tools/check_content.py
```

GitHub Actions builds the DLL on every push and keeps the installable zip in a draft release. SkyrimNet's API passes `std::string` and `std::function` between DLLs, so the build stays on MSVC v143 with the static release runtime, as its header asks.
