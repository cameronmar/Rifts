# Legendaries

**Built 27 Nov 2026** as step 10 of [BUILD_ORDER.md](BUILD_ORDER.md): legendary weapons that change how you fight. DIRECTION.md asks for this: "a legendary that makes your dodge leave fire is remembered."

The code:

- `app/src/main/cpp/Legendary.h`: the table of effects.
- `Simulation::legendBlow` and the functions around it: what each effect does.
- `LegendaryItems::named`: the named drops.

All numbers are placeholders.

## Cameron's decisions (27 Nov 2026)

- **Forge and drops.**
  - A forged weapon that reaches Legendary I carries its weapon kind's effect and takes its name, for example "Faultline (Mithril Greatsword)".
  - Bosses and the slaver camps' masters can drop a named legendary. A dropped legendary can be given to another character once, then it's bound (the rule in DEV_BRIEF.md).
- **Tied to the weapon kind.** An effect works in every fighting style of that weapon.
- **One for each of the 13 weapons** to start.

## The thirteen

| Weapon | Legendary | What it does |
| --- | --- | --- |
| Sword (and shield) | Echoing Edge | Every third blow that lands sends a crescent of light on through the line ahead |
| Greatsword | Faultline | Heavy cuts and finishing cuts split the ground towards the foe struck, 6 m long, throwing back everyone along the crack |
| Longsword | Ember Riposte | A parry sets the blade alight. Your next three blows leave the foe burning (three ticks, 0.8 s apart) |
| Spear | Stormreach | Each thrust leaps as lightning to one more foe within 5 m, for half damage |
| Katana | Second Moon | Every cut lands again 0.35 s later, at half strength |
| Twin blades | Gale Step | Your dodge and roll spin a whirlwind of cuts round you (2.8 m) |
| Daggers | Hungry Knives | Each kill throws a free knife at the nearest foe |
| Fist weapons | Quakefist | Every fourth blow sends a shockwave that throws down everyone within 3 m |
| Chakram | Endless Ring | A thrown ring strikes twice as many foes before it comes back |
| Axes | Reaver's Cleave | Blows cleave on into every foe within 2.5 m of the one struck, for half damage |
| Maces and hammers | Bellbreaker | Heavy and finishing blows ring out. Foes within 3 m stagger, and their shields are knocked aside |
| Staff | Emberstep | Your dodge and roll leave burning ground behind you for 4 s |
| Bow | Splitwind | Every third arrow splits into three |

A held legendary's blade glows faintly in its element. The item's card in the inventory leads with "Legendary:" and what it does, and says whether the item can still be given.

## Where they come from

- **The forge:** a weapon forged at Legendary I rank (the forge's best) carries its kind's effect.
- **Drops**, when a captain or greater dies:
  - 8% chance from any captain or greater;
  - 15% from a slaver camp's master;
  - 25% from a commander or greater.
- **The drop's weapon:** 60% of drops are for the weapon in your hand; the rest are a random kind.
- **The drop itself:** the item is named for the legendary (for example "Faultline"), has 20% more damage than your weapon, and can be given once. A general or greater drops it at Legendary II. A "LEGENDARY FOUND" banner announces it.

## Testing (debug builds)

| Command | What it does |
| --- | --- |
| `am broadcast -a com.example.rifts.DEBUG --es live legend` | Equips the named legendary for the weapon in hand |
| `--es live "\"legend 2\""` | Equips one by its number (1 to 13, in the table's order) |
| `--es live "\"legend all\""` | Puts all thirteen in the pack |
| `--es live "\"legend drop\""` | Makes the next captain or greater drop one |

- **Log:** the lines start `LEGEND:`.
- **PC tests:** `tools/tests/host.sh` covers the table, the save round trip (the item's twelfth field, `legend,gifts`), older saves, and give-once.

## Tested on the phone (27 Nov 2026)

- **Seen working:** Echoing Edge, Faultline (cracks striking 2 and 3 foes), Stormreach, Second Moon, Gale Step, Reaver's Cleave, Bellbreaker, Emberstep and Splitwind.
- **Not seen yet:** Quakefist (only 3 punches landed, one short of the fourth-blow shockwave), Hungry Knives (no kills with the test's toughened enemies) and Endless Ring.
