// My CS49c final project: a roguelike that runs in the terminal with ncurses.
// You're the @. Every floor is a random dungeon of rooms and hallways. Kill every
// monster on a floor to unlock the stairs down. On floor 5, kill the dragon and take
// its treasure to win. If your HP hits 0, you lose.
//
// The file goes in this order: the constants and structs, building a floor and the
// fog of war, the monsters, the items, how monsters move and attack, what the player
// can do, drawing the screen, and last, main with the game loop.
//
// Build it with make, and make demo runs it with a new random dungeon.

#include <ncurses.h>    // drawing the screen and reading keys
#include <stdbool.h>    // bool, true, and false
#include <stdlib.h>     // rand, srand, malloc, free, and atoi
#include <time.h>       // time, for a different seed every game
#include <unistd.h>     // getopt, for the -s option

#define MAP_HEIGHT 18           // the map is 18 rows tall
#define MAP_WIDTH 60            // and 60 columns wide
#define MAX_ROOMS 6             // the most rooms one floor can have
#define NUM_FLOORS 5            // floor 5 is the bottom, where the dragon is
#define NUM_KINDS 4             // how many rows the kinds table has
#define ORC 2                   // where the orc is in the kinds table
#define DRAGON 3                // where the dragon is in the kinds table
#define MONSTERS_PER_FLOOR 4    // on floor 5, one of the 4 is the dragon
#define SIGHT 6                 // a monster this many steps away or closer chases you
#define VIEW_RADIUS 6           // spots this many steps from you or closer get explored
#define START_HP 40             // your HP at the start
#define POTION_HEAL 8           // the HP one potion gives back
#define LEVEL_HP 5              // the max HP you gain every level
#define XP_PER_LEVEL 10         // leveling up takes your level times this much XP

// A rectangle of floor on the map. row and col are its top left corner.
typedef struct _room {
    int row;
    int col;
    int height;     // how many rows tall
    int width;      // how many columns wide
} Room;

// Everything about the player. There's only one, and main makes it.
typedef struct _player {
    int row;            // where the @ is on the map
    int col;
    int hp;             // the game ends when this hits 0
    int max_hp;         // potions can't heal past this
    int level;          // starts at 1
    int xp;             // XP toward the next level
    int attack;         // extra damage on every hit, from swords and levels
    int armor;          // every hit on you does this much less, but always at least 1
    int potions;        // how many potions you're carrying
    int gold;           // a score, shown in the status bar and at the end
    bool has_treasure;  // picking up the treasure sets this, and that wins the game
} Player;

// What every monster of one kind has in common.
typedef struct _kind {
    char symbol;        // the letter drawn on the map
    char* name;         // used in messages, like "You hit the rat for 3."
    int hp;             // the HP each one starts with
    int min_damage;     // a hit on you does min_damage to max_damage, before armor
    int max_damage;
    int xp;             // the XP you get for killing one
    bool guards;        // true means it never wanders, it waits until you get close
} MonsterKind;

// One monster on the current floor. Each floor keeps its monsters in a linked list.
typedef struct _monster {
    int row;
    int col;
    int hp;                     // dead at 0 or less, but it stays in the list until you leave the floor
    MonsterKind* kind;          // points to its row in the kinds table, for its stats
    struct _monster* next;      // the next monster in the list
} Monster;

// The kinds of items. Each one is also an index into item_symbols and item_names.
typedef enum {
    POTION,     // 0: heals POTION_HEAL HP when you drink it
    WEAPON,     // 1: a sword, your hits do 1 more damage
    ARMOR,      // 2: hits on you do 1 less damage
    GOLD,       // 3: adds to your gold
    TREASURE,   // 4: the dragon's treasure, picking it up wins
} ItemType;

// One item on the current floor. Items get their own linked list too.
typedef struct _item {
    int row;
    int col;
    ItemType type;
    int amount;             // how much gold, or 1 for everything else
    bool on_floor;          // false once it's picked up, so it stops being drawn
    struct _item* next;     // the next item in the list
} Item;

// What happened on the last turn, so the screen can describe it.
// main empties it with clear_report at the start of every turn.
typedef struct _report {
    Monster* target;    // the monster you attacked, or NULL
    int hit;            // how much damage you did to it
    int xp;             // the XP you got if it died
    int new_level;      // the level you just reached, or 0 if you didn't level up
    Item* item;         // the item you picked up, or NULL
    int healed;         // the HP a potion gave back
    char* note;         // any other message, like the stairs being locked
    int hurt;           // all the damage the monsters did to you this turn
} Report;

