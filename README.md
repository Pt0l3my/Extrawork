# Immersive Nudity for SkyrimNet

Lets SkyrimNet's NPCs know about the baths, washes and private moments of Immersive Nudity, and lets them decide on one themselves. The mod's own settings are on SkyrimNet's settings page too.

## You need

- [SkyrimNet](https://github.com/FatelessAI/SkyrimNet-GamePlugin) 1.5 (0.30 or later may work, without NPCs' own decisions)
- [Immersive Nudity](https://www.nexusmods.com/skyrimspecialedition/mods/205407) and everything it needs, PapyrusUtil among it
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444)

## Install

Install the zip with Mod Organizer 2 or Vortex, like any mod. It has no plugin file (.esp) and needs no place in the load order. Start the game, then open SkyrimNet's page and look for **ImmersiveNudity** under Settings > Plugins.

## What NPCs are told

- Someone starts to bathe or wash, finishes, or breaks off.
- Someone uses the privy, the commode or a chamber pot, or slips out of sight.
- Someone walks in on them, and who it was. The NPC says something about it, at most once every 45 seconds.
- Your own visits to one of the mod's privy seats or commodes.
- While it lasts, a line in the prompts, so an NPC who talks from the tub knows where they are.

## What NPCs can decide

During a conversation an NPC may choose to **take a bath**, **wash up** or **visit the privy**, for example because you suggested it and they agreed. Immersive Nudity still checks whether there is a place and whether it is free. If it can't be done, only that NPC is told why.

## Settings

| Setting | Default | What it does |
|---|---|---|
| Private details | Blurred | *Blurred* keeps to polite words, *Plain* says it openly, *Left out* tells nothing of the privy |
| Baths, Washing, Private moments, Your own visits | on | Each kind on its own |
| Who gets to know | Whoever can see it | Or only the one concerned |
| Answer when walked in on | on | |
| NPCs may decide themselves | on | The three actions above |

## Immersive Nudity's own settings

Immersive Nudity has no ini. It keeps its settings in your save, and only its MCM shows them. All 13 of them are on this page as well:

- **Routines:** the mod on or off, bathing and washing, visits to the privy and their volume, protection meanwhile, where it may happen, how often it looks for NPCs, followers' faces.
- **Furniture in the world:** bath tubs, wash stands, privies, chamber pots.
- **Troubleshooting:** detailed logs.

What you change here is set in the mod within a few seconds of play, and in every save you load. The rest stays as it is in your save. You can still use the MCM, and what you set there stays until you change that setting here again. SkyrimNet's page can't show what the MCM says.

The MCM's buttons (send someone to bathe, remove a piece of furniture, reset the waiting times) stay in the MCM.

## Good to know

- Events come about a second after they happen, because the bridge looks once a second.
- If NPCs seem to know nothing, turn on *Write events to the log* and read `ImmersiveNuditySkyrimNet.log` in `Documents/My Games/Skyrim Special Edition/SKSE`.

## How it listens

Immersive Nudity keeps each NPC's routine in PapyrusUtil's StorageUtil. The bridge reads those keys once a second, and its actions call the mod's own command functions, so all of the mod's checks still apply.

It changes no file, record or script of Immersive Nudity. Its settings are changed as the MCM changes them, through the mod's own functions and keys.

## Rules it keeps

- **Children are never part of it.** Anyone the game flags as a child, or of a child race, is refused as the subject, as the other person and for every action; they are left out of the audience of anything intimate. Whoever can't be read is refused too.
- **Blurred by default.** A visit to the privy is told in discreet words. The settings page has Plain and Left out as well.
- **Only facts.** An event says what happened and who could see it, never what an NPC should feel or say.
- **Short.** The prompt has one line, only while something is going on.

## Build and check

On Linux, the core and its tests, and a check of the manifest, settings page, actions and prompt:

```
cmake -S . -B build && cmake --build build && ctest --test-dir build
python3 tools/check_content.py
```

GitHub Actions builds the DLL on every push and keeps the installable zip in a draft release. SkyrimNet's API passes `std::string` and `std::function` between DLLs, so the build stays on MSVC v143 with the static release runtime, as its header asks.
