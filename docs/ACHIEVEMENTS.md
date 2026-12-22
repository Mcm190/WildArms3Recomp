# Achievements

For RecompLauncher, through its Recomp Achievements library (`lib/recomp_achievements`). Based on the PS4 release's trophies ([list](https://psnprofiles.com/trophies/4723-wild-arms-3); conditions from [metagame.guide](https://metagame.guide/wild-arms-3-ps4/trophy-guide)). The PS4's 28th, for having all the others, is left out: RecompLauncher marks a game Mastered by itself.

The list is `tools/achievements.json`, written by `tools/make_achievements.py`, where the rules are. **RecompLauncher sends its own hosted copy to the game, and its team checks every list before it goes live**, so the achievements appear for players only once it has been accepted there. It was sent in on 22 December 2026. Started without RecompLauncher, the game has no achievements.

Every rule has been seen to unlock in the running game. Nobody has played the whole game with them yet: most were tested by setting the game's own values from outside, the fights by jumping to them with a strong party.

| Achievement | Condition | Points | What the rule watches | Tested |
|---|---|---|---|---|
| Intro to the Elements | Receive your first four mediums. | 10 | the four Guardians' story flags | values set by hand; one short of it gives nothing |
| Just Getting Started | Defeat Janus on the roof of the train. | 5 | the fight's result | fought, with the ending result set by hand |
| Nimble Fingers | Disarm a treasure chest trap. | 5 | the trap is disarmed when the chest opens | won a chest fight in the game; it says "Trap disarmed!" |
| Not Over Yet... | Defeat Janus at Ka Dingel. | 10 | the fight's result | won the fight |
| Best of Luck | Raise every character's LCK to BEST. | 10 | LCK of all four | values set by hand |
| Hidden Horticulture | Breed a plant in the Secret Garden. | 10 | a kind of plant becomes known, or its grade rises, in the garden | values set by hand; the same outside the garden gives nothing |
| Minor Upgrades | Upgrade an ARM attribute to level 5. | 5 | one of the five attributes of an ARM goes from 4 to 5 | values set by hand |
| Novice Gunslinger | Complete the Novice Division at Gunner's Heaven. | 5 | story flag of the division | values set by hand |
| Novice Nomad | Reach Migrant Level 5. | 5 | Migrant Seals owned | values set by hand; one short of it gives nothing |
| Ark Smash! | Win a battle using the Sandcraft's Ark Smasher. | 10 | a Sandcraft fight won with the Ark Smasher mounted | in a Sandcraft fight, with the win set by hand; another gun, a fight on foot or running away gives nothing |
| Fully Upgraded | Reach Upgrade Level 15 with an ARM. | 25 | the Upgrade Level the ARM screen shows | values set by hand |
| Guardians of Filgaia | Reach level 50 with all four characters. | 10 | levels of all four | values set by hand |
| Like No Tomorrow | Defeat Leehalt, Melody and Malik in the final battle at Yggdrasil. | 25 | the fight's result | won the fight |
| Packing a Punch | Inflict 50,000 damage with one strike. | 10 | a damage number on an enemy | a real hit whose number was changed to 50,000; 49,999 gives nothing |
| Taking to the Skies | Defeat Dragna Sieg at Deus Ex Machina. | 10 | the fight's result | won the fight |
| Shady Business | Buy something from the Black Market. | 5 | Gella goes down in the Black Market's buying page | values set by hand; selling, or paying elsewhere, gives nothing |
| Journeyman Gunslinger | Complete the Journeyman Division at Gunner's Heaven. | 10 | story flag of the division | values set by hand |
| Master Migrant | Reach Migrant Level 20. | 25 | Migrant Seals owned | values set by hand |
| Mother of the UFO's | Destroy the Mothership. | 10 | the fight's result | won the fight |
| Story Time | Read all 11 Adventure chapters to Kaitlyn and receive her EX File Key. | 10 | story flag of the key | values set by hand |
| Uncharted Territory | Explore 100% of the World Map. | 25 | the goblin who checks the map has handed over the reward for all of it | story flag set by hand |
| You Said the Magic Word | Defeat Lolithia at Mimir's Well. | 10 | the fight's result | won the fight; losing it gives nothing |
| Clever Girl | Complete every Millennium Puzzle. | 25 | the 20 puzzle flags | values set by hand; one short of it gives nothing |
| Demon Defeater | Defeat the Nega Filgaia. | 25 | the fight's result | won the last form; losing gives nothing |
| Dominant Drifters | Reach level 90 with all four characters. | 50 | levels of all four | values set by hand |
| Master Gunslinger | Complete each division and defeat Bad News at Gunner's Heaven. | 25 | story flag of the division | values set by hand |
| Out of the Abyss | Defeat Ragu O Ragla for the final time. | 50 | the fight's result | won the fight; losing it, or winning the one before it, gives nothing |

To try the list without RecompLauncher: `WA3_ACH_TEST=tools/achievements.json` with the shipped program prints each unlock to the log.