// Weakest to strongest. Deeper floors pick from further down this list, but only
// the bottom floor gets the dragon. A monster that guards stays put until it sees the player.
// Each row is: symbol, name, HP, min damage, max damage, XP for the kill, guards.
MonsterKind kinds[NUM_KINDS] = {
    {'r', "rat", 4, 1, 2, 2, false},        // shows up on floors 1 and 2
    {'g', "goblin", 8, 1, 3, 4, false},     // floors 1 to 4
    {'o', "orc", 10, 1, 4, 6, false},       // floors 3 to 5
    {'D', "dragon", 40, 2, 6, 0, true},     // only floor 5, and no XP since the game is about to end
};

// Indexed by ItemType, so item_symbols[POTION] is '!' and item_names[POTION] is "potion".
char item_symbols[] = {'!', ')', '[', '$', '*'};
char* item_names[] = {"potion", "sword", "piece of armor", "pile of gold", "treasure"};

// The current floor. '#' is wall, '.' is floor, and '>' is the stairs down.
// It's map[row][col], so row 0 is the top line of the screen.
// The floor is global because almost every function needs it.
char map[MAP_HEIGHT][MAP_WIDTH];

// The rooms on this floor. The player starts in rooms[0], and the last room gets
// the stairs, or the dragon and its treasure on floor 5.
Room rooms[MAX_ROOMS];
int num_rooms;      // how many rooms this floor really has, 2 to 6

// Spots the player has explored. Everything else on the floor is drawn blank.
bool seen[MAP_HEIGHT][MAP_WIDTH];

// Number of steps between two spots, counting only up, down, left, and right moves.
// SIGHT and VIEW_RADIUS are measured this way.
int steps_apart(int row1, int col1, int row2, int col2) {
    int d_row = row1 - row2;
    int d_col = col1 - col2;
    // I only want how far apart they are, so a negative difference gets flipped.
    if (d_row < 0) d_row = -d_row;
    if (d_col < 0) d_col = -d_col;
    return d_row + d_col;
}

// The middle spot of a room. Hallways run between room middles, the player starts
// in the middle of rooms[0], and the stairs or treasure go in the middle of the last room.
int center_row(Room* r) {
    return r->row + r->height / 2;
}

int center_col(Room* r) {
    return r->col + r->width / 2;
}

// True if two rooms overlap or touch. I want at least one wall between rooms.
// It's a rectangle overlap check that also counts rooms right next to each other.
bool too_close(Room* a, Room* b) {
    return a->row <= b->row + b->height && b->row <= a->row + a->height &&
           a->col <= b->col + b->width && b->col <= a->col + a->width;
}

// Turns every spot inside the room into floor.
void carve_room(Room* r) {
    for (int i=r->row; i<r->row + r->height; i++) {
        for (int j=r->col; j<r->col + r->width; j++) {
            map[i][j] = '.';
        }
    }
}

// Digs an L shaped hallway: across to col2 first, then up or down to row2.
void carve_hallway(int row1, int col1, int row2, int col2) {
    int col = col1;
    while (col != col2) {
        map[row1][col] = '.';
        if (col < col2) {
            col++;
        } else {
            col--;
        }
    }

    int row = row1;
    while (row != row2) {
        map[row][col2] = '.';
        if (row < row2) {
            row++;
        } else {
            row--;
        }
    }
    // The loops stop one spot early, so this digs the last one.
    map[row2][col2] = '.';
}

