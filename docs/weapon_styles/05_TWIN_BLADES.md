# Twin blades

> **Linked canon.** Part of the weapon styles set; banner, pipeline, timing, sockets and events are in [`00_README.md`](00_README.md). **Canon carriers:** Selena (the twin ninjato Amaterasu and Kagetsu, which take her fire through the steel), Michael (his swords). **After any change, run the canon check in the README.**

**Weapon code:** `tb`. **Sockets:** `grip_main` (right blade), `grip_off_weapon` (left blade, parented to the left-hand bone), `tip` and `tip_l`, `sheath_back` (crossed on the back) or `sheath_hip_l` / `sheath_hip_r`.

**The weapons:** two one-handed blades, either a matched pair or one long and one short. Each blade is its own mesh on its own hand bone. Neither hand is an off hand: both attack.

| Style | Tradition | Feel | Suggested order |
|---|---|---|---|
| **Double weave** | Filipino *eskrima* / *kali* double weapon (*sinawali*) | Constant weaving rhythm, both blades always moving | Warden |
| **Long and short** | *Espada y daga* (sword and dagger) | One blade defends, the other answers | Sentinel |

---

## Double weave (sinawali)

**Idea:** the two blades take turns in an unbroken weaving pattern, like strands in a mat (which is what *sinawali* means). While one strikes, the other chambers to strike next, so there's never a gap.

**Body:** light and bouncy; the shoulders turn with each strike. The blades cross in front of the body on every exchange.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `tb_weave_idle` | Both blades up, one high and one low, crossed slightly. | — | Combat Idle, edited |
| `tb_weave_cycle` | **Loop.** Alternating high and low strikes from each hand in a weaving rhythm. | hit per strike, cancel | Double Combo Attack, edited |
| `tb_weave_scissor` | Both blades cut in from opposite sides at once and cross at the target. | hit ×2 | Keyframe |
| `tb_weave_spin` | Spinning cut with both blades extended. | hit (area), trail | Double Blade Spin |
| `tb_weave_lunge` | Lunging double thrust. Root motion. | hit ×2 | Thrust Slash, edited |

**Code notes:** like the montante's cycle, `tb_weave_cycle` is held to keep going. Selena's fire can run through both blades as a damage-over-time add-on.

## Long and short (espada y daga)

**Idea:** the long blade attacks; the short blade, held close, catches and redirects the enemy's weapon. The rhythm is parry with the left, strike with the right in the same beat.

**Body:** turned sideways, the long blade forward, the short blade held back near the chest.

| Clip | Description | Events | Meshy base |
|---|---|---|---|
| `tb_ls_idle` | Long blade forward, short blade guarding the chest. | — | Keyframe |
| `tb_ls_parry_strike` | The short blade deflects; the long blade strikes in the same beat. | parry, hit | Counterstrike, edited |
| `tb_ls_thrust` | Long thrust with the short blade still guarding. | hit, cancel | Thrust Slash, edited |
| `tb_ls_trap` | Trap the enemy's weapon between both blades and twist it away. | grab, hit (disarm) | Keyframe |
| `tb_ls_close_stab` | Step inside and stab with the short blade. | hit | Keyframe |

## Sources

- [Escrima: the Filipino weapon-based martial art](https://www.lowkickmma.com/escrima-filipino-weapon-martial-art/)
- [Eskrima / Kali essentials (Black Belt)](https://www.blackbeltmag.com/eskrima-kali-essentials-the-filipino-martial-art-of-stick-hands-and-blades)
- [Traditional Filipino weapons, use, and combinations](https://martialtalk.com/threads/weapon-art-question.410/page-2)
