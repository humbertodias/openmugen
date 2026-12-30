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

Gamepads are supported soon.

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
| Options  | Time, rounds, difficulty, volume and keyboard keys, saved to `openmugen.cfg` |

In the team modes each side first picks a team in the select screen with up and down, then its members:

- **Single**: one character, as in Arcade.
- **Simul**: two characters fighting together; the second is played by the CPU, or by player 2 in Team Co-op. A team loses the round when both are down.
- **Turns**: two to four characters (left and right), one at a time, one round each. The winner keeps its life for the next one; a team is out when its last member falls.