// Builds a random floor: solid wall, then rooms joined in order by hallways.
// Every floor except the bottom one gets stairs in its last room.
void generate_floor(int floor_num) {
    // If fewer than 2 rooms fit, I start the whole floor over.
    do {
        // Fill the map with wall and forget what was explored on the last floor.
        for (int i=0; i<MAP_HEIGHT; i++) {
            for (int j=0; j<MAP_WIDTH; j++) {
                map[i][j] = '#';
                seen[i][j] = false;
            }
        }

        num_rooms = 0;
        for (int tries=0; tries<100 && num_rooms<MAX_ROOMS; tries++) {
            // I try the next room in its slot and only keep it if it fits.
            Room* r = &rooms[num_rooms];
            r->height = rand() % 4 + 3;     // 3 to 6 rows
            r->width = rand() % 8 + 5;      // 5 to 12 columns
            // These keep the room inside the map, so the outside edge is always wall.
            r->row = rand() % (MAP_HEIGHT - r->height - 1) + 1;
            r->col = rand() % (MAP_WIDTH - r->width - 1) + 1;

            bool fits = true;
            for (int i=0; i<num_rooms; i++) {
                if (too_close(r, &rooms[i])) {
                    fits = false;
                }
            }
            if (fits) {
                num_rooms++;    // keeps it, and the next try uses the next slot
            }
        }
    } while (num_rooms < 2);

    // Each room gets a hallway from the room before it, so every room can be reached.
    for (int i=0; i<num_rooms; i++) {
        carve_room(&rooms[i]);
        if (i > 0) {
            carve_hallway(center_row(&rooms[i-1]), center_col(&rooms[i-1]),
                          center_row(&rooms[i]), center_col(&rooms[i]));
        }
    }

    if (floor_num < NUM_FLOORS) {
        Room* last = &rooms[num_rooms - 1];
        map[center_row(last)][center_col(last)] = '>';
    }
}

// True if this spot is close enough to the player to get explored. Walls don't
// block it, it's only a distance check.
bool in_view(Player* p, int row, int col) {
    return steps_apart(row, col, p->row, p->col) <= VIEW_RADIUS;
}

// Marks every spot near the player as explored.
void reveal_around(Player* p) {
    for (int i=0; i<MAP_HEIGHT; i++) {
        for (int j=0; j<MAP_WIDTH; j++) {
            if (in_view(p, i, j)) {
                seen[i][j] = true;
            }
        }
    }
}

// Returns the living monster at this spot, or NULL if there isn't one.
// Dead monsters are still in the list, so I skip anything at 0 HP or less.
Monster* monster_at(Monster* head, int row, int col) {
    Monster* m = head;
    while (m != NULL) {
        if (m->hp > 0 && m->row == row && m->col == col) {
            return m;
        }
        m = m->next;
    }
    return NULL;
}

// How many monsters on this floor are still alive. The stairs unlock at 0.
int count_alive(Monster* head) {
    int count = 0;
    Monster* m = head;
    while (m != NULL) {
        if (m->hp > 0) {
            count++;
        }
        m = m->next;
    }
    return count;
}

// Makes one monster of this kind at full HP. The caller adds it to the list.
Monster* new_monster(MonsterKind* kind, int row, int col) {
    Monster* m = (Monster*) malloc(sizeof(Monster));
    m->row = row;
    m->col = col;
    m->hp = kind->hp;
    m->kind = kind;
    m->next = NULL;
    return m;
}

// Frees the whole list. main calls this when you leave a floor and when the game ends.
void free_monsters(Monster* head) {
    while (head != NULL) {
        Monster* next = head->next;
        free(head);
        head = next;
    }
}

// Puts the dragon somewhere in the last room, but not on the spot its treasure goes.
Monster* add_dragon(Monster* head) {
    Room* r = &rooms[num_rooms - 1];
    int row;
    int col;
    do {
        row = r->row + rand() % r->height;
        col = r->col + rand() % r->width;
    } while ((row == center_row(r) && col == center_col(r)) || monster_at(head, row, col) != NULL);

    Monster* m = new_monster(&kinds[DRAGON], row, col);
    m->next = head;
    return m;
}

// Puts monsters in random rooms, but never in the first room, on the stairs, or on
// each other. Floors 1 and 2 get rats and goblins, 3 and 4 get goblins and orcs,
// and floor 5 gets orcs plus the dragon.
Monster* spawn_monsters(int floor_num) {
    Monster* head = NULL;
    int count = MONSTERS_PER_FLOOR;
    if (floor_num == NUM_FLOORS) {
        count--;    // saves a spot for the dragon
    }
    for (int i=0; i<count; i++) {
        // k is the monster's row in the kinds table. It's one of two kinds next to
        // each other, and that pair moves one row down every 2 floors.
        int k = rand() % 2 + (floor_num - 1) / 2;
        if (k > ORC) {
            k = ORC;    // only add_dragon makes the dragon
        }

        // Any room except rooms[0], so the player's room starts with no monsters.
        Room* r = &rooms[rand() % (num_rooms - 1) + 1];
        int row;
        int col;
        // I keep picking random spots in that room until one is free.
        do {
            row = r->row + rand() % r->height;
            col = r->col + rand() % r->width;
        } while (map[row][col] == '>' || monster_at(head, row, col) != NULL);

        // The new monster goes on the front of the list.
        Monster* m = new_monster(&kinds[k], row, col);
        m->next = head;
        head = m;
    }

    if (floor_num == NUM_FLOORS) {
        head = add_dragon(head);
    }
    return head;
}

