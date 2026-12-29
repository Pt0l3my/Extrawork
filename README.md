# Touching You for SkyrimNet

Lets SkyrimNet's NPCs know what happens in Touching You: that you touched them, how they took it, and who saw it. They can pull away if they want to, and every setting of Touching You's ini is on SkyrimNet's settings page.

## You need

- [SkyrimNet](https://github.com/FatelessAI/SkyrimNet-GamePlugin) 1.5 (0.30 or later may work, with no promise)
- [Touching You](https://www.nexusmods.com/skyrimspecialedition/mods/205109) 0.4.0 and everything it needs
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)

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

## What NPCs can do

| Action | What happens |
|---|---|
| Pull away | The NPC you are touching, or whose hand you hold, ends it. The touch screen closes, or the hand is let go. |

It is offered only to that NPC, and only while it lasts. Turn it off with *NPCs may pull away*. NPCs can't start a touch: Touching You only has touches that you begin.

## Settings

| Setting | Default | What it does |
|---|---|---|
| Intimate details | Blurred | *Blurred* says a touch was intimate and no more, *Plain* names it, *Left out* tells nothing intimate |
| Touches, Holding hands, Thrown objects, Clothes | on | Each kind on its own |
| Touches told together | 4 seconds | Longer means fewer events |
| Who gets to know | Whoever can see it | Or only the two of you |
| Answer out loud | Strong moments | Or never, or every touch |
| NPCs may pull away | on | See above |

## Touching You's own settings

Below these, the page has all 177 settings of `hcInteraction.ini` that Touching You 0.4.0 reads: keys, distances, how patient NPCs are, holding hands, the touch screen, sounds, throwing and so on. Four more keys in that file do nothing in this version and are left out (`iArmStage`, `fLeanSpeed` under `[HeadPat]`, `fGroinHandPitch` and `fGroinHandDepth`).

- **What you change is written into the ini, and nothing else.** Your own values, the comments and what you set in the game stay. SkyrimNet's page can't read the ini, so it shows Touching You's defaults until you change something. The bridge's log lists the values of yours that differ.
- **When it counts:** the next time the touch screen opens. A new touch key counts at once if you have SkyUI, otherwise after a restart. Throwing and carrying need a restart, as their headings say.
- **What goes into Touching You's file** can also be *The whole page*, which makes the ini say what the page says at every start, or *Nothing*.
- **After an update of Touching You**, your changes on the page are written into the new ini.
- **A copy** of your ini from before the first change is kept as `hcInteraction before SkyrimNet.ini` in `Documents/My Games/Skyrim Special Edition/SKSE`.

Touching You also has a small MCM of its own for its keys, sounds, captions and hands, which needs SkyUI and `TouchingYouMCM.esp`. Both ways work side by side.

## If the touch key does nothing

- Stand close to an NPC and put the crosshair on them, then **tap** the key (under 0.4 seconds) to open the touch screen, or **hold** it for a full second to take their hand. Anything between the two does nothing.
- The key is K unless you have changed it.
- Read `TouchingYouSkyrimNet.log`. It says which key counts, when a new one is in force, and why Touching You ignored a press: nobody under the crosshair, or the NPC is asleep, in combat, in a scene or too far away. If it has no line for your press, the press never reached Touching You: another mod may use the key.

## Good to know

- The bridge reads `hcInteraction.log`. Don't write-protect it.
- If NPCs seem to know nothing, read `TouchingYouSkyrimNet.log` in `Documents/My Games/Skyrim Special Edition/SKSE`. It says when the bridge has read the first touch, when the first one has reached SkyrimNet, and when SkyrimNet didn't store one, which happens while its events are switched off. *Write events to the log* adds the text of each.

## How it listens

Touching You has no API and sends no events, but writes a line to `hcInteraction.log` for everything it does. The bridge reads the lines as they are added. At the start it looks in the mod's DLL for the wording of the lines it reads, and warns in its own log when a version words them otherwise.

To pull away, an NPC presses Touching You's own touch key through SKSE, as you would to let go. The bridge changes no record, script or code of Touching You, and of its files only the ini, as described above.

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
