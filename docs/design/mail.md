# Mail and the PC's mailbox

Command 435 ([script-commands/400-499.md](../re/script-commands/400-499.md)) opens the player's PC's mailbox. A letter's
bytes are in [saves.md](../re/saves.md#the-mailbox). A Mail in the bag and the party's menu write and take letters too.

| Evidence | What it runs |
|---|---|
| `tools/harness/mail_mailbox.py` | The mailbox from a real PC: READ, ERASE, GIVE |
| `tools/harness/mail_letter.py` | Writing from the bag and on an erased letter's paper, the icons, the party's TAKE |
| Scratch runs, not kept (their pictures are the game's) | The rows marked "scratch" below: keys, sounds, fades, texts |

| Part | Files |
|---|---|
| A letter's fields | `src/formats/mail.*` |
| What ERASE and GIVE do | `src/sim/mailbox.*`, `src/apps/play_mail.cpp` |
| The screen: stages, keys, mouse | `src/apps/mailbox_menu.*` |
| The pictures | `src/apps/mailbox_view.*` |
| Writing and reading a letter: stages, keys, fades | `src/apps/mail_writer.*` |
| TAKE in the party's menu | `src/apps/mail_take.*` |
| Both in the field menus | `src/apps/mail_menus.cpp` |
| Tests | `tests/mailbox_test.cpp`, `tests/play_mail_test.cpp`, `tests/play_letters_test.cpp` |

The records and the letters given are in the saved script state (`ScriptState::mailbox`, `letters`), so a rewind takes
them back. Play writes both into the save.

## What it does

Entries are bank 408's of `msgdata/pl_msg.narc`, unless another bank is named.

| Choice | Effect | Confidence |
|---|---|---|
| A on a letter | Asks what to do with it (entry 6), with READ, ERASE, GIVE, CANCEL; no key works until the question is out | `confirmed` |
| READ | The letter, until A or B; nothing changes | `confirmed` |
| ERASE, NO | Nothing changes | `likely` |
| ERASE, YES | Entry 8, a second question: whether a Pokémon gets the paper; the save is still as before | `confirmed` |
| then NO | One paper goes to the bag and the record is emptied; with no room for it the paper is lost | `confirmed` |
| then YES | The party screen, then a new letter on the same paper (Writing a letter) | `confirmed` |
| GIVE, a member with empty hands | It holds the letter and its paper; the record is emptied, the bag stays | `confirmed` |
| GIVE, a member with an item | Refused (bank 453 entry 128), then as for B | `confirmed` |
| GIVE, an egg | The buzzer, 0x5F2, and the party screen stays | `likely` |
| GIVE, B | Entry 11, then the list; nothing changes | `confirmed` |
| B on the list, or CANCEL | The script goes on 6 frames after the sound | `confirmed` |

- The papers are items 137 to 148 in the kinds' order (`confirmed`: the game's table).
- An emptied record keeps its place: the other letters do not move up (`confirmed`).
- A letter that a Pokémon holds is the record's 0x38 bytes at battle value + 0x14 of its party entry (`confirmed`).
- In play a member's letter goes when its held item changes: the save then has the empty record there. What the game
  leaves is not measured.
- A record of zeros alone is not a letter for play: a save made by play from a new game can have them here.

## Writing a letter

| From | The way there | CONFIRM | CANCEL, YES |
|---|---|---|---|
| The bag: GIVE on a Mail, then a member | Empty hands: at once. An item: the question of any GIVE first, and YES | The member holds the paper and the letter; one paper leaves the bag, its old item goes in | The bag; nothing changes |
| A member's ITEM, GIVE, then a Mail in the bag | The same | The same, then the members | The members; nothing changes |
| The mailbox: ERASE, YES, YES, then a member | The same | The same, but the bag loses no paper; the record is emptied | The paper goes to the bag and the record is emptied; after a switch's YES, **two** papers do |

From the mailbox, B on the party screen, NO to the switch and a member that holds another letter (refused, bank 453 entry
128) each put one paper in the bag and empty the record. The second paper is the game's own: it puts one in the bag at the
switch's YES and one more at the end.

All `confirmed` by `mail_letter.py`, but for the members' screen after ITEM (scratch). A letter written adds 1 to record
0x2D (`confirmed`) and to the trainer's score (`confirmed`: it goes up by 1 or more; play uses event 2, `likely`).

| Key (scratch) | On the plates | Sound |
|---|---|---|
| Down, Up | The three phrases, then CONFIRM; no wrap | 0x5DC |
| Left, Right | CANCEL and CONFIRM | 0x5DC |
| A on a phrase | The phrase screen, kind 3 ([field-menus.md](field-menus.md)) | 0x5DD |
| A on CONFIRM | With no phrase, bank 409 entry 2; else the letter is done | 0x5DD; 0x5E3 |
| B, or A on CANCEL | Bank 409 entry 3 with YES and NO | 0x5DD |

The plates are `mail_gra.narc` member 36 over the paper's own tiles: each colour channel is the plate's plus a quarter of
the paper's, at most 31. The chosen plate pulses. No name and no icons show while
writing, and the text has colours 1 and 2 of the paper's fourth palette row.

| Fade (scratch) | Frames from the press |
|---|---|
| Party to the plates | dark 4 to 14, shown at 36 |
| Plates to the phrase screen | black at 12, shown by 62 |
| Phrase screen to the plates | black at 15, shown at 37 |
| CONFIRM to the party | black at 12, shown at 37 |
| CANCEL to the bag | black at 12, shown at 49 |

## Reading and taking a letter from the menus

| Choice | Effect | Confidence |
|---|---|---|
| CHECK on a Mail in the bag | The bare paper | scratch |
| MAIL on a member that holds a letter | READ, TAKE and CANCEL under bank 453 entry 39 | scratch |
| READ | The letter; nothing changes | scratch |
| TAKE | Entry 43 asks whether it goes to the PC | scratch |
| then YES | It is the mailbox's first free record (entry 46); with 20 letters nothing changes (50) | `confirmed` |
| then NO or B | Entry 47 asks whether the words may be lost | scratch |
| then YES | The paper goes to the bag (51); with no room nothing changes (83) | `confirmed` |
| then NO or B | Nothing changes | `confirmed` |

## The bytes of a new letter

| Field | Value (`confirmed` by `mail_letter.py`) |
|---|---|
| Head | The player's trainer id, gender, language 2, game 12, the paper's kind, the player's name |
| Icons | The member's and the next two's in the party; 0xFFFF for none |
| An icon's number | The species + 7; an egg 501; Deoxys' forms 503 to 505; Unown 506 + form; Burmy 534, 535; Wormadam 536, 537; Shellos 538; Gastrodon 539 |
| Forms, at 0x1E | 5 bits an icon, for Rotom, Giratina and Shaymin, whose number stays the species' |
| A phrase | Kind 3, its sentence and words |
| No phrase | Kind and words 0xFFFF; the game leaves any sentence there, play writes 0 |

## The pictures

| Part | Place | Art |
|---|---|---|
| Title | window at tile (1, 1), 9 x 2; text at x 10 | bank 408 entry 0 |
| List | window at tile (19, 1), 12 x 16; seven rows, 17 pixels apart from y 14; text at x 162, cursor at 153 | names in the window's colours 7 and 8 (a boy) or 3 and 4 (a girl) |
| Scroll arrows | (200, 10) and (200, 138), while rows are left that way | `graphic/fld_comact.narc` |
| A letter's menu | window at tile (1, 1), 14 x 8; rows 17 pixels apart from y 8; text at x 18, cursor at 9 | entries 1 to 4 |
| Paper | the whole screen | `graphic/mail_gra.narc` members kind (colours), 12 + kind (tiles), 24 + kind (screen) |
| Phrases | (24, 24), (24, 64), (24, 104); a second line 16 lower | colours 1 and 2 of the paper's second palette row |
| Writer's name | (168, 162) | the same |
| Icons | 32 x 32, their left at 112, 72 and 32, top at 144 | `pl_poke_icon.narc` by the icon's number, colour row by bits 12 to 15 |

The list keeps two rows under the cursor on the way down (`confirmed`), and over it on the way up (`likely`). It does not
wrap.

| Compared with the game, on the same letters | Pixels that differ |
|---|---|
| A letter on each of the twelve papers, the whole screen | 0 |
| The list with CANCEL below, and a letter's menu with its question, where our picture covers the field | 0 |
| ERASE's questions | only the page arrow, caught at another point of its blink, and YES/NO, which the comparison left out |

The comparison was a scratch run, not kept: the pictures are the game's. GIVE's party screen was not compared.

READ fades out in six steps of two frames, is black for 37 frames, and shows the letter at once. After the press it goes
black 13 frames later, stays so for 101, and fades in. Those are the game's times for loading; play keeps them. GIVE uses
the same fades (`guess`: its own were not measured).

## Keys, gamepad and mouse

Keys and gamepad as in the game. The mouse is ours: moving over a row puts the cursor there, a click takes it, and a
click goes on from a message or a letter. The mouse does not scroll the list.

## Not made or not verified

- The Day Care does not keep a letter given in play (O213).
- The icons on the paper show the number the letter has, without its form bits.
