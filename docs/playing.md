# Playing

- [Controls](#controls)
- [Game modes](#game-modes)

## Controls

| Action            | Player 1        | Player 2           |
|-------------------|-----------------|--------------------|
| Movement          | `W` `A` `S` `D` | Arrow keys         |
| Punches (x, y, z) | `U` `I` `O`     | Keypad `4` `5` `6` |
| Kicks (a, b, c)   | `J` `K` `L`     | Keypad `1` `2` `3` |
| Start             | `Enter`         | Keypad `Enter`     |

Tap forward twice to run (hold forward to keep running, up to jump further) and back twice to hop back.

Gamepads work too: the first one connected plays as player 1, the second as player 2, alongside the keyboard. They can be plugged in while the game runs. Their buttons are fixed; the Options screen only changes keyboard keys.

| Action            | Gamepad                          |
|-------------------|----------------------------------|
| Movement          | D-pad or left stick              |
| Punches (x, y, z) | `X`, `Y`, left shoulder          |
| Kicks (a, b, c)   | `A`, `B`, right shoulder         |
| Start             | `Start`                          |

The names are those of an Xbox controller; other gamepads use the button in the same place.

| Key   | Function                              |
|-------|---------------------------------------|
| `Esc` | Go back; quit from the title screen   |
| `F`   | Debug panel: collision boxes, FPS and fighter data |
| `F1`  | Collision boxes and state numbers     |
| `F2`  | Restart the match                     |
| `F3`  | Pause                                 |
| `F4`  | Advance one frame while paused        |
| `F11` | Fullscreen                            |

---

## Game modes

| Mode     | Description                                |
|----------|--------------------------------------------|
| Arcade   | Fights against the CPU, one per character, with the character's intro before and ending after (A or Esc skips them) |
| VS Mode  | Two players                                |
| Team Arcade | Arcade with a team, against CPU teams of the same kind |
| Team VS  | Two players, each with a team                |
| Team Co-op | Both players in one Simul team against CPU teams |
| Survival | One round against each character in a random order, life carries over; one loss ends the run |
| Training | No timer and no K.O., life refills         |
| Watch    | CPU against CPU                            |
| Options  | Time, rounds, difficulty, master and music volume and keyboard keys; its Experimental page has the HD mod (HD art at full resolution, 16:9 stages on a wide screen), [Lua states](lua.md) (off by default) and the roster size (select screen columns and rows), saved to `openmugen.cfg` |

## Music

Music plays from MP3, Ogg Vorbis and WAV files, as a MUGEN game names them:

- **Menus:** `title.bgm`, `select.bgm` and `vs.bgm` in the `[Music]` section of `system.def`, each with `.loop` (1 by default), `.loopstart` and `.loopend`. The title music goes on in the options.
- **Stages:** `bgmusic` in the stage's `[Music]` section, with `bgvolume` (-255 to 255, 0 being the file's own level), `bgmloopstart` and `bgmloopend`. It loops.
- **Storyboards:** `bgm` and `bgm.loop` (0 by default) in a scene; scenes without `bgm` keep the music playing.

Files are looked for next to the DEF file, then in the folders above it, so `sound/song.mp3` is found in the MUGEN folder. Loop points count the file's own samples. MIDI, MOD and CD audio are not played.

In the team modes each side first picks a team in the select screen with up and down, then its members:

- **Single**: one character, as in Arcade.
- **Simul**: two characters fighting together; the second is played by the CPU, or by player 2 in Team Co-op. A team loses the round when both are down.
- **Turns**: two to four characters (left and right), one at a time, one round each. The winner keeps its life for the next one; a team is out when its last member falls.