// True while the dragon on this floor is still alive.
bool dragon_alive(Monster* head) {
    Monster* m = head;
    while (m != NULL) {
        if (m->hp > 0 && m->kind == &kinds[DRAGON]) {
            return true;
        }
        m = m->next;
    }
    return false;
}

// Returns the item lying at this spot, or NULL if there isn't one.
Item* item_at(Item* head, int row, int col) {
    Item* it = head;
    while (it != NULL) {
        if (it->on_floor && it->row == row && it->col == col) {
            return it;
        }
        it = it->next;
    }
    return NULL;
}

// Makes one item lying on the floor. The caller adds it to the list.
Item* new_item(ItemType type, int amount, int row, int col) {
    Item* it = (Item*) malloc(sizeof(Item));
    it->row = row;
    it->col = col;
    it->type = type;
    it->amount = amount;
    it->on_floor = true;
    it->next = NULL;
    return it;
}

// Frees the whole item list, the same way free_monsters does.
void free_items(Item* head) {
    while (head != NULL) {
        Item* next = head->next;
        free(head);
        head = next;
    }
}

// Puts a new item at a random spot in any room and adds it to the front of the list.
// It never lands on the stairs, the player, or another item.
Item* add_item(Item* head, ItemType type, int amount, Player* p) {
    Room* r = &rooms[rand() % num_rooms];
    int row;
    int col;
    do {
        row = r->row + rand() % r->height;
        col = r->col + rand() % r->width;
    } while (map[row][col] == '>' || (row == p->row && col == p->col) || item_at(head, row, col) != NULL);

    Item* it = new_item(type, amount, row, col);
    it->next = head;
    return it;
}

// Every floor gets a potion and some gold. Half the time it also gets a sword or armor.
// The bottom floor also has the treasure, in the middle of the dragon's room.
Item* spawn_items(Player* p, int floor_num) {
    Item* head = NULL;
    if (floor_num == NUM_FLOORS) {
        Room* last = &rooms[num_rooms - 1];
        head = new_item(TREASURE, 1, center_row(last), center_col(last));
    }
    head = add_item(head, POTION, 1, p);
    head = add_item(head, GOLD, rand() % 16 + 5, p);    // 5 to 20 gold
    if (rand() % 2 == 0) {
        // Then a coin flip picks which one.
        ItemType upgrade = (rand() % 2 == 0) ? WEAPON : ARMOR;
        head = add_item(head, upgrade, 1, p);
    }
    return head;
}

// Makes a new floor, puts the player in the middle of the first room,
// and returns the floor's monsters.
Monster* start_floor(int floor_num, Player* p) {
    generate_floor(floor_num);
    p->row = center_row(&rooms[0]);
    p->col = center_col(&rooms[0]);
    return spawn_monsters(floor_num);
}

// True if a monster could step here: not a wall, not the player, and not another monster.
bool open_spot(int row, int col, Player* p, Monster* head) {
    if (map[row][col] == '#') {
        return false;
    }
    if (row == p->row && col == p->col) {
        return false;
    }
    return monster_at(head, row, col) == NULL;
}

// Takes one step toward the player, trying up or down first and then left or right.
void chase(Monster* m, Player* p, Monster* head) {
    // step_row and step_col are 1, -1, or 0, which way the player is from the monster.
    int step_row = 0;
    int step_col = 0;
    if (p->row > m->row) step_row = 1;
    if (p->row < m->row) step_row = -1;
    if (p->col > m->col) step_col = 1;
    if (p->col < m->col) step_col = -1;

    // If both ways are blocked, the monster waits this turn.
    if (step_row != 0 && open_spot(m->row + step_row, m->col, p, head)) {
        m->row += step_row;
    } else if (step_col != 0 && open_spot(m->row, m->col + step_col, p, head)) {
        m->col += step_col;
    }
}

// Takes one step in a random direction, if that spot is open.
void wander(Monster* m, Player* p, Monster* head) {
    // The four directions, in order: up, down, left, right.
    int d_row[] = {-1, 1, 0, 0};
    int d_col[] = {0, 0, -1, 1};
    int dir = rand() % 4;
    if (open_spot(m->row + d_row[dir], m->col + d_col[dir], p, head)) {
        m->row += d_row[dir];
        m->col += d_col[dir];
    }
}

