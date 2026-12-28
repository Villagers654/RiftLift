# RiftLift compatibility wiki

Compatibility results are listed separately for Windows and Linux. Results can vary with runtime, Wine, driver, GPU, and game updates.

## Tested games

✅ = renders a menu or scene without major rendering errors; ❌ = does not work; ⚠️ = known problems; Untested = not tested. A check does not require a full gameplay pass.

| Game | Build tested | Windows | Linux | Oculus exclusive? | Setup notes |
| --- | --- | --- | --- | --- | --- |
| [Aircar](https://store.steampowered.com/app/1073390/Aircar/) | Steam Oculus mode | Untested | ✅ | No | — |
| ARKTIKA.1 | Meta Rift Store; Linux: SteamVR 2.18.4, Steam Frame | Untested | ⚠️ | Yes | Starts, but frame delivery and reprojection are badly broken, too uncomfortable to play ([#28](https://github.com/Villagers654/RiftLift/issues/28)). |
| [Asgard's Wrath](https://www.meta.com/experiences/pcvr/asgards-wrath/1180401875303371/) | Meta Rift Store; Windows: 1.6.0 | ✅ | Untested | Yes | — |
| Brass Tactics | Meta Rift Store; Linux: SteamVR 2.18.4, Steam Frame | Untested | ⚠️ | Yes | Plays well; crashed a few times when continuing to the next level ([#29](https://github.com/Villagers654/RiftLift/issues/29)). |
| Echo VR | Windows: original 34.4.636386.0; Linux: community PCVR installation | ✅ | ✅ | Yes, originally | Online play requires the community installer and patch; follow the [Echo VR setup guide](https://gist.github.com/Villagers654/d5bf4d11f56fc60d1eab91e7bf3f41c5). |
| Edge of Nowhere | Meta Rift Store; Linux: SteamVR 2.18.4, Steam Frame | Untested | ❌ | Yes | Crashes at launch (exit code 5) and opens the game's own crash reporter ([#27](https://github.com/Villagers654/RiftLift/issues/27)). |
| [Epic Roller Coasters](https://www.meta.com/experiences/pcvr/epic-roller-coasters/1477883658957255/) | Meta Rift Store; Windows: 8.11.2 | ✅ | Untested | No | — |
| [Five Nights at Freddy's: Help Wanted](https://store.steampowered.com/app/732690/FIVE_NIGHTS_AT_FREDDYS_HELP_WANTED/) | Steam Oculus mode | Untested | ✅ | No | — |
| [Keep Talking and Nobody Explodes](https://store.steampowered.com/app/341800/Keep_Talking_and_Nobody_Explodes/) | Steam Oculus mode | Untested | ✅ | No | — |
| [Lone Echo](https://www.youtube.com/watch?v=2pmV2mwAV9k) | Meta Rift Store; Windows: 3.17.4 | ✅ | ✅ | Yes | — |
| [Lone Echo 2](https://www.meta.com/experiences/pcvr/lone-echo-ii/1711938725528735/) | Meta Rift Store | Untested | ✅ | Yes | With WiVRn, the left controller's menu button doesn't open the game menu; press the right menu button and close Meta's menu, or use SteamVR ([#25](https://github.com/Villagers654/RiftLift/issues/25)). |
| [Oculus First Contact](https://www.meta.com/experiences/pcvr/oculus-first-contact/1217155751659625/) | Meta Rift Store; Windows: 1.1.9 | ✅ | ✅ | Yes | — |
| [Phantom: Covert Ops](https://www.meta.com/experiences/pcvr/phantom-covert-ops/1766848360109262/) | Meta Rift Store; Windows: 1.0.498003 | ✅ | Untested | No | — |
| [StereoPaint](https://store.steampowered.com/app/1920760/StereoPaint/) | Steam | Untested | ✅ | Yes | — |
| [Stormland](https://www.meta.com/experiences/pcvr/stormland/1360938750683878/) | Meta Rift Store; Windows: Stormland_008 | ✅ | ✅ | Yes | — |
| [SUPERHOT VR](https://store.steampowered.com/app/617830/SUPERHOT_VR/) | Steam Oculus mode | Untested | ✅ | No | — |
| [The Thrill of the Fight](https://store.steampowered.com/app/494150/The_Thrill_of_the_Fight__VR_Boxing/) | Meta Rift Store | Untested | ✅ | No | — |
| [Vader Immortal: Episode I](https://www.playstation.com/en-us/games/vader-immortal-a-star-wars-vr-series/) | Meta Rift Store; Windows: 1.1.0 | ✅ | ✅ | Yes | — |

## What “Oculus exclusive” means here

**Yes** means the title's PC VR release was available only for Oculus/Meta Rift, though it may also have versions on non-PC consoles. **No** means it also received an official PC VR release for another headset platform. This is separate from whether the particular build tested by RiftLift uses the Oculus SDK.

## Steam Oculus-mode games

For Steam titles, RiftLift adds a separate Oculus-compatible shortcut. It does not replace or alter the game's normal Steam/SteamVR launch behavior.

## Reporting another game

Set **Settings → Log detail** to **Debug** (and, on Linux, turn on **Debug
logging**), launch the game once, then click
**Upload debug report**. It uploads the launch's logs and setup details (without
your name, folders or account details) and gives you a link to put in a
[compatibility report](https://github.com/Villagers654/RiftLift/issues).

Last updated: November 2, 2026.
