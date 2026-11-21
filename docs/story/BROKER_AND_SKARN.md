# Free Ground: The Broker and Skarn

*Approved 20 Nov 2026. Copied from the Claude Doc on 21 Nov. The nemesis spine. The Broker is the man behind the scenes who keeps escaping; Skarn Grey-Hide is his bodyguard and the player's fighting rival. Both grow stronger each act, scaled to the player, so it's never an easy win.*

*Act numbers here are the original five-act numbers. With the Expansion Plan's seven acts, "Act 5" below is **Act 7, The Anvil**. See STORYBOARD.md for the reconciled order.*

## Who they are

- **The Broker:** Barzuel's buyer of people. Fine coat too warm for the steppe, rings, a tally board. Polite, bored, never raises his voice. He talks about people as stock and about war as chess. **His secret:** he was an Earth intake child who fell through to Eden and was sold. Earth name **Elias Venn**. **[OPEN] canon check** on when the awakening programme began.
- **Skarn Grey-Hide:** werewolf, 2.7 m, a mantle of stitched grey hides, one ear gone, a war axe. Cruel and pleased with himself. He likes it when they come back.
- **Tobin:** the freed captive who confesses he once informed. He's still informing, for the Broker, and the Broker feeds the resistance through him.
- **How they lose:** the Broker escapes every time until the last act. Skarn is beaten, but survives until his last stand.

## Act 1: the sale

**1. The Sale** (in the game). The Broker buys Hale for the Deep, with Skarn at his side. The player's first sight of them both.

The Broker: This one. Earthborn, and earth-touched. The Deep pays double for those.

**2. The First Beating** (new). On the Arms Tribute road, Skarn catches the player alone. It's a fight the player can't win. He stops short of killing them.

Skarn: The Broker wants you whole. Lucky.

> He takes your carbine. Skarn: Come and get it.

**3. The Pens** (change to the code). The player beats Skarn down to his last third, but he doesn't fall. He tears off his mantle, goes over the palisade, and is gone. The Broker watches from a wagon at the edge of the camp, then has it driven off.

Skarn: The Earthborn came back. Good. I like it when they come back.
The Broker (from the wagon, to no one): Mark it. Earthborn, collar broken, worth watching.

## Act 2: the offer

**4. The Offer.** The Broker meets the player face to face, in Factor Penhallow's office at the Havenmere Exchange. Civil. Tea.

The Broker: I sold your friend. I can buy him back. The price is a map.
You: Of what?
The Broker: Where the wolves sleep.

- **Refuse:** he smiles. "Of course. Then we'll do this the long way."
- **Pretend to agree:** he knows. "You're learning. Good. I hate an easy game."

**5. The Decoy.** Intel through Tobin points to a tithe column on the borderland road. The player frees it. It's a real success, but it was a decoy: the same night, the Broker moves the real column through the mountains.

The Broker (a note left with the freed column): Well played. Twelve for you. Forty for me.

**6. The Gate.** Skarn waits at the gate of Ashgate as the player escapes, now in Ironblood-forged plate, the player's carbine on his back. The player beats him narrowly and runs. He laughs.

Skarn: Faster than last time. Not fast enough.

## Act 3: the coast

**7. The Paid Bandits.** Red Dagny's riders cut the player's trade routes. Clearing them reveals the Broker's coin in their saddlebags. Territory mode opens properly here.

**8. The Tide.** The Sea-Chain raid succeeds, but the Broker used it: while the resistance was at sea, he took a coast territory. The board tilts.

The Broker (by mirror signal): Your Leviathan for my harbour. I'd make that trade every time.

**9. The Hunt for Tarrow.** Skarn's pack tries to collar Tarrow (the companion line's test). The player gets there in time, but Tarrow has to break the collar himself.

Skarn: A Regal pup in a collar. He'd have looked good on the Broker's wall.

## Act 4: the leak

**10. Tobin.** The player finds the leak. Tobin's confession in Act 2 was the Broker's move too: a small truth to hide a bigger one.

Tobin: He said if I told you about the garrison, you'd never look further. He was right.

- Choose: kill, trial or collar.
- **Mary's test still counts.** Keeping his secret in Act 2 was the right Warden choice, even though it cost you. Mary: "You gave him his chance. What he did with it is his."

**11. The Secret.** In Hesk's ledger, Mary finds an old intake record: a boy from Earth, Elias Venn, fallen through and sold to the Deep, years ago. The Broker.

Mary: He was twelve.

**12. The Fork.** The Broker's big move: a large force sits on the border of one of your territories. Attack his weakened land and he takes yours, or reinforce and lose the chance. (The fork from territory mode, in the main story once.)

## Act 5 (now Act 7): the endgame

**13. The Rooms.** The Broker's rooms in Cinderhithe, emptied an hour before you arrive. A chess board set out like the territory map, and one piece left for you: a pawn with your mark, or, if you hold most of the map, his own king on its side.

**14. Skarn's Last Stand.** Cinderhithe Quays. Skarn at his strongest, with no Broker to run to.

Skarn: He left me. Of course he left me. I'd have done the same.

- Choose: kill, trial or collar.
- **Collar:** Tarrow walks away. Grell, quietly: "Now he knows."
- The player gets the carbine back, with one charged round still in it.

**15. The Catch.** Only if you hold enough of the map to cut off his escape. Otherwise he gets away, and returns in your next season.

The Broker: You've built routes, posts, informers. You buy and you trade, and you've taken the board from me. You're me, done better.
You: I don't sell people.
The Broker: No. That's the part I never managed.

> If the player knows his secret:
You: You were twelve.
The Broker: Everyone's twelve once. Some of us were sold.

- Choose: kill, trial or collar. This choice feeds the ending.

## Settled (20 Nov)

- **The Broker's Earth name is Elias Venn.** It appears once, in the intake record, and the player can use it at the Catch.
- **Skarn takes the player's carbine** in the first beating. The player sees it again at the Gate, on Skarn's back, and gets it back at his last stand, with one charged round still in it.
- **If the Broker escapes,** season two opens with him already holding one of the player's old traders as an informant: he's learned from the first game.

## Still open

- **Canon check:** the intake record against the Earth bible (§10g). Canon says intake children feed the awakening programme on Earth; they aren't sent to Eden. Proposed: he fell through when one of the programme's early generators tore too wide, about 25 years before the game, which makes him late thirties. Canon doesn't yet fix when the programme began.

## Code tasks

For the coder, in `StoryData.h` and the encounter code. (STORYBOARD.md section 6 has the full, reconciled list.)

1. **The Pens:** Skarn escapes at the end instead of dying. Change the cleared beat to "Skarn tears off his mantle and goes over the palisade." Add the Broker's wagon line.
2. **The First Beating:** a new scripted encounter on the Arms Tribute road. Skarn can't be beaten: at 20% player health the fight ends in a cutscene. Remove the player's carbine and set a flag `skarn_has_carbine`.
3. **Skarn scaling:** Skarn's stats scale to the player's level each time he appears, so he always ends a fight with a bit more than the player.
4. **The carbine's return:** at Skarn's last stand, return the carbine with one charged round.
5. **The Broker never fights.** His scenes are dialogue and notes. His escape is a cutscene unless territory mode has cut off his routes.
6. **Tobin:** flag the Act 2 informer choice so Act 4 can reveal him, and keep the Warden trial flag (`warden_t2`) whatever happens later.
7. **Kill, trial or collar:** use the same three-way choice for Tobin, Skarn and the Broker, and record each for the endings.