// The monster hits the player for a random amount in its kind's damage range.
int monster_attack(Monster* m, Player* p) {
    // range is how many different amounts it can hit for, so the roll lands
    // anywhere from min_damage to max_damage. Then armor takes some off.
    int range = m->kind->max_damage - m->kind->min_damage + 1;
    int damage = rand() % range + m->kind->min_damage - p->armor;
    // Armor makes hits smaller, but every hit still does at least 1.
    if (damage < 1) {
        damage = 1;
    }
    p->hp -= damage;
    return damage;
}

// Every living monster takes a turn. Next to the player it attacks, within sight it
// chases, and otherwise it wanders. Returns the total damage done to the player.
int monsters_turn(Monster* head, Player* p) {
    int hurt = 0;
    Monster* m = head;
    while (m != NULL) {
        if (m->hp > 0) {
            int dist = steps_apart(m->row, m->col, p->row, p->col);
            if (dist == 1) {
                hurt += monster_attack(m, p);
            } else if (dist <= SIGHT) {
                chase(m, p, head);
            } else if (!m->kind->guards) {
                wander(m, p, head);
            }
        }
        m = m->next;
    }
    return hurt;
}

// Moves the player one step, unless there's a wall in the way.
void move_player(Player* p, int d_row, int d_col) {
    int new_row = p->row + d_row;
    int new_col = p->col + d_col;
    if (map[new_row][new_col] != '#') {
        p->row = new_row;
        p->col = new_col;
    }
}

// The player hits a monster for 2 to 5 damage, plus bonuses from swords and levels.
// Returns the damage done.
int player_attack(Player* p, Monster* m) {
    int damage = rand() % 4 + 2 + p->attack;
    m->hp -= damage;
    return damage;
}

// Adds XP from a kill. Each level takes level * XP_PER_LEVEL XP, and leveling up
// raises max HP and damage. Returns the new level, or 0 if the player didn't level up.
int gain_xp(Player* p, int amount) {
    int new_level = 0;
    p->xp += amount;
    // It's a while loop because one kill could be worth more than one level.
    while (p->xp >= p->level * XP_PER_LEVEL) {
        p->xp -= p->level * XP_PER_LEVEL;
        p->level++;
        p->max_hp += LEVEL_HP;
        p->hp += LEVEL_HP;
        p->attack++;
        new_level = p->level;
    }
    return new_level;
}

// Potions go in the inventory. Everything else takes effect as soon as it's picked up.
void pick_up(Player* p, Item* it) {
    it->on_floor = false;   // it stays in the list, but it's off the map now
    switch (it->type) {
        case POTION:
            p->potions++;
            break;
        case WEAPON:
            p->attack += it->amount;
            break;
        case ARMOR:
            p->armor += it->amount;
            break;
        case GOLD:
            p->gold += it->amount;
            break;
        case TREASURE:
            p->has_treasure = true;
            break;
    }
}

// Drinks a potion and returns how much it healed. HP never goes above max_hp.
int drink_potion(Player* p) {
    p->potions--;
    int healed = POTION_HEAL;
    if (p->hp + healed > p->max_hp) {
        healed = p->max_hp - p->hp;
    }
    p->hp += healed;
    return healed;
}

// Shows everything about the player until they press a key.
void show_inventory(Player* p) {
    clear();
    printw("Inventory\n\n");
    printw("Level:   %d   (XP %d of %d for the next level)\n", p->level, p->xp, p->level * XP_PER_LEVEL);
    printw("HP:      %d of %d\n", p->hp, p->max_hp);
    printw("Damage:  %d to %d per hit (from swords and levels)\n", 2 + p->attack, 5 + p->attack);
    printw("Armor:   %d   (each hit on you does %d less, but always at least 1)\n", p->armor, p->armor);
    printw("Potions: %d   (press p to drink one, each heals %d HP)\n", p->potions, POTION_HEAL);
    printw("Gold:    %d\n\n", p->gold);
    printw("Press any key to go back.\n");
    refresh();
    getch();
}

// Empties the report at the start of a turn.
void clear_report(Report* r) {
    r->target = NULL;
    r->hit = 0;
    r->xp = 0;
    r->new_level = 0;
    r->item = NULL;
    r->healed = 0;
    r->note = NULL;
    r->hurt = 0;
}

