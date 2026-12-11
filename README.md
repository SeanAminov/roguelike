# Roguelike

A turn-based dungeon crawler that runs in the terminal, written in C with ncurses. You play as the `@`, fight your way down five random floors, and take the treasure from the dragon at the bottom.

I made this as my final project for CS49c (Programming in C). It's based on Rogue, the 1980 game the whole roguelike genre is named after.

![Fighting a goblin on floor 3](screenshots/explore.png)

## Features

- A new dungeon every game. Each floor has 2 to 6 random rooms joined by hallways.
- Fog of war. The map stays dark until you get close enough to see it.
- Rats, goblins, orcs, and a dragon. Monsters chase you when you get close and wander around when you don't.
- Potions, swords, armor, and gold to pick up.
- XP and levels. Every level gives you more max HP and more damage.
- Locked stairs, so you have to clear a floor before you can go down.
- Seeds, so you can play the same dungeon again.

## Building and running

You need a C compiler, make, and ncurses.

- **Mac:** ncurses comes with the Xcode command line tools. If you don't have them yet, running `make` will offer to install them.
- **Ubuntu or Debian:** `sudo apt install build-essential libncurses-dev`

Then, from the project folder:

```
make             # builds the game
make demo        # builds it if needed and starts a game in a new random dungeon
./rogue          # starts a game
./rogue -s 42    # plays the dungeon for seed 42
make clean       # deletes the built game
```

**Windows:** I build it with the ncurses from [MSYS2](https://www.msys2.org/). Install MSYS2 in its default folder, `C:\msys64`, then open the MSYS2 UCRT64 terminal and run:

```
pacman -S mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-ncurses
```

After that, build and run it from PowerShell in the project folder:

```
C:\msys64\ucrt64\bin\mingw32-make.exe rogue.exe
.\rogue.exe
```

If you already have `mingw32-make` on your PATH, `mingw32-make rogue.exe` works too.

The game needs a terminal that's at least 80 columns wide and 24 rows tall.

## How to play

Kill every monster on a floor to unlock the stairs (`>`), then stand on them and press `e` to go down. Floor 5 has no stairs. Instead, the dragon guards its treasure (`*`). Kill the dragon, then pick up the treasure to win. If your HP hits 0, you lose.

| Key | What it does |
| --- | --- |
| `w` `a` `s` `d` or the arrow keys | Move. Moving into a monster attacks it. |
| `e` | Pick up the item you're standing on, or go down the stairs |
| `p` | Drink a potion |
| `i` | Show your inventory |
| `q` | Quit |

### What's on the map

| Symbol | What it is | Symbol | What it is |
| --- | --- | --- | --- |
| `@` | You | `!` | Potion |
| `#` | Wall | `)` | Sword |
| `.` | Floor | `[` | Armor |
| `>` | Stairs down | `$` | Gold |
| `r` `g` `o` `D` | Rat, goblin, orc, dragon | `*` | The dragon's treasure |

### Rules

- It's turn based. Every time you move, attack, pick something up, or drink a potion, the monsters take a turn.
- You start at level 1 with 40 HP. Everything within 6 steps of you gets revealed, and anything you've explored stays on the map.
- A monster next to you attacks. One within 6 steps chases you, and the rest wander around. The dragon never wanders. It waits until you get close.
- Your hits do 2 to 5 damage. Killing monsters gives XP, and each level takes your level times 10 XP. Every level gives you 5 more max HP and 1 more damage.
- Every floor has a potion and 5 to 20 gold, and half the time a sword or a piece of armor. Potions heal 8 HP. A sword adds 1 to your damage, and armor takes 1 off every hit on you, but a hit always does at least 1.
- Gold doesn't buy anything. It's your score.

| Monster | HP | Damage | XP | Floors |
| --- | --- | --- | --- | --- |
| Rat (`r`) | 4 | 1 to 2 | 2 | 1 and 2 |
| Goblin (`g`) | 8 | 1 to 3 | 4 | 1 to 4 |
| Orc (`o`) | 10 | 1 to 4 | 6 | 3 to 5 |
| Dragon (`D`) | 40 | 2 to 6 | 0 | 5 |

### Seeds

Every game gets its random seed from the clock, so no two games are the same. To play a dungeon again, pass a seed with `-s`. The first floor is always the same for a seed, and the whole game is the same if you make the same moves. Each operating system has its own random number generator, though, so seed 42 on Windows won't match seed 42 on a Mac.

## Screenshots

A fresh floor. You can only see 6 steps around you, so the rest is still dark.

![The start of a floor](screenshots/start.png)

The dragon's floor, with the dragon right below the `@` and its treasure a few steps away.

![Fighting the dragon](screenshots/dragon.png)

The inventory screen.

![The inventory screen](screenshots/inventory.png)

## How the code is organized

Everything is in [`rogue.c`](rogue.c), in this order:

1. Constants and structs for the player, monsters, items, and rooms
2. Building a floor: random rooms, L-shaped hallways between them, and the fog of war
3. Spawning monsters and items, each kept in its own linked list
4. Monster turns: attack if next to you, chase if close, wander otherwise
5. What the player can do: move, attack, pick up, drink, and level up
6. Drawing the screen with ncurses
7. `main`, with the `-s` option and the game loop

Some of the C it uses: structs and typedef, linked lists made with malloc and freed with free, 2D arrays for the map and the explored spots, an enum for the item types, switch statements, getopt for the `-s` option, and ncurses for drawing the screen and reading keys.