// Describes what the player did last turn. Only one of these can happen in a turn,
// so it's one if else chain.
void print_action(Report* r) {
    if (r->target != NULL && r->target->hp > 0) {
        printw("You hit the %s for %d.\n", r->target->kind->name, r->hit);
    } else if (r->target != NULL) {
        printw("You hit the %s for %d and killed it. +%d XP.", r->target->kind->name, r->hit, r->xp);
        if (r->new_level > 0) {
            printw(" You reached level %d!", r->new_level);
        }
        printw("\n");
    } else if (r->item != NULL) {
        switch (r->item->type) {
            case POTION:
                printw("You picked up a potion. Press p to drink it.\n");
                break;
            case WEAPON:
                printw("You picked up a sword. Your hits do 1 more damage.\n");
                break;
            case ARMOR:
                printw("You picked up a piece of armor. Hits on you do 1 less damage.\n");
                break;
            case GOLD:
                printw("You picked up %d gold.\n", r->item->amount);
                break;
            case TREASURE:
                printw("You picked up the dragon's treasure!\n");
                break;
        }
    } else if (r->healed > 0) {
        printw("You drank a potion and healed %d HP.\n", r->healed);
    } else if (r->note != NULL) {
        printw("%s\n", r->note);
    }
}

// Draws the explored part of the map with any monsters and items on it, the player,
// the status bar, and what happened last turn.
void draw_screen(Player* p, Monster* monsters, Item* items, int floor_num, Report* r) {
    reveal_around(p);
    clear();
    for (int i=0; i<MAP_HEIGHT; i++) {
        for (int j=0; j<MAP_WIDTH; j++) {
            Monster* m = monster_at(monsters, i, j);
            Item* it = item_at(items, i, j);
            // Each spot shows the first of these that's true: blank if it's not explored,
            // the player, a monster, an item, and last the map itself. Monsters show up
            // anywhere you've explored, so one that wanders off doesn't just vanish.
            if (!seen[i][j]) {
                printw(" ");
            } else if (i == p->row && j == p->col) {
                printw("@");
            } else if (m != NULL) {
                printw("%c", m->kind->symbol);
            } else if (it != NULL) {
                printw("%c", item_symbols[it->type]);
            } else {
                printw("%c", map[i][j]);
            }
        }
        printw("\n");
    }

    // Under the map: the controls, the goal for this floor, and the status bar.
    printw("WASD: move/attack  e: pick up/stairs  p: drink potion  i: inventory  q: quit\n");
    if (floor_num < NUM_FLOORS) {
        printw("Goal: kill every monster, then take the stairs (>) down with e.\n");
    } else {
        printw("Goal: kill the dragon (D), then press e on its treasure (*) to win.\n");
    }
    printw("Floor %d/%d  HP %d/%d  Level %d (XP %d/%d)  Potions %d  Gold %d  Monsters %d\n",
           floor_num, NUM_FLOORS, p->hp, p->max_hp, p->level, p->xp, p->level * XP_PER_LEVEL,
           p->potions, p->gold, count_alive(monsters));

    // A hint about what you're standing on.
    Item* here = item_at(items, p->row, p->col);
    if (map[p->row][p->col] == '>' && count_alive(monsters) > 0) {
        printw("You're on the stairs. They unlock once every monster here is dead.\n");
    } else if (map[p->row][p->col] == '>') {
        printw("You're on the stairs. Press e to go down.\n");
    } else if (here != NULL) {
        printw("There's a %s here. Press e to pick it up.\n", item_names[here->type]);
    }

    // Last, what you did and how much the monsters hurt you.
    print_action(r);
    if (r->hurt > 0) {
        printw("You took %d damage.\n", r->hurt);
    }
    refresh();
}

// The game ends when the player dies or takes the dragon's treasure.
bool game_over(Player* p) {
    return p->hp <= 0 || p->has_treasure;
}

// Shows whether the player won or lost, then waits for a key.
void end_screen(Player* p, int floor_num) {
    clear();
    if (p->hp <= 0) {
        printw("You died on floor %d at level %d with %d gold. Game over.\n", floor_num, p->level, p->gold);
    } else {
        printw("You beat the dragon and took its treasure at level %d with %d gold. You win!\n", p->level, p->gold);
    }
    printw("Press any key to exit.\n");
    refresh();
    getch();
}

int main(int argc, char** argv) {
    // The -s option picks the random seed, so a dungeon can be played again.
    // Without it, the seed comes from the clock, so every game is different.
    unsigned seed = time(NULL);
    int opt;
    while ((opt = getopt(argc, argv, "s:")) != -1) {
        switch (opt) {
            case 's':
                seed = atoi(optarg);
                break;
            default:
                fprintf(stderr, "Usage: %s [-s seed]\n", argv[0]);
                return 1;
        }
    }
    srand(seed);

    // The values go in the same order as the Player struct: row, col, hp, max_hp, level,
    // xp, attack, armor, potions, gold, has_treasure. start_floor sets row and col.
    Player player = {0, 0, START_HP, START_HP, 1, 0, 0, 0, 0, 0, false};
    int floor_num = 1;
    Monster* monsters = start_floor(floor_num, &player);
    Item* items = spawn_items(&player, floor_num);
    Report report;
    clear_report(&report);

    // Start ncurses. noecho hides the keys you type, cbreak hands over each key right
    // away without waiting for Enter, and keypad turns on the arrow keys.
    initscr();
    noecho();
    cbreak();
    keypad(stdscr, TRUE);

    draw_screen(&player, monsters, items, floor_num, &report);

    // The game loop. Each time around, it reads one key, does what the key says,
    // gives the monsters their turn, and redraws the screen. q quits.
    int ch;
    while ((ch = getch()) != 'q') {
        // I start each turn with a blank report and fill it in as things happen.
        clear_report(&report);
        bool used_turn = false;     // true if this key should give the monsters a turn
        int d_row = 0;              // the move this key asks for, up is -1 and down is 1
        int d_col = 0;              // left is -1 and right is 1
        Item* here = item_at(items, player.row, player.col);   // the item under the player, if any

        switch (ch) {
            case 'w':
            case KEY_UP:
                d_row = -1;
                break;
            case 's':
            case KEY_DOWN:
                d_row = 1;
                break;
            case 'a':
            case KEY_LEFT:
                d_col = -1;
                break;
            case 'd':
            case KEY_RIGHT:
                d_col = 1;
                break;
            case 'e':
                // e does something different depending on what you're standing on.
                if (map[player.row][player.col] == '>' && count_alive(monsters) > 0) {
                    report.note = "The stairs are locked until every monster on this floor is dead.";
                } else if (map[player.row][player.col] == '>') {
                    // Going down: free this floor's lists and build the next floor.
                    floor_num++;
                    free_monsters(monsters);
                    free_items(items);
                    monsters = start_floor(floor_num, &player);
                    items = spawn_items(&player, floor_num);
                } else if (here != NULL && here->type == TREASURE && dragon_alive(monsters)) {
                    report.note = "The dragon is guarding its treasure. Kill it first.";
                } else if (here != NULL) {
                    pick_up(&player, here);
                    report.item = here;
                    used_turn = true;
                }
                break;
            case 'p':
                if (player.potions == 0) {
                    report.note = "You don't have any potions.";
                } else if (player.hp == player.max_hp) {
                    report.note = "You're already at full HP.";
                } else {
                    report.healed = drink_potion(&player);
                    used_turn = true;
                }
                break;
            case 'i':
                show_inventory(&player);
                break;
        }

        // Moving into a monster attacks it. Otherwise the player just steps.
        if (d_row != 0 || d_col != 0) {
            report.target = monster_at(monsters, player.row + d_row, player.col + d_col);
            if (report.target != NULL) {
                report.hit = player_attack(&player, report.target);
                if (report.target->hp <= 0) {
                    report.xp = report.target->kind->xp;
                    report.new_level = gain_xp(&player, report.xp);
                }
            } else {
                move_player(&player, d_row, d_col);
            }
            used_turn = true;
        }

        // Moving, attacking, picking up, and drinking all give the monsters a turn.
        // Taking the treasure wins the game right away, so I don't give them that one.
        if (used_turn && !player.has_treasure) {
            report.hurt = monsters_turn(monsters, &player);
        }

        if (game_over(&player)) {
            break;
        }
        draw_screen(&player, monsters, items, floor_num, &report);
    }

    // Pressing q also ends the loop, and then there's no end screen.
    if (game_over(&player)) {
        end_screen(&player, floor_num);
    }

    // Free the last floor and put the terminal back to normal.
    free_monsters(monsters);
    free_items(items);
    endwin();
    return 0;
}
