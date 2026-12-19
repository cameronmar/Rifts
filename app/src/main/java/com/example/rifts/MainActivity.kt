package com.example.rifts

import android.os.Bundle
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import android.view.WindowInsets
import android.view.WindowInsetsController
import android.widget.*
import com.google.androidgamesdk.GameActivity

class MainActivity : GameActivity() {
    companion object {
        init {
            System.loadLibrary("rifts")
        }
    }

    private lateinit var textLevel: TextView
    private lateinit var textOrder: TextView
    private lateinit var textClass: TextView
    private lateinit var textPersonality: TextView
    private lateinit var barHealth: ProgressBar
    private lateinit var barMana: ProgressBar
    private lateinit var barStamina: ProgressBar

    private lateinit var inventoryView: FrameLayout
    private lateinit var characterView: FrameLayout
    private lateinit var forgeView: FrameLayout
    private lateinit var shopView: LinearLayout
    private lateinit var fortressHqView: FrameLayout
    private lateinit var settlementView: LinearLayout
    private lateinit var skillTreeView: FrameLayout
    private lateinit var skillCategoriesView: FrameLayout
    private lateinit var treeView: FrameLayout
    private lateinit var subtreePickerView: FrameLayout
    private lateinit var dialogueView: LinearLayout
    private lateinit var btnPortal: Button
    
    private lateinit var minimapView: MiniMapView
    private lateinit var questCompass: QuestCompassView
    private lateinit var questJournal: QuestJournalScreen
    private lateinit var forgeScreen: ForgeScreen
    private lateinit var smithy: SmithyScreen
    private lateinit var rankUp: RankUpScreen
    private lateinit var counter: CounterScreen
    private lateinit var dungeonScreen: DungeonScreen
    private lateinit var boardScreen: BoardScreen
    private lateinit var territoryScreen: TerritoryMapScreen
    private lateinit var researchScreen: ResearchScreen
    private lateinit var rewardBanner: RewardBanner
    private lateinit var lionMenu: LionMenu   // the lion head's menu (LionMenu.kt)
    private var dungeonBack = UIState.PAUSED   // where the dungeon list closes to
    private var counterBack = UIState.SMITHY   // where the counter closes to: the smithy, or the Trader's Hut
    private lateinit var buildingScreen: BuildingScreen
    private lateinit var collarRoom: CollarRoomScreen   // a room of the Hall, over its building screen
    private lateinit var temperAnvil: ForgeAnvilView   // the anvil for striking a rank-up yourself
    // True from walking into the smithy until the player is back on the HUD: the
    // forge and the counter close back to the shopfront while it is.
    private var inSmithy = false
    private lateinit var inventoryScreen: InventoryScreen
    private lateinit var sfx: Sfx
    private lateinit var music: Music
    private lateinit var characterScreen: CharacterScreen
    private var journalReturn = UIState.HUD
    private var isMapFullscreen = false
    private val mapUpdateHandler = android.os.Handler(android.os.Looper.getMainLooper())
    
    private lateinit var startScreenView: FrameLayout
    private lateinit var creatorView: FrameLayout
    private lateinit var creator: CharacterCreator
    private lateinit var campDialogue: CampDialogue
    private lateinit var hudView: View
    private lateinit var pauseView: FrameLayout
    private lateinit var deathView: FrameLayout
    private lateinit var enemyCards: EnemyCardsScreen

    // Continue builds a placeholder character for the save to load into
    // (the save carries the order and looks).
    private val continueOrder = 1 // WARDEN
    private val continueGender = 0 // MALE

    private var attackPressStartTime: Long = 0

    enum class UIState { HUD, INVENTORY, CHARACTER, FORGE, DIALOGUE, FORTRESS_HQ, SHOP, SKILLS, START_SCREEN, CREATOR, PAUSED, DEATH, SKILL_CATEGORIES, TREE_VIEW, SUBTREE_PICKER, ENEMY_CARDS, JOURNAL, FORGE_CRAFT, SETTLEMENT, SMITHY, RANK_UP, COUNTER, DUNGEONS, BOARD, TERRITORY, RESEARCH }

    // Forge selection state - which material/stone slot is currently tapped,
    // and which tab (Upgrade/Craft) is active. -1 = nothing selected yet.
    private var inventoryCategory = "ALL"
    private var selectedMetalIndex = -1
    private var selectedStoneIndex = -1
    private var selectedWeaponTypeIndex = -1
    private var forgeTabIsCraft = false

    private var currentUIState = UIState.START_SCREEN

    // Device tests (debuggable builds only): commands while the game runs, e.g.
    //   am broadcast -a com.example.rifts.DEBUG --es goto -50,28
    //   am broadcast -a com.example.rifts.DEBUG --ez dump true   (logs DEBUG: lines)
    //   am broadcast -a com.example.rifts.DEBUG --es skip a1_smith (a stage select: earlier quests done)
    private val debugReceiver = object : android.content.BroadcastReceiver() {
        override fun onReceive(context: android.content.Context?, i: android.content.Intent) {
            i.getStringExtra("goto")?.split(",")?.mapNotNull { it.trim().toFloatOrNull() }
                ?.takeIf { it.size == 2 }?.let { debugTeleport(it[0], it[1]) }
            i.getIntExtra("zone", -1).takeIf { it >= 0 }?.let { debugZone(it) }
            if (i.hasExtra("erace")) debugRace(i.getIntExtra("erace", -1))   // --ei erace N: the next waves are race N (MonsterRace order, 9 troll, 7 lizard, 13 werewolf), -1 off
            if (i.hasExtra("cine")) debugCine(i.getBooleanExtra("cine", true))   // --ez cine false: the sword clips as authored, no hit freeze
            if (i.hasExtra("townspeed")) debugTownSpeed(i.getFloatExtra("townspeed", 1f))   // --ef townspeed 20: the town's test clock
            i.getStringExtra("skip")?.let { debugSkip(it) }   // --es skip a1_pens: every quest before it done
            i.getStringExtra("equip")?.let { debugEquip(it) }  // --es equip "Round Shield": puts on a pack item
            if (i.getBooleanExtra("creator", false)) { testRun = true; Scores.off = true; openCreator() }   // --ez creator true: the character creator, with no slot picked and nothing saved
            if (i.getBooleanExtra("dump", false)) debugDump()
            if (i.getBooleanExtra("townfound", false)) { debugTownKit(); debugTownFound() }   // --ez townfound true: a founded settlement (as TEST MODES' town)
            if (i.getBooleanExtra("forgekit", false)) debugForgeKit()   // --ez forgekit true: metals, stones, gold
            if (i.hasExtra("forgefate")) debugForgeFate(i.getIntExtra("forgefate", 0))   // --ei forgefate 1: every rank-up attempt a critical fail, auto forgings flawed (0: as normal)
            if (i.getBooleanExtra("gauntlet", false)) debugGauntlet()
            if (i.getBooleanExtra("boardday", false)) debugBoardNextDay()   // --ez boardday true: the board turns over to the next day
            if (i.hasExtra("dungeon")) startDungeonStage(i.getIntExtra("dungeon", 0), i.getIntExtra("stage", 1), i.getIntExtra("tier", 0), i.getBooleanExtra("band", false))   // --ei dungeon D --ei stage N: straight into a stage   // --ez gauntlet true: horde mode (endless waves)
            if (i.hasExtra("rift")) startRift(i.getIntExtra("rift", 1))   // --ei rift N: straight into a rift run (open it first: --es live "rift open N")
            if (i.hasExtra("tough")) debugTough(i.getBooleanExtra("tough", false))   // --ez tough true: enemies 8x health, the player unhurt
            if (i.getBooleanExtra("awaken", false)) debugAwaken()   // --ez awaken true: fire magic, its first spell slotted
            if (i.getBooleanExtra("savecheck", false)) SaveSlots.used(this@MainActivity).forEach { slot ->   // --ez savecheck true: read-only load test of each slot
                SaveSlots.data(this@MainActivity, slot)?.let { debugSaveCheck(slot, it) } }
            if (i.getBooleanExtra("spend", false)) debugSpend()         // --ez spend true: points spent as a fighter would
            if (i.getBooleanExtra("cineskills", false)) debugCineSkills()   // --ez cineskills true: every built cinematic skill learned and slotted
            when (i.getStringExtra("open")) {   // --es open smithy|inventory|character|hud
                "smithy" -> openSmithy()
                "inventory" -> { updateInventoryUI(); switchUI(UIState.INVENTORY) }
                "character" -> { refreshCharacterSheet(); switchUI(UIState.CHARACTER) }
                "hud" -> switchUI(UIState.HUD)
            }
            i.getStringExtra("stick")?.split(",")?.mapNotNull { it.trim().toFloatOrNull() }   // --es stick "0,-1": the stick held there ("0,0" lets go)
                ?.takeIf { it.size == 2 }?.let { onMove(it[0], it[1]) }
            if (i.hasExtra("camview")) setCameraView(i.getIntExtra("camview", 0))   // --ei camview 1: close third person (0 top-down), not saved
            if (i.hasExtra("camzoom")) debugCamZoom(i.getFloatExtra("camzoom", 1f))   // --ef camzoom 0.3: camera drawn in (1 = normal)
            if (i.hasExtra("creatorscale")) debugCreatorScale(i.getFloatExtra("creatorscale", 2f))   // --ef creatorscale 1.5: the creator's supersampling
            if (i.hasExtra("rscale")) debugRenderScale(i.getFloatExtra("rscale", 0.75f))   // --ef rscale 0.6: the 3D scene's resolution, for timing
            if (i.hasExtra("twotouch")) debugTwoTouch(i.getStringExtra("twotouch") ?: "both")   // --es twotouch both|stick|drag: a two-finger stick + look drag
            if (i.hasExtra("quality")) setQuality(i.getIntExtra("quality", 1))   // --ei quality N: 0 Low .. 3 Ultra (not saved)
            if (i.hasExtra("gfx")) debugGfx(i.getIntExtra("gfx", 0))      // --ei gfx N: graphics off bits (1 shadows, 2 fire light, 4 fog) for timing
            if (i.hasExtra("gstyle")) setGreatswordStyle(i.getIntExtra("gstyle", 0))   // --ei gstyle N: 0 montante, 1 zweihander, 2 spadone
            if (i.hasExtra("bstyle")) setFightingStyle(13, i.getIntExtra("bstyle", 0))   // --ei bstyle N: 0 horse-archer, 1 longbow, 2 kyudo
            if (i.hasExtra("wstyle")) setFightingStyle(i.getIntExtra("wkind", 0), i.getIntExtra("wstyle", 0))   // --ei wkind K --ei wstyle N: any weapon's style
            i.getStringExtra("live")?.let { android.util.Log.i("RIFTS", "LIVE: " + debugLive(it)) }   // --es live hour|day|gold|shards|dump: the live-systems debug panel
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        prefetchModels(assets)   // the engine's biggest models start parsing now, on worker threads
        val t0 = android.os.SystemClock.uptimeMillis(); fun mark(w: String) = android.util.Log.i("RIFTS", "BOOT: " + w + " " + (android.os.SystemClock.uptimeMillis() - t0) + " ms")
        // The account (shards, titles, forge level, the authority's log) is the
        // install's, not a slot's: loaded before any character.
        loadAccountData(SaveSlots.account(this))
        if (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0) {
            val filter = android.content.IntentFilter("com.example.rifts.DEBUG")
            if (android.os.Build.VERSION.SDK_INT >= 33) registerReceiver(debugReceiver, filter, android.content.Context.RECEIVER_EXPORTED)
            else @Suppress("UnspecifiedRegisterReceiverFlag") registerReceiver(debugReceiver, filter)
        }
        
        // (HudRoot: a finger dragging the open screen beside a held stick still turns the camera)
        val root = HudRoot(this, { currentUIState == UIState.HUD }) { a, id, x, y -> onLookTouch(a, id, x, y) }
        addContentView(
            root,
            ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
        )

        // Combat numbers float over the game, under the HUD's controls.
        root.addView(DamagePopupView(this, { if (targetShown) null else getNameplate() }) { getDamagePopups() })
        val hud = layoutInflater.inflate(R.layout.hud_overlay, root, false)
        root.addView(hud)
        hudView = hud

        inventoryScreen = InventoryScreen(this,
            gear = { getGearRows() },
            equip = {
                if (quickSpellBars(it)) UiKit.toast(this, "Your quick attack is ${getQuickChoice()}: empty hands or a mage's staff only. Take it off in Skills first", true)
                equipInventoryItem(it)
            },
            unequip = { unequipSlot(it) },
            icon = { itemIcon(it) },
            spellIcon = { skillIcon(it) },
            knownSpells = { getKnownSpells() },
            equippedSpells = { getEquippedSpells() },
            toggleSpell = { toggleSpellEquip(it) },
            spellSlotsFull = { areSpellSlotsFull(it) },
            isWard = { isWardSpell(it) },
            blockWard = { blockWard() ?: "" },
            setBlockWard = { setBlockWard(it) },
            header = { inventoryHeader() },
            fresh = { if (isEngineReady()) packFresh() else null },
            seen = { seenInPack(it) },
            sortSaved = { settingsPrefs().getInt("packsort", 0) },
            saveSort = { settingsPrefs().edit().putInt("packsort", it).apply() },
            save = { saveGame() },
            close = { switchUI(UIState.HUD) })
        inventoryView = inventoryScreen.view
        root.addView(inventoryView)

        characterScreen = CharacterScreen(this,
            summary = { getClassSummaryText() },
            points = { getAttributePoints() },
            attributes = { getAttributesInfo() },
            invest = { investAttributePoint(it) },
            refund = { refundAttributePoint(it) },
            draftCount = { draftCount(it) },
            draftTotal = { draftPoints() },
            commit = { commitPoints() },
            revert = { revertPoints() },
            pendingChanged = { updatePendingGlow() },
            derived = { getDerivedStats() },
            openSkills = { switchUI(UIState.SKILL_CATEGORIES) },
            openInventory = { updateInventoryUI(); switchUI(UIState.INVENTORY) },
            openQuests = { openJournal(UIState.CHARACTER) },
            close = { switchUI(UIState.HUD) },
            cycleTitle = { debugLive("title").removePrefix("Title: ").let { id -> if (id.isEmpty()) "" else debugLive("titlename") } })
        characterView = characterScreen.view
        root.addView(characterView)

        forgeView = layoutInflater.inflate(R.layout.forge_ui, root, false) as FrameLayout
        root.addView(forgeView)

        shopView = layoutInflater.inflate(R.layout.shop_ui, root, false) as LinearLayout
        root.addView(shopView)

        fortressHqView = layoutInflater.inflate(R.layout.fortress_hq_ui, root, false) as FrameLayout
        root.addView(fortressHqView)

        settlementView = layoutInflater.inflate(R.layout.settlement_ui, root, false) as LinearLayout
        root.addView(settlementView)
        setupSettlement()

        skillTreeView = layoutInflater.inflate(R.layout.skill_tree_ui, root, false) as FrameLayout
        root.addView(skillTreeView)

        skillCategoriesView = layoutInflater.inflate(R.layout.skill_web_ui, root, false) as FrameLayout
        root.addView(skillCategoriesView)

        treeView = layoutInflater.inflate(R.layout.tree_view_ui, root, false) as FrameLayout
        root.addView(treeView)

        subtreePickerView = layoutInflater.inflate(R.layout.subtree_picker_ui, root, false) as FrameLayout
        root.addView(subtreePickerView)

        startScreenView = layoutInflater.inflate(R.layout.start_screen, root, false) as FrameLayout
        root.addView(startScreenView)

        creatorView = layoutInflater.inflate(R.layout.character_creator, root, false) as FrameLayout
        root.addView(creatorView)

        val campView = layoutInflater.inflate(R.layout.camp_dialogue, root, false)
        root.addView(campView)
        campDialogue = CampDialogue(campView,
            nearbyNpc = { campNearbyNpc() },
            inRange = { npc -> npcInRange(npc) },
            talk = { npc, option -> campDialogue(npc, option) },
            hudShowing = { currentUIState == UIState.HUD && !isMapFullscreen },
            openShop = { showShop(1) },
            openForge = { openSmithy() },
            sceneWaiting = { storySceneWaiting() },
            panelClosed = { storyPanelClosed() },
            onLine = { if (::sfx.isInitialized) sfx.play("blip") },
            sound = { name -> if (::sfx.isInitialized) sfx.play(name) })
        // Cutscenes: film bars, the HUD out of the way, the fades (under the dialogue panel).
        Cinematic(root, campView, hudView, { cinematicState() }, { currentUIState == UIState.HUD && !isMapFullscreen })

        pauseView = layoutInflater.inflate(R.layout.pause_ui, root, false) as FrameLayout
        root.addView(pauseView)

        deathView = layoutInflater.inflate(R.layout.death_ui, root, false) as FrameLayout
        root.addView(deathView)

        enemyCards = EnemyCardsScreen(this, { level, cls -> getEnemyCards(level, cls) }, { switchUI(enemyCardsReturn) })
        root.addView(enemyCards.view)

        questJournal = QuestJournalScreen(this, { getQuestJournal() }, { id -> trackQuest(id) }, { switchUI(journalReturn) })
        root.addView(questJournal.view)

        sfx = Sfx(this)
        music = Music(this)
        applySound()
        ForgeAnvilView.preload(this)   // the anvil's pictures, off the start-up path
        forgeScreen = ForgeScreen(this,
            sound = { sfx.play(it) },
            options = { forgeOptions() },
            preview = { t, b, m, g, n, mask, w -> forgePreview(t, b, m, g, n, mask, w) },
            make = { t, b, m, g, n, mask, w, blows -> forgeMake(t, b, m, g, n, mask, w, blows) },
            openUpgrade = { rankUp.show(); switchUI(UIState.RANK_UP) },
            close = { leaveForge() },
            testKit = if (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0) ({ debugForgeKit() }) else null)
        root.addView(forgeScreen.view)
        // The smithy's shopfront: every way into a forge comes here first.
        smithy = SmithyScreen(this,
            sound = { sfx.play(it) },
            smelterRows = { getSmelterRows() },
            smelt = { bar -> settlementAction(5, bar) },   // SettlementAction::TOWN_SMELT
            openCounter = { counterBack = UIState.SMITHY; counter.show(); switchUI(UIState.COUNTER) },
            openForge = { openForgeCraft() },
            edgeSmith = { critEdgeSmith() },
            edgeRows = { critEdgeRows(it) },
            edgeAdd = { i, s -> critEdgeAdd(i, s) },
            gold = { getPlayerGold() },
            itemIcon = { itemIcon(it) },
            close = { switchUI(UIState.HUD) })
        root.addView(smithy.view)
        // The smithy's shop counter: buy, sell and trade. It closes back to the shopfront.
        counter = CounterScreen(this,
            sound = { sfx.play(it) },
            gold = { getPlayerGold() },
            buyRows = { getShopItems(1) },
            buy = { buyShopItem(1, it) },
            sellRows = { getCounterSellRows() },
            sell = { kind, id, count -> counterSell(kind, id, count) },
            goods = { getCounterGoods() },
            trade = { offer, kind, id, count, commit -> counterTrade(offer, kind, id, count, commit) },
            close = { switchUI(counterBack) })
        root.addView(counter.view)
        // A building of the settlement: its picture, what the next level costs, the build as it goes up.
        buildingScreen = BuildingScreen(this,
            sound = { sfx.play(it) },
            card = { getBuildingCard(it) },
            rows = { getSettlementRows(it) },
            action = { act, arg -> settlementAction(act, arg) },
            use = { useTownBuilding(it) },
            close = { switchUI(UIState.HUD) })
        root.addView(buildingScreen.view)
        collarRoom = CollarRoomScreen(this, rows = { getCollarRoom() }, close = { buildingScreen.refresh() })
        root.addView(collarRoom.view)
        // Ranking a weapon up, at the anvil. It closes back to the forge screen.
        rankUp = RankUpScreen(this,
            sound = { sfx.play(it) },
            weapons = { getRankUpWeapons() },
            stones = { getForgeStonesInfo() },
            bars = { getRankUpBars() },
            info = { weapon, stone -> getRankUpInfo(weapon, stone) },
            smithInfo = { getRankUpSmith() },
            temper = { weapon, stone, accuracy -> temperWeapon(weapon, stone, accuracy) },
            close = { openForgeCraft() })
        root.addView(rankUp.view)
        // Dungeon stages (DungeonScreen.kt): the ladder, and the result card over the HUD after a stage.
        dungeonScreen = DungeonScreen(this,
            rows = { getDungeonRows() },
            start = { d, stage, tier, band -> startDungeonStage(d, stage, tier, band); switchUI(UIState.HUD) },
            trial = { onRankTrialClicked(); switchUI(UIState.HUD) },
            leave = { leaveDungeon() },
            inside = { isInDungeon() },
            close = { switchUI(dungeonBack) },
            sound = { sfx.play(it) },
            startRift = { level -> startRift(level); switchUI(UIState.HUD) },
            fuse = { rank -> fuseRiftSalvage(rank) })
        root.addView(dungeonScreen.view)
        // The daily and weekly board (BoardScreen.kt).
        boardScreen = BoardScreen(this, rows = { getBoardRows() }, close = { switchUI(boardBack) })
        root.addView(boardScreen.view)
        // The territory map (TerritoryMapScreen.kt): a takeover or defence goes to the arena.
        territoryScreen = TerritoryMapScreen(this, rows = { getTerritoryRows() },
            act = { i, action, a, b -> territoryAction(i, action, a, b) },
            debug = applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0,
            toBattle = { switchUI(UIState.HUD) },
            close = { switchUI(modeBack) })
        root.addView(territoryScreen.view)
        // The Research Hall (ResearchScreen.kt).
        researchScreen = ResearchScreen(this, rows = { getResearchRows() }, act = { a, id, slot -> researchAction(a, id, slot) },
            debug = applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0,
            close = { switchUI(modeBack) })
        root.addView(researchScreen.view)
        // Over everything: a stage's result, and the banner for a finished task (QuestRewards.kt).
        root.addView(dungeonScreen.result)
        rewardBanner = RewardBanner(this) { sfx.playEngine(11) }   // Sfx.QUEST
        lionMenu = LionMenu(this) { p -> if (currentUIState == UIState.HUD) setWorldPaused(p) }
        root.addView(lionMenu.view)
        root.addView(rewardBanner.view)
        cutIn = CutIn(this)
        root.addView(cutIn.view)   // an ultimate's flash and name (CutIn.kt)
        lootWindow = LootWindow(this, rows = { lootRows() }, gearRanks = { lootGearRanks() }, take = { k, i -> takeLoot(k, i) }, closed = { closeLoot() },
            itemIcon = { itemIcon(it) }, sound = { sfx.play(it) })
        val dens = resources.displayMetrics.density
        (hud as ViewGroup).addView(lootWindow.view, RelativeLayout.LayoutParams((270 * dens).toInt(), (236 * dens).toInt()).apply {
            addRule(RelativeLayout.CENTER_VERTICAL); addRule(RelativeLayout.ALIGN_PARENT_RIGHT)
            rightMargin = (28 * dens).toInt()
        })
        // The lessons' panel sits between the thumbs; the meter's ring goes round the stick, under its touches.
        tutorialView = TutorialView(this) { sfx.play(it) }
        hud.addView(tutorialView.view, RelativeLayout.LayoutParams((290 * dens).toInt(), -2).apply {
            addRule(RelativeLayout.CENTER_HORIZONTAL); addRule(RelativeLayout.ALIGN_PARENT_BOTTOM)
            bottomMargin = (10 * dens).toInt()
        })
        tutorialView.view.translationX = -14 * dens   // (clear of the guard's button)
        ultMeter = UltMeterView(this)
        hud.addView(ultMeter, hud.indexOfChild(hud.findViewById(R.id.joystick_outer)) + 1,
            RelativeLayout.LayoutParams((152 * dens).toInt(), (152 * dens).toInt()).apply {
                addRule(RelativeLayout.ALIGN_PARENT_BOTTOM); addRule(RelativeLayout.ALIGN_PARENT_LEFT)
                leftMargin = (16 * dens).toInt(); bottomMargin = (16 * dens).toInt()   // centred on the stick
            })

        dialogueView = hud.findViewById(R.id.dialogue_container)

        setupUI(hud)
        setupHQ()
        setupShop()
        setupSkillTree()
        setupCharacterSheet()
        setupForge()
        setupInventoryTabs()
        setupPause()
        applySettings()
        setupTargetCard()
        setupStartFlow()
        setupDeathScreen()
        setupSkillCategories()
        setupTreeView()
        setupSubtreePicker()
        
        // Start in Start Screen state
        switchUI(UIState.START_SCREEN)
        mark("menus built")   // logcat RIFTS BOOT: the main thread's share of the start-up
    }

    // Leaving the menus with points spent but not committed: keep or undo.
    private var askingPoints = false
    private fun askPoints(then: () -> Unit) {
        if (askingPoints) return
        askingPoints = true
        val n = draftPoints()
        android.app.AlertDialog.Builder(this)
            .setTitle("Keep your points?")
            .setMessage("You spent $n point${if (n == 1) "" else "s"} without committing.")
            .setPositiveButton("COMMIT") { _, _ -> commitPoints(); then() }
            .setNegativeButton("UNDO") { _, _ -> revertPoints(); then() }
            .setNeutralButton("STAY", null)
            .setOnDismissListener { askingPoints = false; updatePendingGlow() }
            .show()
    }

    // SKL glows gold while points wait to be committed.
    private fun updatePendingGlow() {
        if (!::hudView.isInitialized) return
        hudView.findViewById<Button>(R.id.btn_open_skills)?.let { PendingGlow.set(it, draftPoints() > 0) }
        if (::lionMenu.isInitialized) lionMenu.setBadge(draftPoints() > 0)
    }

    private fun switchUI(state: UIState) {
        if (::collarRoom.isInitialized && state != UIState.SETTLEMENT) collarRoom.hide()
        updatePendingGlow()
        if (state == UIState.HUD && currentUIState != UIState.HUD && !askingPoints && draftPoints() > 0) {
            askPoints { switchUI(UIState.HUD) }
            return
        }
        val previous = currentUIState
        currentUIState = state
        if (state != UIState.HUD) letGoGuard()
        if (previous == UIState.INVENTORY && state != previous && isEngineReady()) seenInPack(-1)   // (new until the pack's been closed)
        // A menu opening over the game, or closing back to it.
        if (::sfx.isInitialized && previous != state) {
            val game = setOf(UIState.HUD, UIState.DIALOGUE)
            if (previous in game && state !in game && state != UIState.START_SCREEN) sfx.play("menu_open")
            else if (previous !in game && state in game && previous != UIState.CREATOR && previous != UIState.START_SCREEN) sfx.play("menu_close")
        }
        if (::lionMenu.isInitialized && state != UIState.HUD) lionMenu.hide()
        if (state == UIState.HUD) inSmithy = false
        // Menus freeze the battle behind them; only the HUD and dialogue run
        // it (and the creator, so the character there keeps breathing).
        setWorldPaused(state != UIState.HUD && state != UIState.DIALOGUE && state != UIState.CREATOR)
        runOnUiThread {
            if (state == UIState.SKILL_CATEGORIES && previous != state) refreshSkillWeb()
            if (state == UIState.FORTRESS_HQ && previous != state) {
                // The table opens on a station, its panel up and its icon in the beam.
                val open = hqStations.filter { hqStationOpen(it.id) }
                if (open.map { it.id } != hqShown) { hqShown = open.map { it.id }; holoTable.setStations(open); hqSelected = "" }
                if (hqSelected.isEmpty()) open.firstOrNull()?.let { selectHqStation(it.id) }
                refreshHqHeader()
            }
            inventoryView.visibility = if (state == UIState.INVENTORY) View.VISIBLE else View.GONE
            characterView.visibility = if (state == UIState.CHARACTER) View.VISIBLE else View.GONE
            forgeView.visibility = if (state == UIState.FORGE) View.VISIBLE else View.GONE
            shopView.visibility = if (state == UIState.SHOP) View.VISIBLE else View.GONE
            fortressHqView.visibility = if (state == UIState.FORTRESS_HQ) View.VISIBLE else View.GONE
            settlementView.visibility = View.GONE   // the old list; BuildingScreen has taken its place
            buildingScreen.view.visibility = if (state == UIState.SETTLEMENT) View.VISIBLE else View.GONE
            skillTreeView.visibility = if (state == UIState.SKILLS) View.VISIBLE else View.GONE
            dialogueView.visibility = if (state == UIState.DIALOGUE) View.VISIBLE else View.GONE
            startScreenView.visibility = if (state == UIState.START_SCREEN) View.VISIBLE else View.GONE
            creatorView.visibility = if (state == UIState.CREATOR) View.VISIBLE else View.GONE
            hudView.visibility = if (state == UIState.CREATOR) View.GONE else View.VISIBLE
            pauseView.visibility = if (state == UIState.PAUSED) View.VISIBLE else View.GONE
            deathView.visibility = if (state == UIState.DEATH) View.VISIBLE else View.GONE
            skillCategoriesView.visibility = if (state == UIState.SKILL_CATEGORIES) View.VISIBLE else View.GONE
            treeView.visibility = if (state == UIState.TREE_VIEW) View.VISIBLE else View.GONE
            subtreePickerView.visibility = if (state == UIState.SUBTREE_PICKER) View.VISIBLE else View.GONE
            enemyCards.view.visibility = if (state == UIState.ENEMY_CARDS) View.VISIBLE else View.GONE
            questJournal.view.visibility = if (state == UIState.JOURNAL) View.VISIBLE else View.GONE
            forgeScreen.view.visibility = if (state == UIState.FORGE_CRAFT) View.VISIBLE else View.GONE
            smithy.view.visibility = if (state == UIState.SMITHY) View.VISIBLE else View.GONE
            rankUp.view.visibility = if (state == UIState.RANK_UP) View.VISIBLE else View.GONE
            counter.view.visibility = if (state == UIState.COUNTER) View.VISIBLE else View.GONE
            dungeonScreen.view.visibility = if (state == UIState.DUNGEONS) View.VISIBLE else View.GONE
            if (state != UIState.BOARD) boardScreen.hide()
            boardScreen.view.visibility = if (state == UIState.BOARD) View.VISIBLE else View.GONE
            if (state != UIState.TERRITORY) territoryScreen.hide()
            territoryScreen.view.visibility = if (state == UIState.TERRITORY) View.VISIBLE else View.GONE
            if (state != UIState.RESEARCH) researchScreen.hide()
            researchScreen.view.visibility = if (state == UIState.RESEARCH) View.VISIBLE else View.GONE
            if (state != previous) animateMenuOpen(menuViewFor(state))
        }
    }

    private fun menuViewFor(state: UIState): View? = when (state) {
        UIState.INVENTORY -> inventoryView
        UIState.CHARACTER -> characterView
        UIState.FORGE -> forgeView
        UIState.SHOP -> shopView
        UIState.SMITHY -> smithy.view
        UIState.RANK_UP -> rankUp.view
        UIState.COUNTER -> counter.view
        UIState.DUNGEONS -> dungeonScreen.view
        UIState.BOARD -> boardScreen.view
        UIState.TERRITORY -> territoryScreen.view
        UIState.RESEARCH -> researchScreen.view
        UIState.FORTRESS_HQ -> fortressHqView
        UIState.SKILLS -> skillTreeView
        UIState.START_SCREEN -> startScreenView
        UIState.CREATOR -> creatorView
        UIState.PAUSED -> pauseView
        UIState.DEATH -> deathView
        UIState.SKILL_CATEGORIES -> skillCategoriesView
        UIState.TREE_VIEW -> treeView
        UIState.SUBTREE_PICKER -> subtreePickerView
        UIState.ENEMY_CARDS -> enemyCards.view
        UIState.JOURNAL -> questJournal.view
        UIState.FORGE_CRAFT -> forgeScreen.view
        else -> null
    }

    // "3D" open: the menu's backdrop fades in while its panels rise toward
    // the camera - scaling up from 92% with a slight tilt that settles flat,
    // each child a beat after the previous one.
    private fun animateMenuOpen(menu: View?) {
        if (menu == null) return
        menu.alpha = 0f
        menu.animate().alpha(1f).setDuration(160).start()
        val root = (menu as? android.view.ViewGroup)?.getChildAt(0) as? android.view.ViewGroup ?: return
        val interp = android.view.animation.DecelerateInterpolator(2f)
        for (i in 0 until root.childCount) {
            val child = root.getChildAt(i)
            child.cameraDistance = 9000f * resources.displayMetrics.density
            child.scaleX = 0.92f; child.scaleY = 0.92f
            child.rotationX = 14f
            child.translationY = 18f * resources.displayMetrics.density
            child.alpha = 0f
            child.animate().scaleX(1f).scaleY(1f).rotationX(0f).translationY(0f).alpha(1f)
                .setStartDelay(40L * i).setDuration(260).setInterpolator(interp).start()
        }
    }

    // --- Fortress HQ: Sanctum Prime's command table ---
    // One menu for the running of the war: the territory campaign and its
    // research, the dungeons, the daily board, rank, missions and the guild,
    // as stations round the holo projector (HoloTable.kt). Mines and Squad
    // are gone: the town's Mine Works and the territory troops do their work.

    private val hqStations = listOf(
        HoloTable.Station("territories", "Territories", R.drawable.hq_icon_territories),
        HoloTable.Station("research", "Research", R.drawable.hq_icon_research),
        HoloTable.Station("dungeons", "Dungeons", R.drawable.hq_icon_dungeons),
        HoloTable.Station("board", "Daily Board", R.drawable.hq_icon_board),
        HoloTable.Station("rank", "Rank", R.drawable.hq_icon_rank),
        HoloTable.Station("missions", "Missions", R.drawable.hq_icon_missions),
        HoloTable.Station("guild", "Guild", R.drawable.hq_icon_guild),
    )
    private var hqShown = listOf<String>()
    // A station is on the table once the story has brought it in (Tutorial.h's HudUnlock).
    private fun hqStationOpen(id: String) = when (id) {
        "rank" -> true
        "dungeons" -> has(HudUnlock.DUNGEONS)
        else -> has(HudUnlock.COMMAND)
    }
    private lateinit var holoTable: HoloTable
    private var hqDock = listOf<HoloTable.DockItem>()   // the player's own screens (setupUI fills it)
    private var hqSelected = ""
    // Where the screens the HQ opens go back to (the HQ, or wherever else they were opened from).
    private var boardBack = UIState.PAUSED
    private var modeBack = UIState.HUD

    private fun setupHQ() {
        fortressHqView.findViewById<Button>(R.id.btn_close_hq).setOnClickListener { switchUI(UIState.HUD) }
        val layer = fortressHqView.findViewById<FrameLayout>(R.id.hq_hotspots)
        holoTable = HoloTable(this) { id -> sfx.play("coin"); selectHqStation(id) }
        holoTable.setStations(hqStations)
        hqShown = hqStations.map { it.id }
        holoTable.setDock(hqDock)
        layer.addView(holoTable, FrameLayout.LayoutParams(-1, -1))
        // The whole table is shown in the space left of the station panel;
        // the stations follow the art.
        val art = fortressHqView.findViewById<ImageView>(R.id.hq_backdrop)
        art.scaleType = ImageView.ScaleType.MATRIX
        art.addOnLayoutChangeListener { v, l, tp, r, b, _, _, _, _ ->
            val w = (r - l).toFloat(); val h = (b - tp).toFloat()
            if (w <= 0f || h <= 0f) return@addOnLayoutChangeListener
            val dpx = resources.displayMetrics.density
            val area = w - 316f * dpx
            // Fill the height, centred in the space left of the panel (the room's sides may crop).
            val scale = maxOf(h / HoloTable.ART_H, area / HoloTable.ART_W * 0.92f)
            val ox = (area - HoloTable.ART_W * scale) / 2f
            val oy = (h - HoloTable.ART_H * scale) / 2f + 18f * dpx
            v.post {
                art.imageMatrix = android.graphics.Matrix().apply { setScale(scale, scale); postTranslate(ox, oy) }
                holoTable.setArt(scale, ox, oy, area)
            }
        }
    }

    // The station texts predate the panel: drop their "--- TITLE ---" lines
    // (the panel has a title) and "[TAP TO ...]" prompts (it has a button).
    private fun hqText(raw: String) = raw.lines()
        .filterNot { it.trim().startsWith("---") || it.trim().startsWith("[TAP") }
        .joinToString("\n").trim()

    private fun refreshHqHeader() {
        fortressHqView.findViewById<TextView>(R.id.hq_gold).text = "Gold: ${getPlayerGold()}"
        if (hqSelected.isNotEmpty()) selectHqStation(hqSelected)
    }

    private fun selectHqStation(id: String) {
        val st = hqStations.firstOrNull { it.id == id } ?: return
        if (hqSelected != id) holoTable.select(id)
        hqSelected = id
        val panel = fortressHqView.findViewById<View>(R.id.hq_panel)
        fortressHqView.findViewById<View>(R.id.hq_hint).visibility = View.GONE
        if (panel.visibility != View.VISIBLE) {
            panel.visibility = View.VISIBLE
            panel.translationX = 60f * resources.displayMetrics.density
            panel.alpha = 0f
            panel.animate().translationX(0f).alpha(1f).setDuration(220).start()
        }
        panel.findViewById<TextView>(R.id.hq_panel_title).text = st.title.uppercase()
        val content = panel.findViewById<TextView>(R.id.text_hq_content)
        val action = panel.findViewById<Button>(R.id.hq_action)
        fun act(label: String?, run: (() -> Unit)?) {
            action.visibility = if (label == null) View.GONE else View.VISIBLE
            action.text = label ?: ""
            action.setOnClickListener { run?.invoke(); if (currentUIState == UIState.FORTRESS_HQ) refreshHqHeader() }
        }
        when (id) {
            "territories" -> {
                content.text = "The campaign map: every territory of the season, who holds it, and what is known of it.\n\nScout, pledge, hire troops and take ground from the Broker, then hold it against his counterattacks. The two strength counters show where the war stands."
                act("OPEN THE MAP") { modeBack = UIState.FORTRESS_HQ; territoryScreen.show(); switchUI(UIState.TERRITORY) }
            }
            "research" -> {
                content.text = "The Research Hall's studies: the Forge, Casting and the network.\n\nEach study takes gold and real time, and its researchers draw a daily wage. Unpaid, they stop and keep their progress."
                act("OPEN THE HALL") { modeBack = UIState.FORTRESS_HQ; researchScreen.show(); switchUI(UIState.RESEARCH) }
            }
            "dungeons" -> {
                content.text = "Each act's dungeon, ten stages deep. Clear a stage to open the next; stage 5 ends with its captain, stage 10 with its boss. Clear all ten for Hard.\n\nStars for clearing, for never dropping below half health, and for beating par." +
                    if (isRankTrialUnlocked()) "\n\nYour order has called you to trial: stages back to back until you reach the score your rank demands." else ""
                act("OPEN DUNGEONS") { openDungeons(UIState.FORTRESS_HQ) }
            }
            "board" -> {
                content.text = "The daily and weekly tasks, and the chests they fill.\n\nCome back day after day for a streak and better chests."
                act("OPEN THE BOARD") { boardBack = UIState.FORTRESS_HQ; boardScreen.show(); switchUI(UIState.BOARD) }
            }
            "guild" -> {
                val guildName = getGuildName()
                if (guildName.isEmpty()) {
                    content.text = "You stand with no guild.\n\nGuilds share research, raid together and lend their members standing in the Order."
                    act("JOIN A GUILD") { joinTestGuild() }
                } else {
                    content.text = "Guild: $guildName\nYour title: ${getGuildTitle()}\n\nLeader: +5% all stats\nWarrior: +3% attack and defence\nAdmin: +20% passive income\n\nResearch, raids and the battle royale open as the guild grows."
                    act(null, null)
                }
            }
            "missions" -> { content.text = hqText(getMissionsInfoText()); act("DISPATCH MISSION") { dispatchFirstMission() } }
            "rank" -> { content.text = hqText(getRankInfoText()); act("QUARTERMASTER") { showShop(0) } }
        }
    }

    // --- The player's settlement (docs/SETTLEMENT.md) ------------------------
    // The settlement is a place. The HQ's SETTLEMENT button takes the player
    // there; they build by walking up to a plot and tapping the HUD button
    // named for it, which opens that one building's work. The rows come
    // straight from native getSettlementRows(plot):
    // "action|arg|title|body|button|enabled", and a row's button sends its
    // action back through settlementAction(). The screen refreshes once a
    // second while open so build timers count down live.

    private val settlementHandler = android.os.Handler(android.os.Looper.getMainLooper())
    private val settlementRowViews = ArrayList<Triple<TextView, Button, Button>>()   // text, button, second button
    private var settlementPlot = -1

    private fun setupSettlement() {
        settlementView.findViewById<Button>(R.id.btn_close_settlement).setOnClickListener { switchUI(UIState.HUD) }
        settlementHandler.post(object : Runnable {
            override fun run() {
                if (currentUIState == UIState.SETTLEMENT) buildingScreen.refresh()
                settlementHandler.postDelayed(this, 1000)
            }
        })
        settlementHandler.post(object : Runnable {
            override fun run() {
                if (isEngineReady()) syncTownView()
                settlementHandler.postDelayed(this, 300)
            }
        })
    }

    // The town view (docs/SETTLEMENT.md, "The town view"): the settlement from above to
    // build in, Caesar III style (flat, on the diagonal, ROTATE turns it). TOWN VIEW goes up, WALK comes back down to third
    // person. In the view the stick is hidden (drag pans, pinch zooms) and a tapped plot
    // opens its building, the same screen the plot button opens on foot.
    private var townViewButton: Button? = null
    private var townTurnButton: Button? = null
    private var townViewOn = false

    private fun syncTownView() {
        if (!::hudView.isInitialized) return
        val hud = hudView as? RelativeLayout ?: return
        val btn = townViewButton ?: Button(this).also { b ->
            b.text = "TOWN VIEW"
            b.textSize = 13f
            b.setTextColor(0xFFF3E6C4.toInt())
            b.setBackgroundResource(R.drawable.tab_inactive)   // the kit's steel tab, pressed darker
            b.setPadding(dp(14), dp(4), dp(14), dp(4))
            b.minHeight = 0; b.minimumHeight = dp(36)
            b.setOnClickListener { setTownViewShown(!townViewOn) }
            // ROTATE beside it while up: a quarter turn, Caesar III's corner-on view from the next side.
            val turn = Button(this).also { t ->
                t.text = "ROTATE"
                t.textSize = 13f
                t.setTextColor(0xFFF3E6C4.toInt())
                t.setBackgroundResource(R.drawable.tab_inactive)
                t.setPadding(dp(14), dp(4), dp(14), dp(4))
                t.minHeight = 0; t.minimumHeight = dp(36)
                t.visibility = View.GONE
                t.setOnClickListener { if (::sfx.isInitialized) sfx.play("blip"); turnTownView(1) }
            }
            val row = LinearLayout(this).apply {
                orientation = LinearLayout.HORIZONTAL
                addView(b)
                addView(turn, LinearLayout.LayoutParams(-2, -2).apply { leftMargin = dp(10) })
            }
            hud.addView(row, RelativeLayout.LayoutParams(-2, -2).apply {
                addRule(RelativeLayout.CENTER_HORIZONTAL); addRule(RelativeLayout.ALIGN_PARENT_TOP)
                topMargin = dp(8)
            })
            townViewButton = b
            townTurnButton = turn
        }
        val can = currentUIState == UIState.HUD && !isMapFullscreen && townViewAvailable()
        // Asked for from a menu while away: on once the trip has brought you onto the town's ground.
        if (townViewPending && can) { townViewPending = false; setTownViewShown(true) }
        else if (townViewPending && android.os.SystemClock.uptimeMillis() > townViewPendingUntil) townViewPending = false
        if (!townViewAvailable() && townViewOn) setTownViewShown(false)   // a fight, a scene, or walked off the ground
        if (townViewOn) hideFightControls(true)   // (other code shows them again as unlocks and spells change)
        btn.visibility = if (can || (townViewOn && currentUIState == UIState.HUD)) View.VISIBLE else View.GONE
        townTurnButton?.visibility = if (townViewOn && currentUIState == UIState.HUD) View.VISIBLE else View.GONE
        if (townViewOn) {
            val plot = takeTownPick()
            if (plot >= 0 && currentUIState == UIState.HUD) {
                if (::sfx.isInitialized) sfx.play("blip")
                settlementPlot = plot
                buildingScreen.show(plot)
                switchUI(UIState.SETTLEMENT)
            }
        }
    }

    private fun setTownViewShown(on: Boolean) {
        val was = townViewOn
        townViewOn = on
        setTownView(on)
        townViewButton?.text = if (on) "WALK" else "TOWN VIEW"
        if (::hudView.isInitialized) hudView.findViewById<View>(R.id.joystick_outer)?.visibility = if (on) View.INVISIBLE else View.VISIBLE
        if (on != was) {
            hideFightControls(on)
            if (on) UiKit.toast(this, "Town view: tap a plot to build or upgrade. Drag to look round, pinch to zoom, ROTATE to see it from another side. WALK to go back down.", false)
        }
    }

    // From above, the town is a building screen, not a fight: the fighting controls (spells, attack and BUILD,
    // dodge, roll, ultimates, target, quest row) step aside, and come back as they were on WALK.
    private val hiddenForTown = HashMap<Int, Int>()
    private val fightControls = intArrayOf(R.id.btn_main_attack, R.id.btn_spell_1, R.id.btn_spell_2, R.id.btn_spell_3, R.id.btn_spell_4,
        R.id.btn_dodge, R.id.btn_roll, R.id.btn_ult_1, R.id.btn_ult_2, R.id.btn_switch_target, R.id.btn_guard, R.id.btn_heal, R.id.quest_row)
    private fun hideFightControls(hide: Boolean) {
        if (!::hudView.isInitialized) return
        for (id in fightControls) {
            val v = hudView.findViewById<View>(id) ?: continue
            if (hide) {
                if (v.visibility != View.GONE || !hiddenForTown.containsKey(id)) { if (!hiddenForTown.containsKey(id)) hiddenForTown[id] = v.visibility; v.visibility = View.GONE }
            } else hiddenForTown[id]?.let { v.visibility = it }
        }
        if (::ultMeter.isInitialized) ultMeter.visibility = if (hide) View.INVISIBLE else View.VISIBLE
        if (!hide) hiddenForTown.clear()
    }

    // TOWN VIEW from a menu (the lion's, the HQ's SETTLEMENT): straight up if you're on the town's ground,
    // otherwise off there first (the same trip as SETTLEMENT), and up once you've arrived.
    private var townViewPending = false
    private var townViewPendingUntil = 0L
    private fun openTownView() {
        if (townViewAvailable()) { switchUI(UIState.HUD); setTownViewShown(true); return }
        val why = travelToSettlement()
        if (why.isNotEmpty()) { UiKit.toast(this, why, true); return }
        switchUI(UIState.HUD)
        townViewPending = true
        townViewPendingUntil = android.os.SystemClock.uptimeMillis() + 15000
    }

    // The HUD's plot button: the work to do at the plot the player stands by.
    private fun useNearbyTownPlot() {
        val plot = nearbyTownPlot()
        if (plot < 0) return
        settlementPlot = plot
        buildingScreen.show(plot)
        switchUI(UIState.SETTLEMENT)
    }

    // SettlementAction::TOWN_USE: a finished building's own screen.
    private fun useTownBuilding(building: Int) {
        when (building) {
            4 -> openSmithy()       // BuildingType::BLACKSMITH
            5 -> { counterBack = UIState.SETTLEMENT; counter.show(); switchUI(UIState.COUNTER) }   // BuildingType::TRADER_HUT: the same counter as the smithy's
            7 -> settlementAction(6, building)   // the building screen says so
            10 -> { sfx.play("tap"); collarRoom.show() }   // BuildingType::COLLAR_WALL: the Collar Room, a room of the Hall
        }
    }

    private fun refreshSettlementUI() {
        settlementView.findViewById<TextView>(R.id.text_settlement_title).text = getSettlementTitle(settlementPlot)
        settlementView.findViewById<TextView>(R.id.text_settlement_summary).text = getSettlementSummary(settlementPlot)
        val rows = getSettlementRows(settlementPlot) ?: emptyArray()
        val container = settlementView.findViewById<LinearLayout>(R.id.settlement_rows)

        // Rebuild the row views only when the number of rows changes; otherwise
        // update them in place so a tap isn't lost to a view being replaced.
        if (settlementRowViews.size != rows.size) {
            container.removeAllViews()
            settlementRowViews.clear()
            val dp = resources.displayMetrics.density
            for (i in rows.indices) {
                val row = LinearLayout(this).apply {
                    orientation = LinearLayout.HORIZONTAL
                    gravity = android.view.Gravity.CENTER_VERTICAL
                    setBackgroundResource(R.drawable.hq_panel_card)
                    setPadding((12 * dp).toInt(), (10 * dp).toInt(), (12 * dp).toInt(), (10 * dp).toInt())
                    layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, LinearLayout.LayoutParams.WRAP_CONTENT)
                        .apply { bottomMargin = (8 * dp).toInt() }
                }
                val text = TextView(this).apply {
                    setTextColor(getColor(R.color.hq_text))
                    textSize = 13f
                    layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, 1f)
                }
                val button = Button(this).apply {
                    setBackgroundResource(R.drawable.hq_button)
                    setTextColor(getColor(R.color.hq_text))
                    textSize = 12f
                    layoutParams = LinearLayout.LayoutParams((104 * dp).toInt(), LinearLayout.LayoutParams.WRAP_CONTENT)
                        .apply { marginStart = (8 * dp).toInt() }
                }
                // A second button for rows that have one (the Hall's labour rows: - 1 / + 1).
                val button2 = Button(this).apply {
                    setBackgroundResource(R.drawable.hq_button)
                    setTextColor(getColor(R.color.hq_text))
                    textSize = 12f
                    visibility = View.GONE
                    layoutParams = LinearLayout.LayoutParams((64 * dp).toInt(), LinearLayout.LayoutParams.WRAP_CONTENT)
                        .apply { marginStart = (8 * dp).toInt() }
                }
                row.addView(text)
                row.addView(button2)
                row.addView(button)
                container.addView(row)
                settlementRowViews.add(Triple(text, button, button2))
            }
        }

        for (i in rows.indices) {
            val parts = rows[i].split("|")
            if (parts.size < 6) continue
            val (text, button, button2) = settlementRowViews[i]
            val title = parts[2]
            val full = android.text.SpannableString(if (parts[3].isEmpty()) title else title + "\n" + parts[3])
            full.setSpan(android.text.style.StyleSpan(android.graphics.Typeface.BOLD), 0, title.length, 0)
            text.text = full
            button.text = parts[4]
            button.visibility = if (parts[4].isEmpty()) View.INVISIBLE else View.VISIBLE
            button.isEnabled = parts[5] == "1"
            button.alpha = if (parts[5] == "1") 1f else 0.4f
            val action = parts[0].toIntOrNull() ?: continue
            val arg = parts[1].toIntOrNull() ?: continue
            button.setOnClickListener {
                if (action == 6) useTownBuilding(arg)   // TOWN_USE: the forge, the market, the healer
                else {
                    val done = settlementAction(action, arg)
                    if (done && action == 0) switchUI(UIState.HUD)   // TOWN_FOUND: back out to watch the Hall go up
                    else refreshSettlementUI()
                }
            }
            // "|button2|enabled2|arg2": the same action with another argument.
            val label2 = parts.getOrNull(6) ?: ""
            val arg2 = parts.getOrNull(8)?.toIntOrNull()
            button2.visibility = if (label2.isEmpty() || arg2 == null) View.GONE else View.VISIBLE
            if (label2.isNotEmpty() && arg2 != null) {
                button2.text = label2
                button2.isEnabled = parts.getOrNull(7) == "1"
                button2.alpha = if (button2.isEnabled) 1f else 0.4f
                button2.setOnClickListener {
                    settlementAction(action, arg2)
                    refreshSettlementUI()
                }
            }
        }
    }

    // 0 = your order's quartermaster, 1 = the market (ShopSystem.h's ShopKind).
    private var shopKind = 0

    private fun setupShop() {
        shopView.findViewById<Button>(R.id.btn_close_shop).setOnClickListener { leaveForge() }   // back to the smithy if that's where the counter is

        val list = shopView.findViewById<ListView>(R.id.shop_item_list)
        val details = shopView.findViewById<TextView>(R.id.shop_item_details)

        list.setOnItemClickListener { _, _, position, _ ->
            val items = getShopItems(shopKind) ?: emptyArray()
            if (position < items.size) {
                val f = items[position].split("|")
                details.text = "${f[0]}\n${f[1]} gold - ${f.getOrElse(3) { "" }.replace("\n", " ")}"
            }
        }

        shopView.findViewById<Button>(R.id.btn_buy_item).setOnClickListener {
            val selected = list.checkedItemPosition
            if (selected >= 0) {
                when (buyShopItem(shopKind, selected)) {
                    0 -> {
                        UiKit.toast(this, "Item Purchased!")
                        refreshShopUI()
                        details.text = "Select an item to see details"
                    }
                    1 -> UiKit.toast(this, "Not enough gold!")
                    2 -> UiKit.toast(this, "Your rank is too low for that yet")
                }
            }
        }

        shopView.findViewById<Button>(R.id.btn_shop_tab_qm).setOnClickListener { showShop(0) }
        shopView.findViewById<Button>(R.id.btn_shop_tab_market).setOnClickListener { showShop(1) }

        refreshShopUI()
    }

    private fun showShop(kind: Int) {
        shopKind = kind
        shopView.findViewById<TextView>(R.id.shop_item_details).text = "Select an item to see details"
        refreshShopUI()
        switchUI(UIState.SHOP)
    }

    private fun refreshShopUI() {
        val rows = getShopItems(shopKind) ?: emptyArray()
        // "name|price|locked|description" -> one line each; locked rows are next rank's preview.
        val items = rows.map { it.split("|") }
        val list = shopView.findViewById<ListView>(R.id.shop_item_list)
        // Each row a textured box (UiKit.KitRow) that lights when tapped - CHOICE_MODE_SINGLE checks it -
        // with the steel padlock before a locked one (next rank's preview) and its price in gold after.
        list.adapter = object : ArrayAdapter<List<String>>(this, 0, items) {
            override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View {
                val row = (convertView as? UiKit.KitRow) ?: UiKit.KitRow(context, false).apply {
                    layoutParams = android.widget.AbsListView.LayoutParams(-1, -2)
                    icon.setImageResource(R.drawable.act_locked)
                    right.visibility = View.VISIBLE
                }
                val f = getItem(position) ?: emptyList()
                val locked = f.getOrNull(2) == "1"
                row.icon.visibility = if (locked) View.VISIBLE else View.GONE
                row.label.text = f.getOrNull(0) ?: ""
                row.right.text = "${f.getOrNull(1) ?: ""}g"
                row.contentDescription = (if (locked) "Locked: " else "") + "${f.getOrNull(0)}, ${f.getOrNull(1)} gold"
                return row
            }
        }
        list.choiceMode = ListView.CHOICE_MODE_SINGLE

        shopView.findViewById<TextView>(R.id.text_shop_gold).text = "Gold: ${getPlayerGold()}"
        shopView.findViewById<TextView>(R.id.merchant_name).text = getShopHeader(shopKind)
        val qm = shopView.findViewById<Button>(R.id.btn_shop_tab_qm)
        val market = shopView.findViewById<Button>(R.id.btn_shop_tab_market)
        qm.setBackgroundResource(if (shopKind == 0) R.drawable.pause_row_button_primary else R.drawable.pause_row_button)
        market.setBackgroundResource(if (shopKind == 1) R.drawable.pause_row_button_primary else R.drawable.pause_row_button)
        qm.setTextColor(getColor(if (shopKind == 0) R.color.rifts_gold else R.color.rifts_text))
        market.setTextColor(getColor(if (shopKind == 1) R.color.rifts_gold else R.color.rifts_text))
    }

    private fun setupSkillTree() {
        skillTreeView.findViewById<Button>(R.id.btn_close_skills).setOnClickListener { switchUI(UIState.HUD) }
        skillTreeView.findViewById<Button>(R.id.btn_skills_tab_stats).setOnClickListener {
            refreshCharacterSheet()
            switchUI(UIState.CHARACTER)
        }
        skillTreeView.findViewById<Button>(R.id.btn_skills_tab_inventory).setOnClickListener {
            updateInventoryUI()
            switchUI(UIState.INVENTORY)
        }
        refreshSkillTree()
    }

    private fun refreshSkillTree() {
        skillTreeView.findViewById<TextView>(R.id.text_skill_header).text = getSkillTreeHeaderText()

        val skillsRaw = getSkillsInfo() ?: emptyArray()
        val list = skillTreeView.findViewById<ListView>(R.id.skill_list)
        val scrollPosition = list.firstVisiblePosition
        val scrollOffset = list.getChildAt(0)?.top ?: 0
        list.adapter = object : ArrayAdapter<String>(this, android.R.layout.simple_list_item_1, skillsRaw) {
            override fun getView(position: Int, convertView: View?, parent: android.view.ViewGroup): View {
                val view = convertView ?: layoutInflater.inflate(R.layout.skill_row, parent, false)
                val parts = skillsRaw[position].split("|")
                val name = parts.getOrElse(0) { "" }
                val points = parts.getOrElse(1) { "0" }
                val limit = parts.getOrElse(2) { "0" }
                val mastered = points.toIntOrNull() != null && points == limit && limit != "0"

                view.findViewById<TextView>(R.id.skill_row_name).text = name
                view.findViewById<TextView>(R.id.skill_row_points).text = "$points/$limit"
                val badge = view.findViewById<TextView>(R.id.skill_row_badge)
                badge.text = points
                badge.setBackgroundResource(if (mastered) R.drawable.skill_rank_badge_mastered else R.drawable.skill_rank_badge)
                view.findViewById<Button>(R.id.skill_row_invest).setOnClickListener {
                    investSkillPoint(name)
                    refreshSkillTree()
                }

                return view
            }
        }
        list.setSelectionFromTop(scrollPosition, scrollOffset)
    }

    // Which tree tree_view_ui.xml is currently showing, so refreshTreeView()
    // (called again after every invest click) knows what to re-fetch.
    private var currentTreeId = ""

    private val weaponSkills = listOf("One-Handed" to "One-Handed", "Two-Handed" to "Two-Handed", "Ranged" to "Ranged", "Shield" to "Shield")
    private val utilitySkills = listOf(
        "Smithing" to "Smithing", "Mining" to "Mining", "Herbalism" to "Herbalism", "Lock picking" to "Lock picking", "Sneak" to "Sneak",
        "Cartographer" to "Cartographer", "Appraisal" to "Appraisal", "Athleticism" to "Athleticism",
        "Transfiguration" to "Transfiguration", "Support" to "Support", "Summoning" to "Summoning",
        "Enchanting" to "Enchanting", "Alteration" to "Alteration"
    )

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    // --- Skill web (replaces the category tiles; see SkillWebView) ---

    private val elementTrees = listOf("Fire" to "#E8572A", "Water" to "#3A8EE6", "Wind" to "#7FD1B9", "Earth" to "#B08A5A")

    // --- The title tree (TitleTreeView, TitleTree.h): the skill screen's default view ---

    private var titleMode = true
    private var titlePick: Pair<Int, Int>? = null     // the placeholder being chosen for: (circle, slot); circle -1 = the first
    private var titleSide = false                    // the side panel is open (a placeholder or a circle was tapped)
    private var titleMsg = ""
    private data class TitleFamily(val id: String, val name: String, val cat: Int, val at: Int)
    private var titleFamilies: List<TitleFamily> = emptyList()
    private var titleWorn = -1

    private fun titleTreeView() = skillCategoriesView.findViewById<TitleTreeView>(R.id.title_tree)

    private fun setTitleMode(on: Boolean) {
        titleMode = on
        val v = skillCategoriesView
        val vis = { show: Boolean -> if (show) View.VISIBLE else View.GONE }
        v.findViewById<View>(R.id.title_tree).visibility = vis(on)
        v.findViewById<View>(R.id.title_tree_panel).visibility = vis(on)
        v.findViewById<View>(R.id.title_tree_earned).visibility = vis(on)
        v.findViewById<View>(R.id.skill_web).visibility = vis(!on)
        v.findViewById<View>(R.id.text_web_hint).visibility = vis(!on)
        if (on) v.findViewById<View>(R.id.skill_web_card).visibility = View.GONE
        else v.findViewById<View>(R.id.title_tree_side).visibility = View.GONE
        v.findViewById<Button>(R.id.btn_skill_view_toggle).text = if (on) "ALL SKILLS" else "TITLES"
        v.findViewById<TextView>(R.id.text_web_title).text = if (on) "TITLES" else "SKILL WEB"
        refreshSkillWeb()
    }

    private fun setupTitleTree() {
        val tree = titleTreeView()
        tree.onPlaceholder = { circle, slot ->
            titlePick = Pair(circle, slot); titleSide = true; titleMsg = ""
            tree.picked = titlePick
            refreshTitleTree()
        }
        tree.onCircle = { _ -> titlePick = null; titleSide = true; titleMsg = ""; refreshTitleTree() }
        skillCategoriesView.findViewById<Button>(R.id.btn_skill_view_toggle).setOnClickListener { setTitleMode(!titleMode) }
    }

    private fun refreshTitleTree(bloom: Int = -1) {
        val tree = titleTreeView()
        val rows = (getTitleTree() ?: emptyArray()).map { it.split("|") }
        val circles = mutableListOf<TitleTreeView.Circle>()
        val nextRank = HashMap<Int, String>()
        val rankBoost = HashMap<Int, Int>()
        var points = 0
        var worn = -1
        val earned = mutableListOf<String>()
        val fams = mutableListOf<TitleFamily>()
        for (r in rows) when (r[0]) {
            "S" -> { points = r.getOrNull(1)?.toIntOrNull() ?: 0; worn = r.getOrNull(2)?.toIntOrNull() ?: -1 }
            "C" -> if (r.size >= 13) {
                val i = r[1].toInt()
                circles.add(TitleTreeView.Circle(i, r[2], r[3].toInt(), r[4].toInt(), r[5].toFloat(), r[6].toFloat(), r[7].toFloat(),
                    r[8], r[9], r[10].toInt(), r[11].toInt(), r[12] == "1"))
                nextRank[i] = r.getOrNull(13) ?: ""
                rankBoost[i] = r.getOrNull(14)?.toIntOrNull() ?: 0
            }
            "T" -> if (r.size >= 10) circles.getOrNull(r[1].toInt())?.slots?.add(TitleTreeView.Slot(r[2].toInt(), r[3], r[4],
                r[5].toInt(), r[6].toInt(), r[7], r[8].toInt(), r[9] == "1"))
            "F" -> if (r.size >= 5) fams.add(TitleFamily(r[1], r[2], r[3].toInt(), r[4].toInt()))
            "E" -> earned.add(r.getOrNull(1) ?: "")
        }
        titleFamilies = fams
        if (tree.active < 0 && circles.isNotEmpty()) tree.active = circles.size - 1
        tree.setData(circles)
        if (bloom >= 0) { tree.refit(); tree.manifest(bloom) }
        val v = skillCategoriesView
        val active = circles.getOrNull(tree.active)
        val titleView = v.findViewById<TextView>(R.id.title_tree_title)
        titleView.text = (active?.title?.replaceFirstChar { it.uppercase() } ?: "Choose your first skill") +
            (if (active != null && active.index == worn) "  (worn)" else "")
        if (bloom >= 0) titleView.animate().scaleX(1.12f).scaleY(1.12f).setDuration(260).withEndAction {
            titleView.animate().scaleX(1f).scaleY(1f).setDuration(320).start() }.start()
        val boost = active?.let { rankBoost[it.index] } ?: 0
        val boostLine = when {
            active == null || boost <= 0 -> ""
            active.index == worn -> "Worn: its three skills +$boost%\n"
            else -> "Wear it for its three skills +$boost%\n"
        }
        v.findViewById<TextView>(R.id.title_tree_need).text = boostLine + when {
            active == null -> "Magic, weapons or utility: tap one to choose your first skill"
            nextRank[active.index].isNullOrEmpty() -> "The highest rank"
            else -> {
                val short = active.slots.filter { it.need >= 0 && it.have < it.need }
                "To reach ${nextRank[active.index]}: " + short.joinToString(", ") { "${it.label} ${it.have}/${it.need}" }
            }
        }
        v.findViewById<TextView>(R.id.title_tree_msg).text = titleMsg
        v.findViewById<TextView>(R.id.text_web_points).text = "$points skill point" + (if (points == 1) "" else "s")
        v.findViewById<TextView>(R.id.title_tree_earned).text = if (earned.isEmpty()) "" else "Titles earned: " + earned.joinToString(" · ")
        titleWorn = worn
        buildTitleSide(circles, active)
    }

    private fun titleButton(label: String, onClick: () -> Unit) = Button(this).apply {
        text = label; isAllCaps = false; textSize = 12f
        setTextColor(androidx.core.content.ContextCompat.getColor(this@MainActivity, R.color.rifts_text))
        setBackgroundResource(R.drawable.pause_row_button)
        minHeight = dp(36); minimumHeight = dp(36); setPadding(dp(10), 0, dp(10), 0)
        setOnClickListener { onClick() }
    }

    private fun titleLabel(text: String) = TextView(this).apply {
        this.text = text; textSize = 11f
        setTextColor(androidx.core.content.ContextCompat.getColor(this@MainActivity, R.color.rifts_text_dim))
        setPadding(0, dp(6), 0, dp(2))
    }

    // Buttons three to a row.
    private fun titleButtons(box: LinearLayout, buttons: List<Button>) {
        for (chunk in buttons.chunked(3)) {
            val row = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
            for (b in chunk) row.addView(b, LinearLayout.LayoutParams(0, dp(38), 1f).apply { setMargins(dp(2), dp(2), dp(2), dp(2)) })
            repeat(3 - chunk.size) { row.addView(View(this), LinearLayout.LayoutParams(0, dp(38), 1f)) }
            box.addView(row)
        }
    }

    private fun buildTitleSide(circles: List<TitleTreeView.Circle>, active: TitleTreeView.Circle?) {
        val side = skillCategoriesView.findViewById<View>(R.id.title_tree_side)
        val box = skillCategoriesView.findViewById<LinearLayout>(R.id.title_tree_rows)
        box.removeAllViews()
        side.visibility = if (titleMode && titleSide) View.VISIBLE else View.GONE
        if (!titleSide) return
        val pick = titlePick
        val catNames = TitleTreeView.CAT_NAME
        if (pick != null && pick.first < 0) {
            box.addView(titleLabel("Choose your first ${catNames[pick.second].lowercase()} skill"))
            titleButtons(box, titleFamilies.filter { it.cat == pick.second }.map { f -> titleButton(f.name) { chooseTitleFamily(f) } })
        } else if (pick != null) {
            val c = circles.getOrNull(pick.first)
            val s = c?.slots?.firstOrNull { it.index == pick.second }
            if (c != null && s != null) {
                box.addView(titleLabel("Keep your title: ${c.title}"))
                val what = if (s.next.isEmpty()) "${s.label} (full, or waits on the skill before)" else (if (s.have > 0) "Train " else "Learn ") + s.label
                titleButtons(box, listOf(titleButton(what) { trainTitle(c.index, s.index) }))
                if (s.branched) box.addView(titleLabel("A branch already grows from this placeholder."))
                else for (k in 0..2) {
                    val fs = titleFamilies.filter { it.cat == k && it.id != c.fam }
                    if (fs.isEmpty()) continue
                    box.addView(titleLabel("Grow a new branch: ${catNames[k].lowercase()}"))
                    titleButtons(box, fs.map { f -> titleButton(f.name + if (f.at >= 0) " (on tree)" else "") { chooseTitleFamily(f) } })
                }
            }
        }
        if (active != null) {
            box.addView(titleLabel(if (active.hasChild) "Titles grow from ${active.name}: unlearn those first" else "Unlearn ${active.name}: its points back, less one"))
            titleButtons(box, listOf(titleButton(if (active.index == titleWorn) "Take off" else "Wear this title") {
                    titleMsg = titleWear(active.index).split("|", limit = 2).getOrElse(1) { "" }; refreshTitleTree() },
                titleButton("Unlearn this title") { unlearnTitle(active.index) },
                titleButton("Close") { titleSide = false; titlePick = null; titleTreeView().picked = null; titleMsg = ""; refreshTitleTree() }))
        }
    }

    private fun chooseTitleFamily(f: TitleFamily) {
        val tree = titleTreeView()
        val pick = titlePick ?: return
        if (f.at >= 0) {   // already on the tree: there, not twice
            tree.active = f.at; titlePick = null; tree.picked = null
            titleMsg = "${f.name} is already on your tree, on this branch."
            refreshTitleTree(f.at)
            return
        }
        val parent = pick.first
        val spot = tree.place(parent, pick.second)
        if (spot == null) { titleMsg = "No room to grow from this placeholder. Try another one."; refreshTitleTree(); return }
        val res = titleAdd(f.id, parent, if (parent < 0) 0 else pick.second, spot.first, spot.second, spot.third).split("|", limit = 3)
        titleMsg = res.getOrElse(2) { "" }
        when (res[0]) {
            "ok" -> { val i = res[1].toInt(); tree.active = i; titlePick = null; tree.picked = null; refreshTitleTree(i) }
            "jump" -> { tree.active = res[1].toInt(); titlePick = null; tree.picked = null; refreshTitleTree(res[1].toInt()) }
            else -> refreshTitleTree()
        }
    }

    private fun trainTitle(circle: Int, slot: Int) {
        val res = titleTrain(circle, slot).split("|", limit = 3)
        titleMsg = res.getOrElse(2) { "" }
        refreshTitleTree(if (res[0] == "ok" && res.getOrNull(1) == "1") circle else -1)
    }

    private fun unlearnTitle(circle: Int) {
        val res = titleUnlearn(circle).split("|", limit = 3)
        titleMsg = res.getOrElse(2) { "" }
        if (res[0] == "ok") {
            val tree = titleTreeView()
            tree.active = res[1].toIntOrNull() ?: -1
            titlePick = null; tree.picked = null; titleSide = tree.active >= 0
            refreshTitleTree(); tree.refit()
        } else refreshTitleTree()
    }

    private fun setupSkillCategories() {
        setupTitleTree()
        val web = skillCategoriesView.findViewById<SkillWebView>(R.id.skill_web)
        skillCategoriesView.findViewById<Button>(R.id.btn_close_skill_web).setOnClickListener { switchUI(UIState.HUD) }
        skillCategoriesView.findViewById<Button>(R.id.btn_skill_web_list).setOnClickListener {
            refreshSkillTree()
            switchUI(UIState.SKILLS)
        }
        web.onNodeSelected = { node -> showSkillCard(node) }
        skillCategoriesView.findViewById<Button>(R.id.card_refund).setOnClickListener {
            val node = web.selected ?: return@setOnClickListener
            if (!refundSkillPoint(node.name)) UiKit.toast(this, "Only points spent since your last commit can be taken back" +
                (if (draftCount(node.name) > 0) " - and not while a later skill stands on this one" else ""))
            refreshSkillWeb()
        }
        skillCategoriesView.findViewById<Button>(R.id.btn_web_commit).setOnClickListener { commitPoints(); refreshSkillWeb() }
        skillCategoriesView.findViewById<Button>(R.id.card_freexp).setOnClickListener {
            val node = web.selected ?: return@setOnClickListener
            if (!spendFreeXp(node.name)) UiKit.toast(this, "No free XP to pour in, or this skill can't take it yet")
            refreshSkillWeb()
        }
        skillCategoriesView.findViewById<Button>(R.id.card_invest).setOnClickListener {
            val node = web.selected ?: return@setOnClickListener
            investSkillPoint(node.name)
            refreshSkillWeb()
        }
        // A first-level spell on the attack button's tap; tapped again, the weapon is back.
        skillCategoriesView.findViewById<Button>(R.id.card_slot_quick).setOnClickListener {
            val node = web.selected ?: return@setOnClickListener
            val off = getQuickChoice() == node.name
            if (setQuickSpell(if (off) "" else node.name)) {
                UiKit.toast(this, when {
                    off -> "Quick attack: your weapon. Equip one from your pack"
                    getQuickSpell() != node.name && magicNote().isNotEmpty() -> "${node.name} set as your quick attack - ${magicNote()}"
                    else -> "Tap: ${node.name}. Empty hands or a mage's staff only"
                })
                showSkillCard(node)
            } else UiKit.toast(this, if (draftCount(node.name) > 0) "Commit your points first" else "${node.name} isn't learned yet")
        }
        val slotIds = listOf(R.id.card_slot_1, R.id.card_slot_2, R.id.card_slot_3, R.id.card_slot_4, R.id.card_slot_5, R.id.card_slot_6)
        for ((i, id) in slotIds.withIndex()) {
            skillCategoriesView.findViewById<Button>(id).setOnClickListener {
                val node = web.selected ?: return@setOnClickListener
                val name = cineSlotName ?: node.name   // a weapon rank's cinematic skill, or the spell itself
                if (setSpellSlot(i, name)) {
                    // Equipped - but before the collar breaks the bar shows no magic (Renderer::getEquippedSpells).
                    val shows = (getEquippedSpells() ?: emptyArray()).getOrNull(i) == name
                    UiKit.toast(this, if (shows || magicNote().isEmpty()) "$name equipped to ${slotLabel(i)}"
                        else "$name set in ${slotLabel(i)} - ${magicNote()}")
                    refreshSkillWeb()
                } else {
                    // It used to fail without a word.
                    UiKit.toast(this, if (draftCount(node.name) > 0) "Commit your points first, then slot $name"
                        else "$name isn't learned yet - put a point in it (and what comes before it)")
                }
            }
        }
    }

    private fun treeNodes(treeId: String, category: String, element: Boolean, equipped: Array<String>): List<SkillWebView.Node> =
        (getTreeInfo(treeId) ?: emptyArray()).mapNotNull { line ->
            val p = line.split("|")
            if (p.size < 9) return@mapNotNull null
            val branch = p[3].toIntOrNull() ?: 0
            val tier = p[4].toIntOrNull() ?: 0
            SkillWebView.Node(treeId, category, p[0], p[1].toIntOrNull() ?: 0, p[2].toIntOrNull() ?: 0, branch, tier,
                p[6].toIntOrNull() ?: 0, p[7] == "1", p[8], element && (branch == 0 || (branch == 1 && tier == 0)))
                .also { it.slot = equipped.indexOf(it.name); it.why = p.getOrElse(9) { "" } }
        }

    private fun refreshSkillWeb() {
        val web = skillCategoriesView.findViewById<SkillWebView>(R.id.skill_web)
        val pending = draftPoints()
        skillCategoriesView.findViewById<TextView>(R.id.text_web_points).text = getSkillTreeHeaderText() +
            (if (pending > 0) "  ·  $pending not committed" else "")
        skillCategoriesView.findViewById<Button>(R.id.btn_web_commit).visibility = if (pending > 0) View.VISIBLE else View.GONE
        updatePendingGlow()
        val equipped = getEquippedSpells() ?: emptyArray()
        val cats = mutableListOf<SkillWebView.Category>()
        for ((tree, color) in elementTrees) {
            val nodes = treeNodes(tree, tree, true, equipped)
            cats.add(SkillWebView.Category(tree, android.graphics.Color.parseColor(color),
                nodes.groupBy { it.branch }.toSortedMap().values.toList()))
        }
        cats.add(SkillWebView.Category("Weapons", android.graphics.Color.parseColor("#C8CCD4"),
            weaponSkills.map { treeNodes(it.second, "Weapons", false, equipped) }))
        cats.add(SkillWebView.Category("Utility", android.graphics.Color.parseColor("#E3B85C"),
            utilitySkills.map { treeNodes(it.second, "Utility", false, equipped) }))
        web.setData(cats)
        showSkillCard(web.selected)
        if (titleMode) {   // the title tree is the default view (TitleTreeView)
            skillCategoriesView.findViewById<View>(R.id.skill_web_card).visibility = View.GONE
            skillCategoriesView.findViewById<View>(R.id.skill_web).visibility = View.GONE
            skillCategoriesView.findViewById<View>(R.id.text_web_hint).visibility = View.GONE
            refreshTitleTree()
        }
    }

    private val branchNames = listOf("Offensive", "Defensive", "Passive")

    private var cineSlotName: String? = null   // the shown weapon rank's learned skill-button skill
    private fun showSkillCard(node: SkillWebView.Node?) {
        val card = skillCategoriesView.findViewById<View>(R.id.skill_web_card)
        val hint = skillCategoriesView.findViewById<View>(R.id.text_web_hint)
        if (node == null) {
            card.visibility = View.GONE
            hint.visibility = View.VISIBLE
            return
        }
        card.visibility = View.VISIBLE
        hint.visibility = View.GONE
        card.findViewById<TextView>(R.id.card_name).text = node.name
        val kind = if (node.category in elementTrees.map { it.first }) "${node.tree} · ${branchNames.getOrElse(node.branch) { "" }}" else node.tree
        val status = when {
            !node.unlocked -> node.why.ifEmpty { "Locked" }
            node.mastered -> "Mastered"
            else -> "Level ${node.level} / ${node.cap}"
        }
        val spell = if (node.isSpell) (if (node.slot >= 0) "  ·  Spell, in ${slotLabel(node.slot)}" else "  ·  Spell") else ""
        // A utility rank (the Blacksmith's, Mining's and the rest, UtilityPerks.h): the techniques and perks it gives, and the level each comes at.
        val perks = if (node.category != "Utility" && node.tree != "Smithing" && node.tree != "Mining") "" else (getSmithPerks() ?: emptyArray()).map { it.split("|") }
            .filter { it.size >= 5 && it[0] == node.name }
            .joinToString("\n") { "${if (it[4] == "1") "\u2713 " else ""}${if (it[1] == "1") "On reaching" else "Lv ${it[1]}"}  ${it[2]}: ${it[3].removePrefix("Technique. ")}" }
        // A weapon rank: the cinematic skill its 5th level opens (CinematicSkills.h).
        val cine = if (node.category == "Weapons") getCinematicFor(node.name).split("|").takeIf { it.size >= 5 } else null
        cineSlotName = cine?.takeIf { it[1] == "0" && it[3] == "1" }?.get(0)
        val cineLine = cine?.let {
            val how = if (it[1] == "1") "strikes from the attack button" else "goes on a skill button"
            when {
                it[2] != "1" -> "Cinematic skill at level 5: ${it[0]} (still to come)"
                it[3] == "1" -> "✓ Cinematic skill: ${it[0]}, $how. ${it[4]}" + (if (cineSlotName != null) "\nPick a slot below to put it on a skill button." else "")
                else -> "At level 5: ${it[0]}, a cinematic skill that $how. ${it[4]}"
            }
        } ?: ""
        val perkText = listOf(perks, cineLine).filter { it.isNotEmpty() }.joinToString("\n")
        card.findViewById<TextView>(R.id.card_perks).apply { text = perkText; visibility = if (perkText.isEmpty()) View.GONE else View.VISIBLE }
        card.findViewById<TextView>(R.id.card_sub).text = "$kind · ${node.tierName}  ·  $status$spell"
        card.findViewById<ProgressBar>(R.id.card_progress).progress = node.xp
        card.findViewById<ImageView>(R.id.card_icon).setImageBitmap(skillIcon(node.name))
        card.findViewById<View>(R.id.card_slots).visibility = if ((node.isSpell && node.unlocked) || cineSlotName != null) View.VISIBLE else View.GONE
        // Ultimates go on their own two buttons, everything else on the four.
        val ult = isUltimate(cineSlotName ?: node.name)
        listOf(R.id.card_slot_1, R.id.card_slot_2, R.id.card_slot_3, R.id.card_slot_4).forEach { card.findViewById<View>(it).visibility = if (ult) View.GONE else View.VISIBLE }
        listOf(R.id.card_slot_5, R.id.card_slot_6).forEach { card.findViewById<View>(it).visibility = if (ult) View.VISIBLE else View.GONE }
        // First-level attack spells only (Character::setQuickSpell): branch 0, tier 0 of an element's tree.
        val canQuick = node.isSpell && node.unlocked && node.branch == 0 && node.tier == 0
        val onQuick = canQuick && getQuickChoice() == node.name
        card.findViewById<Button>(R.id.card_slot_quick).apply {
            visibility = if (canQuick) View.VISIBLE else View.GONE
            val inset = (7 * resources.displayMetrics.density).toInt()
            background = android.graphics.drawable.LayerDrawable(arrayOf(
                resources.getDrawable(if (onQuick) R.drawable.circle_button else R.drawable.circle_button_spell, theme),
                resources.getDrawable(R.drawable.act_attack, theme))).apply { setLayerInset(1, inset, inset, inset, inset) }
        }
        card.findViewById<TextView>(R.id.card_quick_label).apply {
            visibility = if (canQuick) View.VISIBLE else View.GONE
            text = if (onQuick) "ON QUICK ATTACK\n(tap to remove)" else "QUICK ATTACK"
        }
        card.findViewById<Button>(R.id.card_invest).isEnabled = node.unlocked && !node.mastered
        val back = draftCount(node.name)
        card.findViewById<Button>(R.id.card_refund).apply { isEnabled = back > 0; alpha = if (back > 0) 1f else 0.35f }
        val free = getFreeXp()
        card.findViewById<Button>(R.id.card_freexp).apply {
            visibility = if (free > 0) View.VISIBLE else View.GONE
            val ok = node.unlocked && !node.mastered
            isEnabled = ok; alpha = if (ok) 1f else 0.35f
        }
    }

    private val itemIconCache = HashMap<String, android.graphics.Bitmap?>()
    // assets/icons/items/<slug>.png by item name; generic loot falls back by keyword.
    private fun itemIcon(name: String): android.graphics.Bitmap? = itemIconCache.getOrPut(name) {
        // Shop gear carries its grade first ("Steel Templar Breastplate"): try the piece without it.
        val ungraded = name.replaceFirst(Regex("^(Iron|Steel|Orichalcum|Titanium|Adamantium) "), "")
        val candidates = listOf(SkillWebView.slug(name), SkillWebView.slug(ungraded)) + when {
            name.contains("Stone") -> listOf("mana_stone")
            name.contains("Potion") -> listOf("health_potion")
            name.contains("Iron") -> listOf("iron_ingot")
            name.contains("Steel") -> listOf("steel_ingot")
            name.contains("Gold") -> listOf("gold")
            else -> listOf("monster_loot")
        }
        fun art(path: String) = try { assets.open("$path.png").use { android.graphics.BitmapFactory.decodeStream(it) } } catch (e: Exception) { null }
        val own = listOf(SkillWebView.slug(name), SkillWebView.slug(ungraded))
        // Its own picture; a bar's; what kind of thing it is, by a word in its name (as the PC's, Shell.cpp gearPicture);
        // and only then the plain sack or bar.
        own.firstNotNullOfOrNull { art("icons/items/$it") }
            ?: (if (name.endsWith(" Ingot")) art("ui/icons/" + ItemIcons.bar(name.removeSuffix(" Ingot"))) else null)
            ?: own.firstNotNullOfOrNull { art("ui/icons/$it") }
            ?: gearPicture(name)?.let { art(it) }
            ?: candidates.firstNotNullOfOrNull { art("icons/items/$it") }
    }

    private val kindPictures = arrayOf("", "ui/icons/sword", "ui/icons/greatsword", "ui/icons/longsword", "ui/icons/spear", "ui/icons/katana", "ui/icons/twin_blades",
        "ui/icons/fighting_knife", "ui/icons/caestus", "ui/icons/chakram", "ui/icons/bearded_axe", "ui/icons/flanged_mace", "ui/icons/shod_staff",
        "ui/icons/longbow", "ui/icons/shield", "icons/items/mage_staff")   // WeaponKind's order
    private val wordPictures = listOf("greatsword" to "ui/icons/greatsword", "longsword" to "ui/icons/longsword", "katana" to "ui/icons/katana",
        "spear" to "ui/icons/spear", "pike" to "ui/icons/spear", "dagger" to "icons/items/steel_dagger", "knife" to "ui/icons/fighting_knife",
        "crossbow" to "ui/icons/crossbow", "bow" to "ui/icons/longbow", "longbow" to "ui/icons/longbow", "cleaver" to "icons/items/iron_cleaver",
        "axe" to "ui/icons/bearded_axe", "mace" to "ui/icons/flanged_mace", "hammer" to "ui/icons/great_hammer", "staff" to "ui/icons/shod_staff",
        "shield" to "ui/icons/shield", "buckler" to "ui/icons/buckler", "scutum" to "ui/icons/scutum", "caestus" to "ui/icons/caestus",
        "chakram" to "ui/icons/chakram", "pollaxe" to "ui/icons/pollaxe", "bastion" to "ui/icons/shield", "gauntlets" to "ui/icons/caestus",
        "blades" to "ui/icons/twin_blades", "sword" to "ui/icons/sword", "blade" to "ui/icons/sword", "helm" to "ui/icons/helm", "hood" to "ui/icons/helm",
        "cuirass" to "ui/icons/cuirass", "breastplate" to "ui/icons/cuirass", "boots" to "ui/icons/boots", "sabatons" to "ui/icons/boots",
        "greaves" to "ui/icons/greaves", "leggings" to "ui/icons/greaves", "bracer" to "ui/icons/bracers", "bracers" to "ui/icons/bracers",
        "gauntlet" to "ui/icons/bracers", "ring" to "icons/items/ember_ring", "amulet" to "icons/items/sentinel_s_eye_amulet")
    private fun gearPicture(name: String): String? {
        kindPictures.getOrNull(if (isEngineReady()) legendKind(name) else 0)?.takeIf { it.isNotEmpty() }?.let { return it }
        val s = "_" + SkillWebView.slug(name) + "_"
        return wordPictures.firstOrNull { s.contains("_${it.first}_") }?.second
    }

    private val skillIconCache = HashMap<String, android.graphics.Bitmap?>()
    private fun skillIcon(name: String): android.graphics.Bitmap? = skillIconCache.getOrPut(name) {
        try {
            assets.open("icons/skills/${SkillWebView.slug(name)}.png").use { android.graphics.BitmapFactory.decodeStream(it) }
        } catch (e: Exception) {
            // The Legendary ranks have no pictures of their own yet: the Grand Master's stands in.
            if (name.startsWith("Legendary ")) skillIcon("Grand Master " + name.removePrefix("Legendary ")) else null
        }
    }

    // Where TREE_VIEW's BACK button (and the hardware back key) should
    // return to - SKILL_CATEGORIES when a tree was opened directly from a
    // category tile (Fire/Water/Wind/Earth), or SUBTREE_PICKER when it was
    // opened via the Weapons/Utility picker list, so back navigation
    // retraces the same path forward navigation took instead of always
    // jumping to the top.
    private var treeViewReturnState = UIState.SKILL_CATEGORIES

    private fun setupTreeView() {
        treeView.findViewById<Button>(R.id.btn_close_tree_view).setOnClickListener { switchUI(treeViewReturnState) }
    }

    private fun setupSubtreePicker() {
        subtreePickerView.findViewById<Button>(R.id.btn_close_subtree_picker).setOnClickListener { switchUI(UIState.SKILL_CATEGORIES) }
    }

    private fun openTree(treeId: String, returnState: UIState = UIState.SKILL_CATEGORIES) {
        currentTreeId = treeId
        treeViewReturnState = returnState
        treeView.findViewById<TextView>(R.id.text_tree_view_title).text = treeId.uppercase()
        refreshTreeView()
        switchUI(UIState.TREE_VIEW)
    }

    private fun openSubtreePicker(title: String, items: List<Pair<String, String>>) {
        subtreePickerView.findViewById<TextView>(R.id.text_subtree_picker_title).text = title
        val list = subtreePickerView.findViewById<LinearLayout>(R.id.subtree_picker_list)
        list.removeAllViews()
        for ((displayName, treeId) in items) {
            val btn = Button(this)
            btn.layoutParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.MATCH_PARENT, dp(52)).apply {
                topMargin = dp(10)
            }
            btn.setBackgroundResource(R.drawable.pause_row_button)
            btn.setTextColor(android.graphics.Color.parseColor("#F5F0E6"))
            btn.text = displayName
            btn.setOnClickListener { openTree(treeId, UIState.SUBTREE_PICKER) }
            list.addView(btn)
        }
        switchUI(UIState.SUBTREE_PICKER)
    }

    // Rebuilds tree_branches_container from scratch from getTreeInfo() -
    // simpler than diffing/updating dynamic views in place, and these trees
    // are small (5-15 nodes) so the cost is trivial. Works for both the
    // 3-branch element trees and the 1-chain weapon/utility trees: nodes are
    // grouped by their branch tag, and a singular chain's 5 nodes all share
    // one dummy branch tag (see SkillTreeData.h) so they naturally collapse
    // into a single column with no branch-header row.
    private fun refreshTreeView() {
        treeView.findViewById<TextView>(R.id.text_tree_view_header).text = getSkillTreeHeaderText()
        updatePendingGlow()
        val container = treeView.findViewById<LinearLayout>(R.id.tree_branches_container)
        container.removeAllViews()

        val info = getTreeInfo(currentTreeId) ?: return
        data class NodeInfo(val name: String, val level: String, val cap: String, val branch: Int, val tier: Int, val xpProgress: Int, val unlocked: Boolean, val tierName: String)
        val nodes = info.mapNotNull { line ->
            val p = line.split("|")
            if (p.size < 9) return@mapNotNull null
            NodeInfo(p[0], p[1], p[2], p[3].toIntOrNull() ?: 0, p[4].toIntOrNull() ?: 0,
                p[6].toIntOrNull() ?: 0, p[7] == "1", p[8])
        }
        val branchNames = mapOf(0 to "OFFENSIVE", 1 to "DEFENSIVE", 2 to "PASSIVE")
        val branches = nodes.groupBy { it.branch }.toSortedMap()
        val showBranchHeaders = branches.size > 1

        for ((branchIndex, branchNodes) in branches) {
            val column = LinearLayout(this)
            column.orientation = LinearLayout.VERTICAL
            column.gravity = Gravity.CENTER_HORIZONTAL
            val columnParams = LinearLayout.LayoutParams(LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT)
            if (branches.keys.first() != branchIndex) columnParams.marginStart = dp(20)
            column.layoutParams = columnParams

            if (showBranchHeaders) {
                val header = TextView(this)
                header.text = branchNames[branchIndex] ?: ""
                header.setTextColor(android.graphics.Color.parseColor("#FFD700"))
                header.textSize = 11f
                header.setTypeface(header.typeface, android.graphics.Typeface.BOLD)
                column.addView(header)
            }

            for ((i, node) in branchNodes.sortedBy { it.tier }.withIndex()) {
                if (i > 0) {
                    val connector = View(this)
                    connector.layoutParams = LinearLayout.LayoutParams(dp(2), dp(16))
                    connector.setBackgroundColor(android.graphics.Color.parseColor("#8A6B2E"))
                    column.addView(connector)
                }

                val hex = LinearLayout(this)
                hex.layoutParams = LinearLayout.LayoutParams(dp(76), dp(76)).apply { if (i == 0 && showBranchHeaders) topMargin = dp(10) }
                hex.gravity = Gravity.CENTER
                hex.isClickable = true
                hex.isFocusable = true
                hex.setBackgroundResource(
                    when {
                        !node.unlocked -> R.drawable.fire_hex_node_locked
                        node.level == node.cap -> R.drawable.fire_hex_node_mastered
                        else -> R.drawable.fire_hex_node_selector
                    }
                )
                hex.isEnabled = node.unlocked
                hex.setOnClickListener {
                    investSkillPoint(node.name)
                    refreshTreeView()
                }
                // Long-press to preview a node's real level/progress before
                // spending a point on it, instead of only finding out after
                // the tap-to-invest above already spent one.
                hex.setOnLongClickListener {
                    android.app.AlertDialog.Builder(this)
                        .setTitle(node.name)
                        .setMessage("${node.tierName} tier\nLevel ${node.level} / ${node.cap}\nProgress to next level: ${node.xpProgress}%")
                        .setPositiveButton("OK", null)
                        .setNeutralButton("TAKE BACK") { _, _ ->
                            if (!refundSkillPoint(node.name)) UiKit.toast(this, "Only points spent since your last commit can be taken back")
                            refreshTreeView()
                        }
                        .show()
                    true
                }

                val label = TextView(this)
                label.layoutParams = LinearLayout.LayoutParams(dp(62), LinearLayout.LayoutParams.WRAP_CONTENT)
                label.gravity = Gravity.CENTER
                label.textSize = 8f
                label.setTypeface(label.typeface, android.graphics.Typeface.BOLD)
                label.text = "${node.tierName}\n${node.level}/${node.cap}"
                label.setTextColor(
                    if (node.unlocked) android.graphics.Color.parseColor("#F5F0E6")
                    else android.graphics.Color.parseColor("#5A5A5A")
                )
                hex.addView(label)
                column.addView(hex)

                val xpBar = ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal)
                xpBar.layoutParams = LinearLayout.LayoutParams(dp(62), dp(4)).apply { topMargin = dp(3) }
                xpBar.max = 100
                xpBar.progress = node.xpProgress
                xpBar.progressTintList = android.content.res.ColorStateList.valueOf(android.graphics.Color.parseColor("#FFD700"))
                xpBar.visibility = if (node.unlocked) View.VISIBLE else View.INVISIBLE
                column.addView(xpBar)
            }

            container.addView(column)
        }
    }

    private lateinit var lootWindow: LootWindow
    private lateinit var tutorialView: TutorialView
    private lateinit var ultMeter: UltMeterView
    private var unlocked = -1                  // the last HudUnlock bits shown (-1: none yet)
    private fun has(bit: Int) = isEngineReady() && hudUnlocks() and bit != 0

    // Each control shows once the story has introduced it, and the moment it's given says what it does.
    private fun refreshHud() {
        val playing = currentUIState == UIState.HUD
        if (currentUIState == UIState.START_SCREEN || currentUIState == UIState.CREATOR) {
            if (unlocked != -1) { unlocked = -1; tutorialView.clear(); lootWindow.hide() }
            return
        }
        val now = hudUnlocks()
        val clear = playing && !campDialogue.isOpen() && !storySceneWaiting() && !isMapFullscreen
        if (now != unlocked) {
            // (What a save already had when it loaded isn't news. Nor are the lesson's own buttons: it teaches them.)
            if (unlocked != -1) tutorialView.introduce(now and unlocked.inv())
            unlocked = now
            fun show(id: Int, bit: Int) { hudView.findViewById<View>(id)?.visibility = if (now and bit != 0) View.VISIBLE else View.INVISIBLE }
            show(R.id.btn_dodge, HudUnlock.DODGE)
            show(R.id.btn_roll, HudUnlock.ROLL)
            show(R.id.btn_switch_target, HudUnlock.TARGET)
            show(R.id.btn_heal, HudUnlock.HEAL)
            show(R.id.btn_quests, HudUnlock.QUESTS)
            show(R.id.btn_auto_track, HudUnlock.QUESTS)
            fun row(id: Int, bit: Int) { pauseView.findViewById<View>(id)?.visibility = if (now and bit != 0) View.VISIBLE else View.GONE }
            row(R.id.btn_pause_inventory, HudUnlock.MENU)
            row(R.id.btn_pause_style, HudUnlock.MENU)
            row(R.id.btn_pause_cards, HudUnlock.TARGET)
            row(R.id.btn_pause_dungeons, HudUnlock.DUNGEONS)
            row(R.id.btn_pause_board, HudUnlock.COMMAND)
        }
        if (!clear) letGoGuard()
        val potions = flasksShown()
        refreshPotions(potions)
        refreshConditions(conditionsShown())
        val fight = storyFight()
        if (fight != fightWas) { fightWas = fight; if (fight == "proctor") tutorialView.bossTips() }
        barHealth.secondaryProgress = wardShown() and 255   // the ward over your health (Simulation::wardShown)
        val hurt = now and HudUnlock.HEAL != 0 && (potions shr 12) and 1 == 0 && potions and 15 > 0 && barHealth.progress in 1..64
        tutorialView.update(tutorialShown(), clear && !lootWindow.isOpen(), hurt) { step ->
            hudView.findViewById(when (step) { 2 -> R.id.btn_guard; 8 -> R.id.btn_heal; 4 -> R.id.btn_spell_1; 5 -> R.id.btn_dodge; 6 -> R.id.btn_roll; else -> R.id.btn_main_attack })
        }
        // Someone has something to say (their panel would cover it), or another screen is up.
        if ((!playing || campDialogue.isOpen() || storySceneWaiting()) && lootWindow.isOpen()) lootWindow.hide()
        ultMeter.set(ultShown())
    }

    private var fightWas = ""
    private var guardDown = false
    private fun letGoGuard() { if (guardDown) { guardDown = false; onGuard(false); hudView.findViewById<View>(R.id.btn_guard)?.isPressed = false } }

    // What an enemy's skill has left on you (EnemySkills.h), under the target's card: "Burning|3|4;Slowed|2|0".
    private var conditionsWas = ""
    private fun refreshConditions(line: String) {
        if (line == conditionsWas) return
        conditionsWas = line
        val view = hudView.findViewById<TextView>(R.id.text_conditions) ?: return
        view.visibility = if (line.isEmpty()) View.GONE else View.VISIBLE
        val said = android.text.SpannableStringBuilder()
        for (one in line.split(";")) {
            val p = one.split("|")
            if (p.size < 3) continue
            if (said.isNotEmpty()) said.append("    ")
            val from = said.length
            said.append(p[0]).append("  ").append(if (p[2] == "0") "${p[1]}s" else "-${p[2]}/s  ${p[1]}s")
            val colour = when (p[0]) {
                "Burning" -> android.graphics.Color.rgb(255, 170, 70); "Poisoned" -> android.graphics.Color.rgb(130, 225, 100)
                "Bleeding" -> android.graphics.Color.rgb(255, 105, 110); else -> android.graphics.Color.rgb(150, 205, 255)
            }
            said.setSpan(android.text.style.ForegroundColorSpan(colour), from, said.length, 0)
        }
        view.text = said
    }

    // The potion's button: how many are left, dim with none, and dipping while one goes down.
    private var potionsWas = -1
    private fun refreshPotions(word: Int) {
        if (word == potionsWas) return
        potionsWas = word
        val left = word and 15
        hudView.findViewById<Button>(R.id.btn_heal)?.apply {
            text = "$left"
            contentDescription = "Healing potion, $left of ${(word shr 4) and 15}"
            alpha = if (left == 0) 0.45f else if ((word shr 8) and 15 > 0) 0.6f else 1f
        }
    }

    private fun setupPause() {
        pauseView.findViewById<Button>(R.id.btn_pause_resume).setOnClickListener { switchUI(UIState.HUD) }
        pauseView.findViewById<Button>(R.id.btn_pause_cards).setOnClickListener { openEnemyCards(1, 0, UIState.PAUSED) }
        pauseView.findViewById<Button>(R.id.btn_pause_inventory).setOnClickListener {
            updateInventoryUI()
            switchUI(UIState.INVENTORY)
        }
        pauseView.findViewById<Button>(R.id.btn_pause_settings).setOnClickListener { showSettings() }
        pauseView.findViewById<Button>(R.id.btn_pause_style).setOnClickListener { showFightingStyle() }
        pauseView.findViewById<Button>(R.id.btn_pause_dungeons).setOnClickListener { openDungeons(UIState.PAUSED) }
        pauseView.findViewById<Button>(R.id.btn_pause_board).setOnClickListener { boardBack = UIState.PAUSED; boardScreen.show(); switchUI(UIState.BOARD) }
        pauseView.findViewById<Button>(R.id.btn_pause_save).setOnClickListener { saveGame() }
        pauseView.findViewById<Button>(R.id.btn_pause_gems)?.setOnClickListener { showGemShop() }
        pauseView.findViewById<Button>(R.id.btn_pause_quit).setOnClickListener { finishAffinity() }
    }

    // Graphics settings (kept in "rifts_settings"): shadows, and 60 fps or a
    // steady 30 (busy scenes - the steppe's raid - can't hold 60 with shadows).
    private fun settingsPrefs() = getSharedPreferences("rifts_settings", MODE_PRIVATE)
    private fun applySettings() {
        val p = settingsPrefs()
        setGraphics(p.getBoolean("shadows", true), p.getBoolean("fps60", true), p.getBoolean("lowres", false))
        setQuality(p.getInt("quality", 1))
        setCameraView(cameraViewPref(p))
        setCameraBob(p.getBoolean("cambob", true))
    }
    // All of them on one screen (SettingsScreen.kt).
    private var settingsScreen: SettingsScreen? = null
    private fun showSettings() {
        val screen = settingsScreen ?: SettingsScreen(this,
            prefs = { settingsPrefs() }, cameraView = { cameraViewPref(settingsPrefs()) },
            apply = { applySettings() }, applySound = { applySound() }, sound = { sfx.play(it) }).also {
                settingsScreen = it
                (startScreenView.parent as ViewGroup).addView(it.view, ViewGroup.LayoutParams(-1, -1))
            }
        screen.show()
    }

    // Music and effects volume (kept in "rifts_settings", 0..100).
    private fun applySound() {
        val p = settingsPrefs()
        if (::music.isInitialized) music.volume = p.getInt("music_vol", 60) / 100f
        if (::sfx.isInitialized) sfx.volume = p.getInt("sfx_vol", 100) / 100f
    }
    // The camera view (docs/CAMERA.md): 0 top-down, 1 close third person, 2 first person.
    // Older saves kept only the third-person checkbox ("cam3p").
    private fun cameraViewPref(p: android.content.SharedPreferences) =
        p.getInt("camview", if (p.getBoolean("cam3p", false)) 1 else 0)

    // How the character fights with a greatsword (docs/WEAPON_STYLES_GREATSWORD.md).
    // Kept on the character (it saves with them); which order teaches which
    // style is still open, so for now it's the player's choice.
    private fun showFightingStyle() {
        // The weapon in hand decides the list (WeaponKind: 1 sword, 2 greatsword, 13 bow).
        val kind = getHeldWeaponKind()
        if (kind == 1) {
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: sword")
                .setMessage("With a sword, the shield you carry is the style: a buckler (sword and buckler), a scutum (the shield wall) or a round shield. Put one on from the inventory.")
                .setPositiveButton("OK", null).show()
            return
        }
        if (kind == 5) {
            val kat = arrayOf(
                "Iaijutsu: the fight decided in the draw. The sword stays in its scabbard; tap to draw and cut in one motion, then the finishing cut; hold to wait, still, charging the draw. Drawn, hold to flick the blade and sheathe.",
                "Kenjutsu: clean stances, committed cuts. Tap for kesa-giri, kiri-age and the thrust; hold to rise to jodan; parry to answer with all three.")
            var pickK = getFightingStyle(5)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: katana")
                .kitSingleChoice(kat, pickK) { _, which -> pickK = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(5, pickK) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 9) {
            val chk = arrayOf(
                "Nihang throws: two rings that curve in, strike up to three foes in turn and come back to the hand. Tap to throw (the third throws both); hold to spin a ring up on the finger and charge it.",
                "Hand-held ring: close, spinning slashes. Tap to slash and throw at close range; hold to catch a blade in the ring.")
            var pickC = getFightingStyle(9)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: chakram")
                .kitSingleChoice(chk, pickC) { _, which -> pickC = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(9, pickC) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 10) {
            val ax = arrayOf(
                "Bearded axe and shield: hook their shield away, then strike. Tap to chop, combo and hook-chop; hold to yank their shield aside. (A Dane Axe always fights as the Dane axe: huge arcs, hold to hook and pull.)",
                "Thrown axe: tap to throw (three on the belt, picked up after the fight); the third throws on the run.")
            var pickA = if (getFightingStyle(10) == 2) 1 else 0
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: axe")
                .kitSingleChoice(ax, pickA) { _, which -> pickA = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(10, if (pickA == 1) 2 else 1) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 11) {
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: mace and hammer")
                .setMessage("The weapon is the style: a Flanged Mace fights with a shield (the third blow stuns), a Pollaxe with hammer, spike, hook and haft (hold to block on the haft), a Great Hammer with huge swings and a ground slam. Blunt blows crush through armour and stagger.")
                .setPositiveButton("OK", null).show()
            return
        }
        if (kind == 8) {
            val fst = arrayOf(
                "Caestus boxing: heavy straight blows. Tap to jab, cross and come over the top; hold to slam the ground.",
                "Pankration: anything goes. Tap to strike, clinch and throw them over your hip; hold for knees; parry to pound them on the ground.",
                "Focus gauntlets: the hands shape the magic (your first spell, or raw force from mana). Tap to cast, then a palm strike; hold to charge a cast; parry to raise a ward.")
            var pickF = getFightingStyle(8)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: fist weapons")
                .kitSingleChoice(fst, pickF) { _, which -> pickF = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(8, pickF) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 15) {
            android.app.AlertDialog.Builder(this).setTitle("Mage's staff")
                .setMessage("Made for casting, never for blows. Tap to cast your quick attack spell (or your best first-level spell), hold to charge it, and parry to strike the ground with it.")
                .setPositiveButton("OK", null).show()
            return
        }
        if (kind == 12) {
            val stf = arrayOf(
                "Quarterstaff: strong and simple. Tap for the overhead, the back end and the thrust; hold to take a blow on the haft.",
                "Bojutsu: spinning, both ends. Tap for the combo, the sweep and the vault; hold to keep the staff spinning.")
            var pickT = if (getFightingStyle(12) == 1) 1 else 0   // (casting is the mage's staff's alone)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: staff")
                .kitSingleChoice(stf, pickT) { _, which -> pickT = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(12, pickT) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 6) {
            val tb = arrayOf(
                "Double weave: both blades always moving. Tap for the scissor cut and the lunge; hold to keep the weave going (let go to spin).",
                "Long and short: sword and dagger. Tap to thrust and stab; hold to trap their weapon; parry with the dagger and strike in the same beat.")
            var pickT = getFightingStyle(6)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: twin blades")
                .kitSingleChoice(tb, pickT) { _, which -> pickT = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(6, pickT) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 7) {
            val dg = arrayOf(
                "Reverse grip: close and relentless. Tap for slashes, the hook and the downward stab; hold to get behind them and stab.",
                "Dagger locks: catch the arm. Tap to break, disarm and throw; parry to catch and take their weapon.",
                "Thrown knives: tap to throw, the third a fan of three; hold to draw more from the belt.")
            var pickD = getFightingStyle(7)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: daggers")
                .kitSingleChoice(dg, pickD) { _, which -> pickD = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(7, pickD) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 3) {
            val ls = arrayOf(
                "Liechtenauer: strike first and keep it. Tap for the master cuts (chaining them pays); hold for Zornhau, Zwerchhau and a thrust.",
                "Fiore: guards and counters. Tap to cut and thrust, the third a grapple and throw; parry for the cross and the disarm.",
                "Armoured half-sword: hold to take the blade in the off hand; then short thrusts that find the gaps in armour, and the murder-stroke.")
            var pickL = getFightingStyle(3)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: longsword")
                .kitSingleChoice(ls, pickL) { _, which -> pickL = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(3, pickL) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 4) {
            val spear = arrayOf(
                "Qiang: low and fast, the tip circling. Tap to thrust, circle and sweep; hold to spin and clear the ground.",
                "Fiore: clean guards. Tap to thrust from the guard; hold to change between the high and low guard.",
                "Spear and shield: close, behind a shield (put one on). Tap to stab over it; hold to raise it.")
            var pickS = getFightingStyle(4)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: spear")
                .kitSingleChoice(spear, pickS) { _, which -> pickS = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(4, pickS) }
                .setNegativeButton("Back", null).show()
            return
        }
        if (kind == 13) {
            val bow = arrayOf(
                "Horse-archer: quick and on the move. Tap to shoot (on the run, or behind you as you move away); hold for three fast arrows.",
                "Longbow: heavy. Tap for a volley that lands on a crowd; hold to draw, keep holding to charge, let go to loose.",
                "Kyudo: still and precise. Tap for the full eight-stage shot; hold to raise and draw, let go for a critical.")
            var pickB = getFightingStyle(13)
            android.app.AlertDialog.Builder(this).setTitle("Fighting style: bow")
                .kitSingleChoice(bow, pickB) { _, which -> pickB = which }
                .setPositiveButton("Done") { _, _ -> setFightingStyle(13, pickB) }
                .setNegativeButton("Back", null).show()
            return
        }
        val names = arrayOf(
            "Montante: flowing, never stops. Tap to cut; hold to keep the blade circling (step with the stick), let go to spin.",
            "Zweihänder: brutal and committed. Tap to cut; hold to take the blade in half-sword (thrust, pommel, hook), hold again to go back.",
            "Spadone: measured, guard to guard. Tap to cut; hold to change guard. Parry to answer at once.")
        var pick = getGreatswordStyle()
        android.app.AlertDialog.Builder(this)
            .setTitle("Fighting style: greatsword")
            .kitSingleChoice(names, pick) { _, which -> pick = which }
            .setPositiveButton("Done") { _, _ -> setGreatswordStyle(pick) }
            .setNegativeButton("Back", null)
            .show()
    }

    // What felled you (Simulation::PlayerBlow), in words: who, how, and what would have helped. As the PC's (Pause.cpp).
    private fun showDeathCard() {
        val f = lastBlow().split("|")
        val card = deathView.findViewById<View>(R.id.death_card)
        val kind = f.getOrNull(0)?.toIntOrNull() ?: 0
        val by = f.getOrNull(1) ?: ""
        card.visibility = if (f.size >= 12 && (by.isNotEmpty() || kind == 6)) View.VISIBLE else View.GONE
        if (card.visibility != View.VISIBLE) return
        fun n(i: Int) = maxOf(1, Math.round(f[i].toFloatOrNull() ?: 0f))
        val level = f[3].toIntOrNull() ?: 0; val hits = f[6].toIntOrNull() ?: 0; val foes = f[7].toIntOrNull() ?: 0; val mine = f[11].toIntOrNull() ?: 1
        deathView.findViewById<TextView>(R.id.death_by).text =
            if (kind == 6) "You fell off the edge of the land" else "Felled by $by" + if (level > 0) ", level $level" else ""
        val with = when (kind) { 4 -> "A slam"; 3 -> "A kick"; 5 -> "An arrow"; 2 -> "A heavy blow"; else -> "A blow" }
        deathView.findViewById<TextView>(R.id.death_how).apply {
            visibility = if (kind == 6) View.GONE else View.VISIBLE
            text = "$with for ${n(4)} (${n(5)}% of your full health)." + if (hits > 1) " $hits hits in ${n(8)} second${if (n(8) == 1) "" else "s"}" +
                (if (foes > 1) " from $foes enemies" else "") + ": ${n(9)} in all." else ""
        }
        val tip = when {
            kind == 6 -> ""
            foes >= 3 -> "$foes of them were on you at once. Roll clear, so they come at you one at a time."
            kind == 5 -> "Hold the guard when the archer draws, which takes most of an arrow. Or go for the archers first."
            kind == 4 -> "A slam lands all around it, so stepping aside isn't enough. Roll away as it winds up."
            level >= mine + 3 -> "It is ${level - mine} levels above you. Better armour, or a level or two, will make its blows lighter."
            f[10] == "1" -> "Your stamina was spent: you couldn't roll, and a guard breaks without it. Step back and let it fill."
            kind == 2 -> "A boss's heavy blow, the deep red one, goes through a held guard. Roll clear of it, then drink a potion while it recovers."
            kind == 3 -> "A kick gets past a held guard. Tap the guard just as it lands to parry it, or roll out of it."
            else -> "Tap the guard just as a blow lands: a perfect parry lays the enemy open, and your next blow ends it."
        }
        deathView.findViewById<TextView>(R.id.death_tip).apply { text = tip; visibility = if (tip.isEmpty()) View.GONE else View.VISIBLE }
        deathView.findViewById<android.widget.ImageView>(R.id.death_face).apply {
            val art = if (f[2].isEmpty()) null else try { assets.open("icons/enemies/${SkillWebView.slug(f[2])}.png").use { android.graphics.BitmapFactory.decodeStream(it) } } catch (e: Exception) { null }
            visibility = if (art != null) View.VISIBLE else View.GONE
            setImageBitmap(art)
        }
    }

    private fun setupDeathScreen() {
        // The native side has already respawned the player at their last
        // safe zone by the time onPlayerDied() shows this screen -
        // dismissing it just returns to the HUD.
        deathView.findViewById<Button>(R.id.btn_death_respawn).setOnClickListener { switchUI(UIState.HUD) }
    }

    // Called from native code (Renderer::handlePlayerDeath() for combat
    // death, Renderer::handlePlayerFallDeath() for falling off the map) once
    // the player has already been respawned at their last safe zone.
    fun onPlayerDied() {
        runOnUiThread { showDeathCard(); switchUI(UIState.DEATH) }
    }

    private fun setupStartFlow() {
        // CONTINUE only shows if a slot holds a save; this runs once at launch
        // since nothing on the title screen itself can create a save.
        startScreenView.findViewById<Button>(R.id.btn_continue_game).visibility =
            if (SaveSlots.used(this).isNotEmpty()) View.VISIBLE else View.GONE

        // PLAY picks a slot for the new character: an empty one, or a used one
        // after asking, so a new character never quietly replaces a save.
        startScreenView.findViewById<Button>(R.id.btn_start_game).setOnClickListener { pickNewSlot() }
        startScreenView.findViewById<Button>(R.id.btn_continue_game).setOnClickListener {
            val used = SaveSlots.used(this)
            if (used.size <= 1) used.firstOrNull()?.let { continueSavedGame(it) } else pickLoadSlot()
        }
        startScreenView.findViewById<Button>(R.id.btn_title_settings).setOnClickListener { showSettings() }
        // TEST MODES: debug builds only.
        if (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0) {
            startScreenView.findViewById<Button>(R.id.btn_title_test).apply {
                visibility = View.VISIBLE
                setOnClickListener { showTestModes() }
            }
        }
        startScreenView.findViewById<Button>(R.id.btn_title_credits).setOnClickListener {
            android.app.AlertDialog.Builder(this)
                .setTitle("Credits")
                .setMessage("RIFTS: Children of Sanctum")
                .setPositiveButton("Close", null)
                .show()
        }
        startScreenView.findViewById<Button>(R.id.btn_title_quit).setOnClickListener { finishAffinity() }

        creator = CharacterCreator(
            creatorView,
            preview = { order, kit, gender, skin, hair, eyes, face, hairStyle, height, build, muscle, bare, armed ->
                creatorUpdate(order, kit, gender, skin, hair, eyes, face, hairStyle, height, build, muscle, bare, armed)
            },
            rotate = { creatorRotate(it) },
            closeUp = { creatorCloseUp(it) },
            begin = { name, origin, attributes, skillNames, skillLevels, skipLessons ->
                creatorSkipLessons(skipLessons)
                creatorFinish(name, origin, attributes, skillNames, skillLevels)
                // Device tests: `am start ... --es debug_spawn x,z` starts the new
                // character there (debuggable builds only).
                if (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0) {
                    // `--ei debug_zone 1` puts the story in that zone (its ground, its start);
                    // a debug_spawn as well lands there once the zone is in.
                    intent.getIntExtra("debug_zone", -1).takeIf { it >= 0 }?.let { debugZone(it) }
                    intent.getStringExtra("debug_spawn")?.split(",")?.mapNotNull { it.trim().toFloatOrNull() }
                        ?.takeIf { it.size == 2 }?.let { debugTeleport(it[0], it[1]) }
                }
                UiKit.toast(this, "Welcome, $name!", true)
                switchUI(UIState.HUD)
            },
            back = { leaveCreator() },
        )
    }

    // --- TEST MODES (debug builds, TestModesScreen.kt, docs/TEST_MODES.md) ---------
    // The title screen's TEST MODES button opens a menu of features in groups. START on one makes a
    // throwaway character (the forge kit, the town kit, 20000 gold, shards) with the story already where
    // that feature is played: the engine skips the story the moment the character's story binds, before
    // a frame of the prologue plays (Renderer::TestStart), then places them. The menu stays up while it
    // sets up, so the camp is never seen. Nothing a test run does is saved. A new test is one more
    // TestMode in testGroups.
    // Town (Town::plot): the Hall at -140,-10 on a 24 m grid; the smithy one step east.
    private val testGroups: List<TestGroup> by lazy { listOf(
        TestGroup("Town", "Your settlement on the Horizon Steppe. Building is free and a build's hour takes six seconds.", listOf(
            TestMode("Settlement: new", "Your town just founded, on the Hall square. Walk to a plot and build.",
                place = 1, x = -140f, z = -17f, town = 1, hint = "Walk to a plot marker and tap BUILD. Set builders at the Hall."),
            TestMode("Settlement: built up", "A working town: Hall 2, houses, farms, mine, smithy, trader, Research Hall, 12 people.",
                place = 1, x = -140f, z = -17f, town = 2, hint = "Walk up to a building and tap the button named for it."),
            TestMode("Headquarters", "The holo table: war table, research, the board.",
                place = 1, x = -140f, z = -17f, town = 2, hint = "The HQ holo table.", then = { switchUI(UIState.FORTRESS_HQ) }),
            TestMode("Territory", "The war map: scout, pledge, hire troops, take ground from the Broker and hold it.",
                place = 1, x = -140f, z = -17f, town = 2, hint = "The territory map.",
                then = { modeBack = UIState.FORTRESS_HQ; territoryScreen.show(); switchUI(UIState.TERRITORY) }),
            TestMode("Research", "The Research Hall's studies (Forge, Casting, the network), with gold for wages.",
                place = 1, x = -140f, z = -17f, town = 2, hint = "The Research Hall.",
                then = { modeBack = UIState.FORTRESS_HQ; researchScreen.show(); switchUI(UIState.RESEARCH) }),
        )),
        TestGroup("Crafting", "Every bar, coal, ore, mana stone grade, 20000 gold, and the Smithing tree's points.", listOf(
            TestMode("Forge", "Straight into the smithy: smelt, trade at the counter, forge by hand or auto, rank a weapon up.",
                place = 1, x = -116f, z = -16f, town = 2, hint = "Tap the smelter, the counter or the forge.", then = { openSmithy() }),
            TestMode("Forge: master smith", "The smithy as a Legendary smith: every Smithing node at its cap, Strength and Dexterity +60, a level 5 forge. For the anvil's big numbers: few blows, a wide hot spot, forgiving misses, fast reheats.",
                place = 1, x = -116f, z = -16f, town = 2, hint = "A master's hands. Tap the forge.", then = { android.util.Log.i("RIFTS", "TEST: " + debugLive("mastersmith")); openSmithy() }),
            TestMode("Legendaries", "Every legendary (one per weapon kind) in your pack, the sword's in hand, then waves to try them on.",
                hint = "Open the pack to swap legendaries. Waves keep coming.",
                then = { debugLive("legend all"); debugLive("legend"); debugGauntlet() }),
            TestMode("Legendary drop", "The next captain or greater drops a legendary: the first slaver camp is ahead.",
                place = 4, hint = "The slaver camp is ahead. Its leader drops a legendary.", then = { debugLive("legend drop") }),
            TestMode("Mining", "Beside an ore vein, with the pick.", place = 5, hint = "Tap MINE at the vein."),
        )),
        TestGroup("Battle", "Fights, from waves on the steppe to the endgame.", listOf(
            TestMode("Dungeons", "Both dungeons open: fight stages, earn stars, open Hard. The board counts as you go.",
                hint = "Pick a dungeon and a stage.", then = { openDungeons(UIState.HUD) }),
            TestMode("Rift runs", "Rift levels 1-10 open and 40 salvage: currents, the 5-minute clock, the Tear-Lord.",
                hint = "Pick a rift level and START.",
                then = { debugLive("rift open 10"); debugLive("rift salvage 40"); openDungeons(UIState.HUD, rift = true) }),
            TestMode("The Pens raid", "The Act 1 raid, started, with you at the Pens' gate.",
                skip = "a1_pens", quest = "a1_pens", place = 2, hint = "The raid on the Pens."),
            TestMode("The camp raid", "The night the beasts break the camp: the cutscene, then the fight.",
                skip = "a1_raid", place = 0, hint = "The raid on the Horizon Camp."),
            TestMode("Slaver camps", "The four camps on the steppe are held. The first is just ahead.",
                place = 4, hint = "The slaver camp is ahead. Free the captives."),
            TestMode("Band battle", "A territory battle with a full band of hired fighters (5 soldiers, 2 mages).",
                hint = "A band battle.", then = { debugBandBattle() }),
            TestMode("Horde", "Endless waves on the steppe, to test fights and frame rate.",
                hint = "The horde: waves keep coming.", then = { debugGauntlet() }),
            TestMode("Ultimates: fire", "Cataclysm charged and on its button, then waves. Each kill fills the ring again.",
                hint = "The ring is full. Tap the lit button by the stick.", then = { debugLive("firespells"); debugLive("ult"); debugGauntlet() }),
            TestMode("Ultimates: water", "Water's ultimate charged: a wave out and back.",
                hint = "The ring is full. Tap the lit button by the stick.", then = { debugLive("waterspells"); debugLive("ult"); debugGauntlet() }),
            TestMode("Ultimates: wind", "Wind's ultimate charged: a cyclone that draws them in.",
                hint = "The ring is full. Tap the lit button by the stick.", then = { debugLive("windspells"); debugLive("ult"); debugGauntlet() }),
            TestMode("Ultimates: earth", "Earth's ultimate charged: the ground opens in rings.",
                hint = "The ring is full. Tap the lit button by the stick.", then = { debugLive("earthspells"); debugLive("ult"); debugGauntlet() }),
            TestMode("Cinematic skills", "Every built cinematic skill learned, four slotted, then waves.",
                hint = "The skill buttons hold cinematic skills.", then = { debugCineSkills(); debugLive("ult"); debugGauntlet() }),
            TestMode("Magic: fire", "Every fire spell with empty hands: Ember Spark on the attack button, the other four on the skill buttons, then waves.",
                hint = "Tap ATK to punch fire. The ultimate is by the stick.", then = { debugLive("firespells"); debugGauntlet() }),
            TestMode("Magic: water", "Every water spell with empty hands: the hands give way and pour forward. Then waves.",
                hint = "Tap ATK to cast. The ultimate is by the stick.", then = { debugLive("waterspells"); debugGauntlet() }),
            TestMode("Magic: wind", "Every wind spell with empty hands: quick, the body whipping round. Then waves.",
                hint = "Tap ATK to cast. The ultimate is by the stick.", then = { debugLive("windspells"); debugGauntlet() }),
            TestMode("Magic: earth", "Every earth spell with empty hands: low and heavy, with a stomp. Then waves.",
                hint = "Tap ATK to cast. The ultimate is by the stick.", then = { debugLive("earthspells"); debugGauntlet() }),
            TestMode("Magic: staff", "Fire spells cast from a mage's staff; its ultimate hits everything round you. Then waves.",
                hint = "Tap ATK to cast, hold it to charge. Let them close in, then use the ultimate by the stick.", then = { debugLive("firespells"); debugEquip("Mage Staff"); debugGauntlet() }),
            TestMode("Magic: quick attack", "A spell on the attack button, which empties your hands (a staff is the only weapon allowed), then waves.",
                hint = "Tap ATK to cast. Try to equip a sword.", then = { debugLive("quick Ember Spark"); debugGauntlet() }),
            TestMode("Magic: staff, collared", "Still collared, with a mage's staff and no magic yet: it stays on your back and you fight with your fists. Then waves.",
                skip = "a1_break", hint = "The staff is on your back. Tap ATK to punch.", then = { debugEquip("Mage Staff"); debugGauntlet() }),
            TestMode("Sword: the starting blade", "The one-handed sword with no shield: tap for cut, backhand and lunge, hold for the heavy. Then waves.",
                hint = "Tap ATK three times for the combo, hold it for the heavy.", then = { debugEquip("Warden's Blade"); debugGauntlet() }),
            TestMode("Out of the dark", "Waves in the close third-person view: they come out of the dark off to one side. First person does the same.",
                hint = "Watch to either side. They come out of the dark.", then = { setCameraView(1); debugGauntlet() }),
            TestMode("Weapons and styles", "Every weapon kind in the pack, a greatsword in hand, then waves. Styles are in the pause menu.",
                hint = "Swap weapons in the pack; styles in the pause menu.", then = { debugEquip("Steel Greatsword"); debugGauntlet() }),
        )),
        TestGroup("Story", "Start the story at any chapter, everything before it done.", listOf(
            TestMode("Prologue: the very start", "Earth: the opening, its lessons and the controls appearing one by one, with no creator.", skip = "", place = 0),
            TestMode("The Boundary Fence", "The wolves: the minor quest after the lessons, and the healing potions.", skip = "p_wolves", place = 0),
            TestMode("The Proctor", "The first boss: the story goes on whether you win or lose.", skip = "p_proctor", place = 0),
            TestMode("Six Rounds", "The silo gantry fight.", skip = "p_six_rounds", place = 0),
            TestMode("Silo Seven", "The prologue's dungeon.", skip = "p_silo_seven", place = 0),
            TestMode("Act 1: The Collar", "Waking in the cage on the steppe.", skip = "a1_wake", place = 0),
            TestMode("The Deliberation", "The beasts' council after the raid.", skip = "a1_deliberation", place = 0),
            TestMode("The Arms Tribute", "Haska's tribute at the arms wagons.", skip = "a1_tribute", place = 0),
            TestMode("The Collar-Smith", "The Act 1 dungeon.", skip = "a1_smith", place = 0),
            TestMode("Break Your Collar", "Ennis and the collar.", skip = "a1_break", place = 0),
            TestMode("The Pens (offered)", "Mother Vell's raid, before you take it.", skip = "a1_pens", place = 0),
            TestMode("Act 1 done", "Free roam at the den with Act 1 finished, and a gift kit for the camp's people.",
                hint = "Act 1 done. Talk to anyone.", then = { debugLive("giftkit") }),
        )),
        TestGroup("World", "Getting around, and how it looks.", listOf(
            TestMode("Free roam", "The steppe with Act 1 done, at the den.", hint = "Free roam."),
            TestMode("First person", "The camera in your eyes (Camera view, not saved).",
                hint = "First person. The pause menu's settings switch it back.", then = { setCameraView(2) }),
            TestMode("Close third person", "The over-the-shoulder camera (not saved).",
                hint = "Close third person.", then = { setCameraView(1) }),
        )),
    ) }
    private var testRun = false
    private var testScreen: TestModesScreen? = null

    private fun showTestModes() {
        val s = testScreen ?: TestModesScreen(this, testGroups,
            start = { startTestMode(it) },
            close = { testScreen?.hide() },
            sound = { sfx.play(it) }).also {
                testScreen = it
                (startScreenView.parent as android.view.ViewGroup).addView(it.view)   // last in: over the title screen
            }
        s.show()
    }

    private fun startTestMode(mode: TestMode) {
        val screen = testScreen ?: return
        if (!isEngineReady()) {
            // Tapped while the world still loads (about ten seconds after launch): wait, then start by
            // itself. It used to say "try again" in a small line and do nothing - START looked dead.
            screen.setBusy("Loading the world... ${mode.name} starts by itself when it's ready.")
            val asked = android.os.SystemClock.uptimeMillis()
            mapUpdateHandler.post(object : Runnable {
                override fun run() {
                    if (isEngineReady()) { startTestMode(mode); return }
                    if (android.os.SystemClock.uptimeMillis() - asked > 60000) { screen.idle("The world didn't load (see logcat)."); return }
                    mapUpdateHandler.postDelayed(this, 150)
                }
            })
            return
        }
        testRun = true   // saveGame writes nothing from here on, until the app is restarted
        Scores.off = true   // nor the leaderboards
        screen.setBusy("Setting up ${mode.name}...")
        // The engine waits for this character and sets its story up as it binds.
        testStart(mode.skip, mode.quest, mode.place, mode.x, mode.z)
        // A character made the way the creator makes one, with its defaults, all in one frame.
        creatorBegin()
        // Debuggable builds: `am start ... --ei test_gender 1` makes the test character female.
        val gender = if (applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0) intent.getIntExtra("test_gender", 0) else 0
        creatorUpdate(1, 0, gender, 0, 0, 0, -1, 0, 1.0f, 1.0f, 0f, false, true)   // body -1: the Warden, as the PC test modes
        creatorFinish("Tester", 0, IntArray(6), emptyArray(), IntArray(0))
        val h = mapUpdateHandler
        val began = android.os.SystemClock.uptimeMillis()
        h.post(object : Runnable {
            override fun run() {
                if (!testReady()) {
                    if (android.os.SystemClock.uptimeMillis() - began > 15000) { screen.idle("The test didn't start (see logcat TEST:)."); return }
                    h.postDelayed(this, 100); return
                }
                campDialogue.closeStaleScene()
                debugForgeKit()
                debugTownKit()
                repeat(5) { debugLive("shards") }
                if (mode.town != 0) {
                    debugTownFree(true)
                    TestBuild.free = true
                    debugTownSpeed(600f)   // an hour's build in six seconds
                    if (mode.town == 2) debugTownStart() else debugTownFound()
                }
                // A few frames for the kits and the town to land, then in.
                h.postDelayed({
                    campDialogue.closeStaleScene()
                    switchUI(UIState.HUD)
                    mode.then?.invoke()
                    screen.hide()
                    UiKit.toast(this@MainActivity, (if (mode.hint.isEmpty()) mode.name + "." else mode.hint) + " Nothing is saved.", true)
                }, 400)
            }
        })
    }

    // The slot this character saves to (SaveSlots: 1 is the old single save).
    private var activeSlot = 1

    private fun slotRows(): Array<String> = Array(SaveSlots.COUNT) { i -> SaveSlots.describe(this, i + 1) }

    private fun pickNewSlot() {
        // Test runs (no_save) still show the picker; saveGame writes nothing.
        android.app.AlertDialog.Builder(this)
            .setTitle("New character: pick a save slot")
            .kitItems(slotRows()) { _, which ->
                val slot = which + 1
                if (!SaveSlots.has(this, slot)) { activeSlot = slot; openCreator(); return@kitItems }
                android.app.AlertDialog.Builder(this)
                    .setTitle("Replace slot $slot?")
                    .setMessage(SaveSlots.describe(this, slot) +
                        "\n\nThis character is lost once the new one saves (the game saves by itself).")
                    .setPositiveButton("Replace") { _, _ -> activeSlot = slot; openCreator() }
                    .setNegativeButton("Back") { _, _ -> pickNewSlot() }
                    .show()
            }
            .setNegativeButton("Back", null)
            .show()
    }

    private fun pickLoadSlot() {
        val used = SaveSlots.used(this)
        android.app.AlertDialog.Builder(this)
            .setTitle("Continue: pick a save")
            .kitItems(used.map { SaveSlots.describe(this, it) }.toTypedArray()) { _, which -> continueSavedGame(used[which]) }
            .setNegativeButton("Back", null)
            .show()
    }

    private fun openCreator() {
        creatorBegin()
        creator.open()
        switchUI(UIState.CREATOR)
    }

    private fun leaveCreator() {
        creatorCancel()
        switchUI(UIState.START_SCREEN)
    }

    // CONTINUE: the engine has to exist first, or the character and the save
    // would be dropped (a black world with an empty HUD). Tapped while it's
    // still loading, it waits and then continues by itself.
    private var continueWaiting = false
    private fun continueSavedGame(slot: Int) {
        if (!isEngineReady()) {
            if (continueWaiting) return
            continueWaiting = true
            val b = startScreenView.findViewById<Button>(R.id.btn_continue_game)
            val label = b.text
            b.text = "Loading..."
            mapUpdateHandler.post(object : Runnable {
                override fun run() {
                    if (!isEngineReady()) { mapUpdateHandler.postDelayed(this, 250); return }
                    continueWaiting = false
                    b.text = label
                    if (currentUIState == UIState.START_SCREEN) continueSavedGame(slot)
                }
            })
            return
        }
        onInitializeCharacter(continueOrder, continueGender)
        // The save carries the order, name and looks (saves from before
        // them load as a Warden with the default look).
        activeSlot = slot
        val savedData = SaveSlots.data(this, slot)
        if (savedData != null) {
            loadSerializedCharacterData(savedData)
            UiKit.toast(this, "Welcome back!", true)
        }
        switchUI(UIState.HUD)
    }

    private fun setupUI(hud: View) {
        textLevel = hud.findViewById(R.id.text_level)
        textOrder = hud.findViewById(R.id.text_order)
        textClass = hud.findViewById(R.id.text_class)
        textPersonality = hud.findViewById(R.id.text_personality)
        barHealth = hud.findViewById(R.id.bar_health)
        barMana = hud.findViewById(R.id.bar_mana)
        barStamina = hud.findViewById(R.id.bar_stamina)
        btnPortal = hud.findViewById(R.id.btn_portal)
        minimapView = hud.findViewById(R.id.minimap_view)
        minimapView.source = object : MiniMapView.Source {
            override fun image(known: Int) = getMapImage(known)
            override fun fog() = getMapFog()
            override fun markers() = getMapMarkers()
        }
        questCompass = hud.findViewById(R.id.quest_compass)

        minimapView.setOnClickListener {
            toggleFullscreenMap()
        }

        startMapUpdates()

        setupJoystick(hud.findViewById(R.id.joystick_zone), hud.findViewById(R.id.joystick_knob))
        // Painted icons in their rings, for what used to be DOD, ROL, TGT, QST and AUTO.
        fun iconButton(id: Int, icon: Int, label: String) = hud.findViewById<Button>(id).apply {
            val inset = (5 * resources.displayMetrics.density).toInt()
            text = ""
            contentDescription = label
            background = android.graphics.drawable.LayerDrawable(arrayOf(
                resources.getDrawable(R.drawable.circle_button_spell, theme), resources.getDrawable(icon, theme))).apply {
                setLayerInset(1, inset, inset, inset, inset)
            }
        }
        iconButton(R.id.btn_dodge, R.drawable.act_dodge, "Dodge")
        iconButton(R.id.btn_roll, R.drawable.act_roll, "Roll")
        iconButton(R.id.btn_switch_target, R.drawable.hud_target, "Lock on")
        iconButton(R.id.btn_guard, R.drawable.act_parry, "Guard")
        iconButton(R.id.btn_heal, R.drawable.act_potion, "Healing potion")
        iconButton(R.id.btn_quests, R.drawable.hud_quests, "Quests")
        iconButton(R.id.btn_auto_track, R.drawable.hud_auto, "Run to the objective")
        // One button: Attack, or Talk / Open / Mine / Build by what's in reach (ActionButton.kt).
        ActionButton(hud.findViewById(R.id.btn_main_attack),
            target = { interactTarget() },
            enabled = { currentUIState == UIState.HUD && !isMapFullscreen && !campDialogue.isOpen() && !lootWindow.isOpen() },
            attackDown = { onAttackHold(true) },   // the montante's figure-eight runs while it's held
            attackUp = { ms -> onAttackHold(false); onAttack(ms > 500, ms) },
            attackCancel = { onAttackHold(false) },
            interact = { kind, source, id -> runInteract(kind, source, id) },
            quickSpell = { if (isEngineReady()) getQuickSpell() else "" },
            spellIcon = { skillIcon(it) })
        
        hud.findViewById<Button>(R.id.btn_spell_1).setOnClickListener { onSpellSlotClicked(0) }
        hud.findViewById<Button>(R.id.btn_spell_2).setOnClickListener { onSpellSlotClicked(1) }
        hud.findViewById<Button>(R.id.btn_spell_3).setOnClickListener { onSpellSlotClicked(2) }
        hud.findViewById<Button>(R.id.btn_spell_4).setOnClickListener { onSpellSlotClicked(3) }
        hud.findViewById<Button>(R.id.btn_ult_1).setOnClickListener { onSpellSlotClicked(4) }
        hud.findViewById<Button>(R.id.btn_ult_2).setOnClickListener { onSpellSlotClicked(5) }

        hud.findViewById<Button>(R.id.btn_dodge).setOnClickListener { onDodgeClicked() }
        hud.findViewById<Button>(R.id.btn_roll).setOnClickListener { onRollClicked() }
        // A tap locks on, or takes the next enemy; held, it lets go.
        hud.findViewById<Button>(R.id.btn_switch_target).apply {
            setOnClickListener { onSwitchTargetClicked() }
            setOnLongClickListener { onUnlockTarget(); true }
        }
        // On the touch, not the lift: a perfect parry is all timing. (A potion too: no waiting for the finger.)
        hud.findViewById<Button>(R.id.btn_guard).setOnTouchListener { v, e ->
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> { v.isPressed = true; guardDown = true; onGuard(true) }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> letGoGuard()
            }
            true
        }
        hud.findViewById<Button>(R.id.btn_heal).setOnTouchListener { v, e ->
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> { v.isPressed = true; onHealClicked() }
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> v.isPressed = false
            }
            true
        }

        // The lion head opens its menu: the screens that used to sit in a row by the map.
        // The lion head opens the one menu: the HQ's holo table, with the player's own
        // screens in its dock (setupHQ). (The lion's own menu is no longer shown.)
        // (Before the story has given you the menu, it opens the pause menu: saving and settings are always in reach.)
        hud.findViewById<ImageButton>(R.id.btn_open_hq).setOnClickListener {
            sfx.play("coin")
            switchUI(if (has(HudUnlock.MENU)) UIState.FORTRESS_HQ else UIState.PAUSED)
        }
        fun click(id: Int) = { hud.findViewById<View>(id).performClick(); Unit }
        hqDock = listOf(
            HoloTable.DockItem("character", "Character", R.drawable.lion_icon_character) { switchUI(UIState.HUD); click(R.id.btn_open_character)() },
            HoloTable.DockItem("inventory", "Inventory", R.drawable.lion_icon_inventory) { switchUI(UIState.HUD); click(R.id.btn_open_inventory)() },
            HoloTable.DockItem("skills", "Skills", R.drawable.lion_icon_skills) { switchUI(UIState.HUD); click(R.id.btn_open_skills)() },
            HoloTable.DockItem("forge", "Forge", R.drawable.lion_icon_forge, { has(HudUnlock.FORGE) }) { switchUI(UIState.HUD); click(R.id.btn_open_forge)() },
            HoloTable.DockItem("quests", "Quests", R.drawable.lion_icon_quests) { openJournal(UIState.FORTRESS_HQ) },
            HoloTable.DockItem("settlement", "Settlement", R.drawable.lion_icon_hq, { has(HudUnlock.SETTLEMENT) }) { openTownView() },
            HoloTable.DockItem("portal", "Portal", R.drawable.lion_icon_portal, { btnPortal.visibility == View.VISIBLE }) { switchUI(UIState.HUD); click(R.id.btn_portal)() },
            HoloTable.DockItem("pause", "Game Menu", R.drawable.lion_icon_menu) { switchUI(UIState.HUD); click(R.id.btn_open_pause)() },
            HoloTable.DockItem("debug", "Debug", R.drawable.lion_icon_menu, {
                applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0 }) { switchUI(UIState.HUD); showLiveDebug() },
        )
        lionMenu.setEntries(listOf(
            LionMenu.Entry("character", "CHARACTER", "Stats, attributes", click(R.id.btn_open_character)),
            LionMenu.Entry("inventory", "INVENTORY", "Pack and gear", click(R.id.btn_open_inventory)),
            LionMenu.Entry("skills", "SKILLS", "The skill web", click(R.id.btn_open_skills)),
            LionMenu.Entry("forge", "FORGE", "Smelt, forge, trade", click(R.id.btn_open_forge)),
            LionMenu.Entry("quests", "QUESTS", "The journal", { openJournal(UIState.HUD) }),
            LionMenu.Entry("hq", "HEADQUARTERS", "War table, research", { switchUI(UIState.FORTRESS_HQ) }),
            LionMenu.Entry("town", "TOWN VIEW", "Build and upgrade from above", { openTownView() }) { has(HudUnlock.SETTLEMENT) },
            LionMenu.Entry("portal", "PORTAL", "Back to the fight", click(R.id.btn_portal)) { btnPortal.visibility == View.VISIBLE },
            LionMenu.Entry("pause", "GAME MENU", "Settings, save", click(R.id.btn_open_pause)),
            LionMenu.Entry("debug", "DEBUG", "Live systems test panel", { showLiveDebug() }) {
                applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0 },
        ))
        (hud as? RelativeLayout)?.addView(lionMenu.badgeView, RelativeLayout.LayoutParams((12 * resources.displayMetrics.density).toInt(), (12 * resources.displayMetrics.density).toInt()).apply {
            leftMargin = (58 * resources.displayMetrics.density).toInt(); topMargin = (14 * resources.displayMetrics.density).toInt()
        })
        hud.findViewById<Button>(R.id.btn_quests).setOnClickListener { openJournal(UIState.HUD) }
        hud.findViewById<Button>(R.id.btn_auto_track).setOnClickListener {
            val on = !isAutoTracking()
            if (on && !setAutoTrack(true)) UiKit.toast(this, "No waypoint to follow. Track a quest in the journal.")
            else if (!on) setAutoTrack(false)
            refreshAutoButton()
        }

        hud.findViewById<Button>(R.id.btn_open_inventory).setOnClickListener {
            if (inventoryView.visibility == View.VISIBLE) switchUI(UIState.HUD)
            else {
                updateInventoryUI()
                switchUI(UIState.INVENTORY)
            }
        }

        hud.findViewById<Button>(R.id.btn_open_character).setOnClickListener {
            if (characterView.visibility == View.VISIBLE) switchUI(UIState.HUD)
            else {
                refreshCharacterSheet()
                switchUI(UIState.CHARACTER)
            }
        }

        hud.findViewById<Button>(R.id.btn_open_pause).setOnClickListener {
            switchUI(UIState.PAUSED)
        }

        hud.findViewById<Button>(R.id.btn_open_forge).setOnClickListener {
            if (currentUIState == UIState.FORGE || currentUIState == UIState.FORGE_CRAFT || currentUIState == UIState.SMITHY || currentUIState == UIState.RANK_UP || currentUIState == UIState.COUNTER) switchUI(UIState.HUD)
            else openSmithy()
        }

        hud.findViewById<Button>(R.id.btn_open_skills).setOnClickListener {
            if (skillCategoriesView.visibility == View.VISIBLE) switchUI(UIState.HUD)
            else switchUI(UIState.SKILL_CATEGORIES)
        }

        btnPortal.setOnClickListener {
            onPortalClicked()
            switchUI(UIState.HUD)
        }

        hud.findViewById<Button>(R.id.btn_gauntlet).setOnClickListener {
            onGauntletClicked()
            switchUI(UIState.HUD)
        }

        hud.findViewById<Button>(R.id.btn_choice_friendly).setOnClickListener { onChoiceClicked(0) }
        hud.findViewById<Button>(R.id.btn_choice_aggressive).setOnClickListener { onChoiceClicked(1) }
        hud.findViewById<Button>(R.id.btn_choice_apathetic).setOnClickListener { onChoiceClicked(2) }
        hud.findViewById<Button>(R.id.btn_talk_npc).setOnClickListener { onNPCTalk(2) } 

    }

    // Reports the stick as a unit-circle vector (the engine moves the player
    // per frame from the latest value, so it only needs to hear about
    // changes) and slides the knob under the thumb so it reads as a stick.
    // It follows the one finger that came down on it, by id, until that finger lifts: whatever any other
    // finger does, the stick is still (see HudRoot).
    private fun setupJoystick(zone: View, knob: View) {
        zone.isClickable = true   // a control (HudRoot doesn't pass a finger on it to the camera)
        var thumb = -1
        fun letGo() {
            thumb = -1
            onMove(0f, 0f)
            knob.translationX = 0f
            knob.translationY = 0f
        }
        zone.setOnTouchListener { v, event ->
            val i = event.actionIndex
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> thumb = event.getPointerId(0)
                MotionEvent.ACTION_POINTER_DOWN ->
                    if (thumb < 0 && event.getX(i) >= 0 && event.getY(i) >= 0 && event.getX(i) < v.width && event.getY(i) < v.height)
                        thumb = event.getPointerId(i)
                MotionEvent.ACTION_POINTER_UP -> if (event.getPointerId(i) == thumb) letGo()
                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> letGo()
            }
            val at = if (thumb < 0) -1 else event.findPointerIndex(thumb)
            if (at >= 0) {
                val radius = v.width / 2f
                var dx = (event.getX(at) - radius) / radius
                var dy = (event.getY(at) - v.height / 2f) / radius
                val len = kotlin.math.sqrt(dx * dx + dy * dy)
                if (len > 1f) { dx /= len; dy /= len }
                onMove(dx, dy)
                val knobTravel = radius - knob.width / 2f
                knob.translationX = dx * knobTravel
                knob.translationY = dy * knobTravel
            }
            true
        }
    }

    // The action button's tap on something in reach (Interact::Source: 1 NPC, 2 vein, 3 plot, 4 object).
    private fun runInteract(kind: Int, source: Int, id: Int) {
        when (source) {
            1 -> campDialogue.openNpc(id)
            2 -> mineVein()
            3 -> useNearbyTownPlot()
            4 -> campDialogue.openNpc(200 + id)   // Renderer::kObjectBase: the panel runs it
            5 -> if (openLoot(id)) lootWindow.show()   // what someone left (docs/LOOT.md)
            6 -> gatherHerb(id)   // a herb patch (claude/gathering-brewing.md)
            7 -> showBrew()       // the Den's brewing pot
            8 -> showCauldron()   // Gran's cauldron (the prologue's secret)
        }
    }

    private fun setupAttackButton(btn: Button) {
        btn.setOnTouchListener { _, event ->
            when (event.action) {
                MotionEvent.ACTION_DOWN -> {
                    attackPressStartTime = System.currentTimeMillis()
                    onAttackHold(true)   // the montante's figure-eight runs while it's held
                }
                MotionEvent.ACTION_UP -> {
                    val duration = System.currentTimeMillis() - attackPressStartTime
                    val isHeavy = duration > 500
                    onAttackHold(false)
                    onAttack(isHeavy, duration)
                }
                MotionEvent.ACTION_CANCEL -> onAttackHold(false)
            }
            true
        }
    }

    // A HUD spell button shows its spell's icon in its ring; an empty slot shows
    // a dim engraved star (the screen reader says which slot it is).
    // Slots 0-3 are the skill buttons, 4-5 the ultimates' (Character::kSkillSlots).
    private val slotButtonIds = listOf(R.id.btn_spell_1, R.id.btn_spell_2, R.id.btn_spell_3, R.id.btn_spell_4, R.id.btn_ult_1, R.id.btn_ult_2)
    private fun slotLabel(slot: Int) = if (slot >= 4) "ultimate button ${slot - 3}" else "slot ${slot + 1}"
    private val slotShowing = arrayOfNulls<String>(6)
    private fun showSpellInSlot(button: Button, spell: String?, index: Int) {
        if (slotShowing[index] == (spell ?: "")) return
        slotShowing[index] = spell ?: ""
        val icon = spell?.let { skillIcon(it) }
        val ring = resources.getDrawable(if (index >= 4) R.drawable.circle_button else R.drawable.circle_button_spell, theme)
        if (icon != null) {
            // Ring underneath, the spell's icon inside it.
            button.text = ""
            val inset = (7 * resources.displayMetrics.density).toInt()
            val iconDrawable = androidx.core.graphics.drawable.RoundedBitmapDrawableFactory.create(resources, icon).apply { isCircular = true }
            button.background = android.graphics.drawable.LayerDrawable(arrayOf(ring, iconDrawable)).apply {
                setLayerInset(1, inset, inset, inset, inset)
            }
        } else {
            // No picture: an empty ultimate shows the gold star, an empty skill slot a dim engraved star, and a
            // spell without its own picture the casting hand (never letters standing in for an icon).
            val inset = ((if (index >= 4) 9 else 7) * resources.displayMetrics.density).toInt()
            val mark = when {
                spell == null && index >= 4 -> R.drawable.hud_ultimate
                spell == null -> R.drawable.hud_slot_empty
                else -> R.drawable.act_magic
            }
            button.text = ""
            button.background = android.graphics.drawable.LayerDrawable(arrayOf(ring, resources.getDrawable(mark, theme))).apply {
                setLayerInset(1, inset, inset, inset, inset)
            }
        }
        button.contentDescription = spell ?: if (index >= 4) "Empty ultimate button ${index - 3}" else "Empty skill slot ${index + 1}"
    }

    private fun onSpellSlotClicked(index: Int) {
        val equipped = getEquippedSpells() ?: emptyArray()
        // No slots at all: the collar (the engine says "not yet" / "the collar drinks it").
        if (equipped.getOrNull(index)?.isNotEmpty() == true || equipped.none { it.isNotEmpty() }) {
            onSpellClicked(index)
        } else if (index >= 4) {
            // (beside the stick: a slip of the thumb mustn't open a menu in a fight)
            UiKit.toast(this, "No ultimate here yet. They're the last attack skill of each element and weapon")
        } else {
            // An empty slot means there's nothing new to equip until a skill
            // tree node is actually invested in, so send the player to the
            // tree picker to do that - not Inventory, which only lets you
            // reorder/equip skills you already know.
            switchUI(UIState.SKILL_CATEGORIES)
            UiKit.toast(this, "Invest a skill point to unlock a new ability!")
        }
    }

    private fun toggleFullscreenMap() {
        if (!::minimapView.isInitialized) return
        isMapFullscreen = !isMapFullscreen
        minimapView.full = isMapFullscreen
        minimapView.alpha = if (isMapFullscreen) 1f else 0.92f
        questCompass.visibility = if (isMapFullscreen) View.GONE else View.VISIBLE
        // Full screen, the map covers the HUD's controls (they're later siblings, drawn over it otherwise).
        findViewById<View>(R.id.minimap_container).translationZ = if (isMapFullscreen) 60f * resources.displayMetrics.density else 0f
        val container = findViewById<View>(R.id.minimap_container)
        val params = container.layoutParams as RelativeLayout.LayoutParams
        if (isMapFullscreen) {
            params.width = RelativeLayout.LayoutParams.MATCH_PARENT
            params.height = RelativeLayout.LayoutParams.MATCH_PARENT
            params.setMargins(0, 0, 0, 0)
        } else {
            val density = resources.displayMetrics.density
            params.width = (90 * density).toInt()
            params.height = (90 * density).toInt()
            params.setMargins(0, (16 * density).toInt(), (16 * density).toInt(), 0)
        }
        container.layoutParams = params
    }

    private val heldBanners = ArrayDeque<String>()
    private fun startMapUpdates() {
        mapUpdateHandler.post(object : Runnable {
            override fun run() {
                if (currentUIState == UIState.HUD || currentUIState == UIState.DIALOGUE) minimapView.refresh()
                if (isEngineReady() && currentUIState != UIState.START_SCREEN && currentUIState != UIState.CREATOR) {
                    takeBoardCelebrations()?.forEach { heldBanners.add(it) }
                    // None comes down over a story's fight or what's said after it (the first boss's, a daily task's).
                    if (heldBanners.isNotEmpty() && storyFight().isEmpty() && !campDialogue.isOpen() && !storySceneWaiting())
                        { rewardBanner.add(heldBanners.toTypedArray()); heldBanners.clear() }
                    takeStageResult().takeIf { it.isNotEmpty() }?.let { dungeonScreen.showResult(it) }
                    // Every 10 s in play: the territory map's news (the Broker's moves, reports) on the HUD.
                    if (++territoryPollTick >= 40 && currentUIState == UIState.HUD) {
                        territoryPollTick = 0
                        territoryPoll()?.takeIf { it.isNotEmpty() }?.let { lines ->
                            UiKit.toast(this@MainActivity, lines.joinToString("\n"), true)
                        }
                    }
                    // A defeated leader awaits a verdict (FateSystem.h): asked once back in play.
                    // Not over a scene's lines: the verdict waits until the story panel has closed.
                    if (fateDialog == null && currentUIState == UIState.HUD && !dungeonScreen.resultShowing() &&
                        !campDialogue.isOpen() && !storySceneWaiting())
                        pendingFate().takeIf { it.isNotEmpty() }?.let { showFateDialog(it) }
                    if (takeAutoArrived()) UiKit.toast(this@MainActivity, "You've reached the waypoint")
                    refreshAutoButton()
                }
                mapUpdateHandler.postDelayed(this, 250)
            }
        })
        // The engine's sound effects, drained often so they land on the blow.
        mapUpdateHandler.post(object : Runnable {
            override fun run() {
                for (id in takeSfx() ?: IntArray(0)) sfx.playEngine(id)
                // The world's loops (fires, the header, the chute, insects) while the world shows.
                val inWorld = currentUIState != UIState.START_SCREEN && currentUIState != UIState.CREATOR && isEngineReady()
                if (++loopTick % 3 == 0) sfx.loops(if (inWorld) soundLoops() else null, inWorld)
                if (!inWorld) sfx.loops(FloatArray(7), false)
                // The ambience follows the ground: night on the farm, wind on the steppe.
                sfx.ambient(when {
                    currentUIState == UIState.START_SCREEN || currentUIState == UIState.CREATOR -> null
                    getWorldZone() == 0 -> "amb_night"
                    getWorldZone() >= 0 -> "amb_wind"
                    else -> null
                })
                music.want(musicFor())
                music.tick(0.03f)
                if (isEngineReady()) takeCineCues()?.forEach { cutIn.cue(it) }
                if (slotTick % 4 == 0 && isEngineReady()) refreshHud()
                // The skill buttons follow their slots (a cinematic skill or a spell set from a menu or the engine).
                if (++slotTick % 15 == 0 && currentUIState == UIState.HUD && isEngineReady()) {
                    val equipped = getEquippedSpells() ?: emptyArray()
                    slotButtonIds.forEachIndexed { i, id ->
                        hudView.findViewById<Button>(id)?.let {
                            showSpellInSlot(it, equipped.getOrNull(i)?.takeIf { s -> s.isNotEmpty() }, i)
                            val filled = equipped.getOrNull(i)?.isNotEmpty() == true
                            // An empty button shows only once you can fill it.
                            it.visibility = if (townViewOn) View.GONE   // the town view keeps the fight controls aside
                                else if (filled || (if (i >= 4) unlocked and HudUnlock.ULTIMATE != 0
                                else unlocked and HudUnlock.MAGIC != 0 && unlocked and HudUnlock.MENU != 0)) View.VISIBLE else View.INVISIBLE
                            if (i >= 4) {
                                val ready = filled && slotReady(i)
                                it.alpha = if (ready) 1f else 0.5f   // dim: not charged, the wrong weapon, or empty
                                if (ready != ultLit[i - 4]) { ultLit[i - 4] = ready; lightUltimate(it, ready) }
                            }
                        }
                    }
                }
                if (slotTick % 15 == 0) ultMeter.visibility =
                    if (unlocked != -1 && (unlocked and HudUnlock.ULTIMATE != 0 || (4..5).any { slotShowing[it]?.isNotEmpty() == true })) View.VISIBLE else View.INVISIBLE
                mapUpdateHandler.postDelayed(this, 30)
            }
        })
        // The compass, more often so its needle turns smoothly.
        mapUpdateHandler.post(object : Runnable {
            override fun run() {
                if (currentUIState == UIState.HUD || currentUIState == UIState.DIALOGUE) {
                    val c = getCompass()
                    questCompass.update(c, c?.getOrNull(4) ?: 0f)
                }
                mapUpdateHandler.postDelayed(this, 100)
            }
        })
    }

    // A charged ultimate: its button swells and settles, over a warm light, until it's used.
    private val ultLit = BooleanArray(2)
    private fun lightUltimate(b: Button, on: Boolean) {
        b.animate().cancel()
        b.scaleX = 1f; b.scaleY = 1f
        b.foreground = if (on) UiKit.glow() else null
        if (!on) return
        sfx.play("level_up")
        fun beat(grow: Boolean) {
            if (!ultLit[if (b.id == R.id.btn_ult_1) 0 else 1]) return
            val s = if (grow) 1.14f else 1f
            b.animate().scaleX(s).scaleY(s).setDuration(480).withEndAction { beat(!grow) }.start()
        }
        beat(true)
    }

    // AUTO glows gold while it's running you to the waypoint.
    private var autoShown = false
    private fun refreshAutoButton() {
        if (!::hudView.isInitialized) return
        val on = isAutoTracking()
        if (on == autoShown) return
        autoShown = on
        hudView.findViewById<Button>(R.id.btn_auto_track)?.let { PendingGlow.set(it, on) }
    }

    private fun openDungeons(back: UIState, rift: Boolean = false) {
        dungeonBack = back
        if (rift) dungeonScreen.showRift() else dungeonScreen.show()
        switchUI(UIState.DUNGEONS)
    }

    private fun openJournal(back: UIState) {
        journalReturn = back
        questJournal.show()
        switchUI(UIState.JOURNAL)
    }

    // Device tests launch with `--ez no_save true`: nothing is ever written,
    // so a test character can't replace the player's save.
    // The same goes for a run started from the title screen's TEST MODES.
    private val savesOff
        get() = applicationInfo.flags and android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE != 0 &&
            (intent.getBooleanExtra("no_save", false) || testRun)

    private fun saveGame(quiet: Boolean = false) {
        val data = getSerializedCharacterData()
        if (data.isEmpty()) return   // no character yet: never write an empty save
        if (savesOff) {
            android.util.Log.i("RIFTS", if (quiet) "AUTOSAVE: due (test run, not written)" else "SAVE: pressed (test run, not written)")
            if (!quiet) UiKit.toast(this, "Saving is off (test run)") else showSavedMark()
            return
        }
        SaveSlots.write(this, activeSlot, data, getSaveSummary())
        SaveSlots.writeAccount(this, getAccountData())
        if (quiet) showSavedMark() else UiKit.toast(this, "Game Saved!")
    }

    // Autosave's small "Saved" under the quest line, fading out.
    private fun showSavedMark() {
        val t = hudView.findViewById<TextView>(R.id.text_dialogue) ?: return
        val mark = TextView(this).apply {
            text = "Saved"
            textSize = 10f
            setTextColor(androidx.core.content.ContextCompat.getColor(this@MainActivity, R.color.rifts_gold_light))
            setShadowLayer(3f, 0f, 1f, android.graphics.Color.BLACK)
        }
        val root = hudView as? RelativeLayout ?: return
        val lp = RelativeLayout.LayoutParams(-2, -2)
        val loc = IntArray(2); t.getLocationInWindow(loc)
        val rootLoc = IntArray(2); root.getLocationInWindow(rootLoc)
        lp.leftMargin = loc[0] - rootLoc[0] + (16 * resources.displayMetrics.density).toInt()
        lp.topMargin = loc[1] - rootLoc[1] + t.height + (6 * resources.displayMetrics.density).toInt()
        root.addView(mark, lp)
        mark.animate().alpha(0f).setStartDelay(1200).setDuration(800).withEndAction { root.removeView(mark) }.start()
    }

    // A shop NPC in the world: a trader outside your order.
    fun openShopUI() {
        runOnUiThread { showShop(1) }
    }

    fun openForgeUI() {
        runOnUiThread { openSmithy() }
    }

    // Into the smithy (SmithyScreen): the smelter, the counter and the forge.
    private fun openSmithy() {
        inSmithy = true
        smithy.show()
        switchUI(UIState.SMITHY)
    }

    // Closing the forge or the counter: back to the shopfront if the player
    // came in through it, else out to the game.
    private fun leaveForge() {
        if (inSmithy) openSmithy() else switchUI(UIState.HUD)
    }

    private fun openForgeCraft() {
        forgeScreen.show()
        switchUI(UIState.FORGE_CRAFT)
    }

    private external fun debugTeleport(x: Float, z: Float)
    private external fun debugZone(zone: Int)
    private external fun debugDump()
    private external fun debugForgeKit()
    private external fun debugForgeFate(fate: Int)
    private external fun debugTownKit()
    private external fun debugTownStart()
    private external fun debugTownFound()
    private external fun debugTownFree(on: Boolean)
    private external fun debugTownSpeed(scale: Float)
    private external fun debugCine(on: Boolean)
    private external fun debugRace(race: Int)
    private external fun debugSpend()
    private external fun debugCineSkills()
    private external fun getCinematicFor(node: String): String
    private external fun takeCineCues(): Array<String>?
    private lateinit var cutIn: CutIn
    private var slotTick = 0
    private external fun debugGauntlet()
    private external fun debugAwaken()
    private external fun debugTough(on: Boolean)
    private external fun debugCamZoom(z: Float)
    private external fun debugSaveCheck(slot: Int, data: String)
    private external fun debugGfx(off: Int)
    private external fun debugRenderScale(scale: Float)
    private external fun debugCreatorScale(scale: Float)
    private external fun debugEquip(name: String)
    private external fun setGraphics(shadows: Boolean, fps60: Boolean, lowRes: Boolean)
    private external fun setQuality(q: Int)
    private external fun debugSkip(quest: String)
    private external fun testStart(skip: String, quest: String, place: Int, x: Float, z: Float)
    private external fun testReady(): Boolean
    private external fun campNearbyNpc(): Int
    private external fun interactTarget(): String
    private external fun gatherHerb(patch: Int)
    private external fun openLoot(serial: Int): Boolean
    private external fun lootRows(): Array<String>
    private external fun takeLoot(kind: Int, key: Int)
    private external fun closeLoot()
    private external fun hudUnlocks(): Int
    private external fun tutorialShown(): Int
    private external fun wardShown(): Int
    private external fun isWardSpell(name: String): Boolean
    private external fun blockWard(): String?
    private external fun setBlockWard(name: String)
    private external fun ultShown(): Int
    private external fun magicNote(): String
    private external fun soundLoops(): FloatArray?
    private var loopTick = 0
    private external fun npcInRange(npc: Int): Boolean
    private external fun useWorldObject(id: Int)
    private external fun nearbyVein(): Int
    private external fun mineVein()
    private external fun campDialogue(npc: Int, option: Int): Array<String>
    private external fun storySceneWaiting(): Boolean
    private external fun cinematicState(): FloatArray
    private external fun storyDemoEnded(): Boolean
    private external fun storyPanelClosed()
    private external fun onMove(dx: Float, dy: Float)
    private external fun onLookTouch(action: Int, id: Int, x: Float, y: Float)

    // Debug: a two-finger gesture through the window's views, as real fingers come in (adb's
    // input can't hold two). Finger 0 pushes the stick right, finger 1 drags the open screen.
    private fun debugTwoTouch(mode: String) {
        val stick = hudView?.findViewById<View>(R.id.joystick_zone) ?: return
        val loc = IntArray(2); stick.getLocationInWindow(loc)
        val sx = loc[0] + stick.width / 2f; val sy = loc[1] + stick.height / 2f
        val decor = window.decorView
        val t0 = android.os.SystemClock.uptimeMillis()
        val h = android.os.Handler(mainLooper)
        val useStick = mode != "drag"; val useDrag = mode != "stick"
        fun send(at: Long, action: Int, pts: List<Triple<Int, Float, Float>>) = h.postAtTime({
            val props = pts.map { MotionEvent.PointerProperties().apply { id = it.first; toolType = MotionEvent.TOOL_TYPE_FINGER } }.toTypedArray()
            val coords = pts.map { MotionEvent.PointerCoords().apply { x = it.second; y = it.third; pressure = 1f; size = 0.05f } }.toTypedArray()
            val ev = MotionEvent.obtain(t0, android.os.SystemClock.uptimeMillis(), action, pts.size, props, coords, 0, 0, 1f, 1f, 0, 0,
                android.view.InputDevice.SOURCE_TOUCHSCREEN, 0)
            decor.dispatchTouchEvent(ev); ev.recycle()
        }, t0 + at)
        val a = Triple(0, sx + stick.width * 0.35f, sy)
        var t = 0L
        if (mode == "lift" || mode == "relift") {
            // The thumb lifts first and the camera's finger drags on: the character must stop. "relift"
            // puts the thumb back for a second while that finger still drags, then lifts it again.
            val down1 = MotionEvent.ACTION_POINTER_DOWN or (1 shl MotionEvent.ACTION_POINTER_INDEX_SHIFT)
            fun note(at: Long, what: String) = h.postAtTime({ android.util.Log.i("RIFTS", "TWOTOUCH: $what"); debugDump() }, t0 + at)
            send(t, MotionEvent.ACTION_DOWN, listOf(Triple(0, sx, sy))); t += 50
            send(t, MotionEvent.ACTION_MOVE, listOf(a)); t += 700
            var x = 900f
            send(t, down1, listOf(a, Triple(1, x, 330f))); t += 30
            repeat(10) { x += 12f; send(t, MotionEvent.ACTION_MOVE, listOf(a, Triple(1, x, 330f))); t += 30 }
            send(t, MotionEvent.ACTION_POINTER_UP, listOf(a, Triple(1, x, 330f))); t += 600   // the thumb (index 0) lifts
            note(t, "thumb lifted")
            repeat(30) { x += 6f; send(t, MotionEvent.ACTION_MOVE, listOf(Triple(1, x, 330f))); t += 50 }
            note(t, "camera finger dragged on for 1.5 s")
            if (mode == "relift") {
                // The same id comes back, and Android lists it first.
                val both = { listOf(a, Triple(1, x, 330f)) }
                send(t, MotionEvent.ACTION_POINTER_DOWN, both()); t += 30
                repeat(20) { x += 4f; send(t, MotionEvent.ACTION_MOVE, both()); t += 50 }
                note(t, "thumb back on the wheel for 1 s")
                send(t, MotionEvent.ACTION_POINTER_UP, both()); t += 600
                note(t, "thumb lifted again")
                repeat(20) { x -= 6f; send(t, MotionEvent.ACTION_MOVE, listOf(Triple(1, x, 330f))); t += 50 }
                note(t, "camera finger dragged on for 1 s")
            }
            send(t, MotionEvent.ACTION_UP, listOf(Triple(1, x, 330f)))
            note(t + 500, "all up")
            return
        }
        if (useStick) { send(t, MotionEvent.ACTION_DOWN, listOf(Triple(0, sx, sy))); t += 50; send(t, MotionEvent.ACTION_MOVE, listOf(a)); t += 600 }
        val bx0 = 1000f; val by = 330f
        if (useDrag) {
            val first = if (useStick) listOf(a) else emptyList()
            val idx = first.size
            send(t, if (useStick) MotionEvent.ACTION_POINTER_DOWN or (idx shl MotionEvent.ACTION_POINTER_INDEX_SHIFT) else MotionEvent.ACTION_DOWN,
                first + Triple(1, bx0, by)); t += 30
            var x = bx0
            while (x <= 1450f) { send(t, MotionEvent.ACTION_MOVE, first + Triple(1, x, by)); x += 15f; t += 30 }
            send(t, if (useStick) MotionEvent.ACTION_POINTER_UP or (idx shl MotionEvent.ACTION_POINTER_INDEX_SHIFT) else MotionEvent.ACTION_UP,
                first + Triple(1, x, by)); t += 30
        }
        if (useStick) { t += 800; send(t, MotionEvent.ACTION_UP, listOf(a)) }
    }
    private external fun setCameraView(view: Int)
    private external fun setCameraBob(on: Boolean)
    private external fun onAttack(isHeavy: Boolean, durationMs: Long)
    private external fun onAttackHold(down: Boolean)
    private external fun setGreatswordStyle(style: Int)
    private external fun getGreatswordStyle(): Int
    private external fun getHeldWeaponKind(): Int
    private external fun setFightingStyle(kind: Int, style: Int)
    private external fun getFightingStyle(kind: Int): Int
    private external fun onSpellClicked(index: Int)
    private external fun onDodgeClicked()
    private external fun onSwitchTargetClicked()
    private external fun onUnlockTarget()
    private external fun onGuard(down: Boolean)          // held while the button is
    private external fun onHealClicked()
    private external fun flasksShown(): Int              // left | most << 4 | into a drink << 8 | drunk one before << 12
    private external fun storyFight(): String
    private external fun conditionsShown(): String      // name|seconds left|a second, by ;
    private external fun lastBlow(): String
    private external fun lootGearRanks(): IntArray
    private external fun packFresh(): BooleanArray
    private external fun seenInPack(index: Int)          // -1: all of it
    private external fun critEdgeSmith(): Array<String>
    private external fun critEdgeRows(stone: Int): Array<String>
    private external fun critEdgeAdd(index: Int, stone: Int): String
    private external fun legendKind(name: String): Int
    private external fun onRollClicked()
    private external fun toggleSpellEquip(skillName: String)
    private external fun setQuickSpell(name: String): Boolean
    private external fun getQuickSpell(): String    // what a tap casts now ("" the weapon, or the collar holds it)
    private external fun getQuickChoice(): String   // as picked
    private external fun quickSpellBars(index: Int): Boolean   // the pack item can't be worn beside it
    private external fun setSpellSlot(slot: Int, spellName: String): Boolean
    private external fun setWorldPaused(paused: Boolean)
    private external fun getDamagePopups(): FloatArray?
    private external fun getEquippedSpells(): Array<String>?
    private external fun areSpellSlotsFull(name: String): Boolean   // no slot of its sort left
    private external fun isUltimate(name: String): Boolean
    private external fun slotReady(slot: Int): Boolean
    private external fun onInitializeCharacter(order: Int, gender: Int)
    private external fun creatorBegin()
    private external fun creatorSkipLessons(skip: Boolean)
    private external fun creatorCancel()
    private external fun creatorUpdate(order: Int, kit: Int, gender: Int, skin: Int, hair: Int, eyes: Int,
                                       face: Int, hairStyle: Int, height: Float, build: Float, muscle: Float,
                                       bareBody: Boolean, armed: Boolean)
    private external fun creatorRotate(degrees: Float)
    private external fun creatorCloseUp(closeUp: Boolean)
    private external fun creatorFinish(name: String, origin: Int, attributes: IntArray,
                                       skillNames: Array<String>, skillLevels: IntArray)
    private external fun onPortalClicked()
    private external fun onGauntletClicked()
    private external fun isRankTrialUnlocked(): Boolean
    private external fun onRankTrialClicked()
    private external fun onChoiceClicked(choice: Int)
    private external fun onNPCTalk(index: Int)
    private external fun getGuildName(): String
    private external fun getGuildTitle(): String
    private external fun joinTestGuild()
    private external fun getSerializedCharacterData(): String
    private external fun getSaveSummary(): String
    private external fun loadSerializedCharacterData(data: String)
    private external fun isEngineReady(): Boolean
    private external fun prefetchModels(assets: android.content.res.AssetManager)
    private external fun getAccountData(): String
    private external fun loadAccountData(data: String)
    private external fun debugLive(cmd: String): String
    private external fun getTerritoryRows(): Array<String>?
    private external fun territoryAction(index: Int, action: String, a: Int, b: Int): String
    private external fun territoryPoll(): Array<String>?
    private external fun pendingFate(): String
    private external fun getResearchRows(): Array<String>?
    private external fun researchAction(action: String, id: String, slot: Int): String
    private external fun chooseFate(choice: String): String
    private var fateDialog: android.app.AlertDialog? = null

    // Kill, trial or collar (docs/TERRITORY_BRIEF.md section 7). `pending` is
    // "name|option,option|trial gold|trial hours"; the orders held add a fourth option.
    private fun showFateDialog(pending: String) {
        val f = pending.split("|")
        val name = f.getOrNull(0) ?: return
        val opts = f.getOrNull(1)?.split(",")?.filter { it.isNotEmpty() } ?: return
        val gold = f.getOrNull(2) ?: "?"; val hours = f.getOrNull(3) ?: "?"
        val label = mapOf(
            "kill" to "Kill (feared)",
            "trial" to "Put on trial: $gold gold, $hours h (just)",
            "collar" to "Collar (they work for you; the name goes on the wall)",
            "guard" to "Stand guard (Templar)",
            "release" to "Let them go (Warden)",
            "expose" to "Expose them (Sentinel)")
        setWorldPaused(true)
        fateDialog = android.app.AlertDialog.Builder(this)
            .setTitle("The fate of $name")
            .kitItems(opts.map { label[it] ?: it }.toTypedArray()) { _, which ->
                // A full Collar Room: make a place first (Renderer::chooseFate "room?").
                val room = if (opts[which] == "collar") chooseFate("room?") else ""
                if (room.startsWith("full|")) {
                    window.decorView.post { showCollarRoomFull(room.substringAfter("|").split(",").filter { it.isNotEmpty() }) }
                    return@kitItems
                }
                val r = chooseFate(opts[which])
                UiKit.toast(this, r.substringAfter("|"), true)
            }
            .setCancelable(false)
            .setOnDismissListener { fateDialog = null; setWorldPaused(false) }
            .show()
    }

    // The gem shop, offline placeholder (Renderer::gemShopRows, through debugLive "gemshop" / "gembuy <id>"): dyes for
    // the armour, gold at a poor rate, the season pass and competitions greyed. Rows "id|name|price|state|about".
    // Brewing at the Den's pot (claude/gathering-brewing.md; Renderer::brewRows): herbs held in the title, a row a
    // brew; a tap brews it (or drinks a tonic held).
    private fun showBrew() {
        val all = debugLive("brewrows").split(";")
        val herbs = all.firstOrNull { it.startsWith("@herbs|") }?.removePrefix("@herbs|")?.split(",") ?: emptyList()
        val names = listOf("Sage", "Bloodroot", "Ironbark", "Windwhistle", "Heartglow")
        val held = names.indices.joinToString("  ") { names[it] + " " + (herbs.getOrNull(it) ?: "0") }
        val rows = all.filter { !it.startsWith("@") }.map { it.split("|") }.filter { it.size >= 5 }
        val labels = rows.map { f ->
            val state = f[2].toIntOrNull() ?: 0
            f[1] + "  -  " + when (state) { 2 -> if (f[0].startsWith("drink")) "working" else "done"; 1 -> "need more"; else -> if (f[0].startsWith("drink")) "tap to drink" else "tap to brew" } +
                "\n" + f[4] + "\n" + f[3]
        }
        android.app.AlertDialog.Builder(this)
            .setTitle("The brewing pot  ($held)")
            .kitItems(labels.toTypedArray()) { _, which -> UiKit.toast(this, debugLive("brew " + rows[which][0]), true) }
            .show()
    }

    // Gran's cauldron (the prologue's secret; Renderer::cauldronRows): tick three herbs, then Brew. Three tries.
    private fun showCauldron() {
        val all = debugLive("cauldronrows").split(";")
        val head = all.firstOrNull { it.startsWith("@") }?.removePrefix("@")?.split("|") ?: listOf("0", "0", "0")
        val tries = head.getOrNull(0)?.toIntOrNull() ?: 0
        val done = head.getOrNull(1) == "1"
        if (done || tries <= 0) {
            UiKit.toast(this, if (done) "Gran's cure is brewed. The pot has nothing more to give." else "The old pot is cracked through.", true)
            return
        }
        val rows = all.filter { !it.startsWith("@") }.map { it.split("|") }.filter { it.size >= 3 }
        val labels = rows.map { "${it[1]}  (${it[2]})" }.toTypedArray()
        val picked = BooleanArray(rows.size)
        android.app.AlertDialog.Builder(this)
            .setTitle("An old cauldron: put in three herbs  ($tries ${if (tries == 1) "try" else "tries"} left)")
            .setMultiChoiceItems(labels, picked) { _, which, on -> picked[which] = on }
            .setPositiveButton("Brew") { _, _ ->
                val ks = rows.indices.filter { picked[it] }.joinToString(",") { rows[it][0] }
                UiKit.toast(this, debugLive("cauldron $ks"), true)
            }
            .setNegativeButton("Leave it", null)
            .show()
    }

    private fun showGemShop() {
        val rows = debugLive("gemshop").split(";").map { it.split("|") }.filter { it.size >= 5 }
        val labels = rows.map { f ->
            val state = f[3].toIntOrNull() ?: 0
            f[1] + "  -  " + when (state) { 3 -> "later"; 2 -> "worn"; 1 -> "owned, tap to wear"; else -> if (f[2] == "0") "free" else "${f[2]} gems" } + "\n" + f[4]
        }
        android.app.AlertDialog.Builder(this)
            .setTitle("Gem shop  (gems: ${debugLive("gems?")})")
            .kitItems(labels.toTypedArray()) { _, which -> UiKit.toast(this, debugLive("gembuy " + rows[which][0]), true) }
            .show()
    }

    // The Collar Room is full: free or kill a general of the same kind, then the collar goes on. "Back" leaves the
    // verdict waiting (it is asked again).
    private fun showCollarRoomFull(names: List<String>) {
        val acts = names.flatMap { listOf("free:$it", "kill:$it") } + ""
        val labels = names.flatMap { listOf("Free $it", "Kill $it") } + "Back to the verdict"
        setWorldPaused(true)
        // (A dialog with a list can't also hold a message: the reason goes in a toast.)
        UiKit.toast(this, "Make a place: free a general (they stay if they trust you more than they fear you) or kill one. A bigger Hall holds more.", true)
        android.app.AlertDialog.Builder(this)
            .setTitle("Your Collar Room is full")
            .kitItems(labels.toTypedArray()) { _, which ->
                if (acts[which].isNotEmpty()) {
                    val a = chooseFate(acts[which])
                    val r = chooseFate("collar")
                    UiKit.toast(this, a.substringAfter("|") + " " + r.substringAfter("|"), true)
                }
            }
            .setCancelable(false)
            .setOnDismissListener { setWorldPaused(false) }
            .show()
    }
    private var territoryPollTick = 0

    // The live systems' debug panel (debug builds; docs/TERRITORY_BRIEF.md
    // section 11). Each step of the territory build adds its commands here.
    private fun showLiveDebug() {
        val cmds = listOf("hour" to "Fast-forward 1 hour", "day" to "Fast-forward 1 day", "gold" to "+1000 gold",
            "shards" to "+10 Creation Shards", "dump" to "Dump live systems to logcat",
            "quests" to "Advance unseating quests", "roundtrip" to "Save round trip (no slot written)")
        android.app.AlertDialog.Builder(this)
            .setTitle("Live systems (debug)")
            .kitItems(cmds.map { it.second }.toTypedArray()) { _, which ->
                UiKit.toast(this, debugLive(cmds[which].first))
            }
            .setNegativeButton("Close", null)
            .show()
    }
    private external fun pollAutosave(): Boolean
    private external fun takeSfx(): IntArray?
    private external fun getMusicCue(): Int

    // The music for now (Music.kt): the title on the start screen and in the creator;
    // in the world the engine's cue (Simulation::kMusic*) - a fight, a boss, underground,
    // the Horizon Camp - else the ground's own: the midnight farm, the steppe.
    private fun musicFor(): String? {
        if (currentUIState == UIState.START_SCREEN || currentUIState == UIState.CREATOR) return "title"
        if (!isEngineReady()) return null
        return when (getMusicCue()) {
            1 -> "battle"
            2 -> "boss"
            3 -> "dungeon"
            4 -> "camp"
            else -> when (getWorldZone()) {
                0 -> "night"
                90 -> "dungeon"
                -1 -> null
                else -> "steppe"
            }
        }
    }
    private external fun getWorldZone(): Int
    private external fun getGearRows(): Array<String>?
    private external fun getDerivedStats(): Array<String>?
    private external fun unequipSlot(slot: Int): Boolean
    private external fun onForgeClicked(): Boolean
    private external fun getInventoryItems(): Array<String>?
    private external fun onBuyMapClicked()
    private external fun getFogOfWar(): BooleanArray?
    private external fun getMapEntities(): Array<String>?
    private external fun getMapImage(known: Int): IntArray?
    private external fun getMapFog(): ByteArray?
    private external fun getMapMarkers(): Array<String>?
    private external fun getCompass(): FloatArray?
    private external fun getQuestJournal(): Array<String>?
    private external fun forgeOptions(): Array<String>?
    private external fun forgePreview(technique: Int, blueprint: Int, metal: Int, stone: Int, stones: Int, mask: Int, weight: Int): Array<String>?
    private external fun forgeMake(technique: Int, blueprint: Int, metal: Int, stone: Int, stones: Int, mask: Int, weight: Int, strikes: FloatArray): Array<String>?
    private external fun trackQuest(id: String)
    private external fun getTargetCard(): String
    private external fun getEnemyCards(level: Int, enemyClass: Int): Array<String>?

    // --- Enemy cards ---

    private var enemyCardsReturn = UIState.HUD
    private var targetLevel = 1

    private fun openEnemyCards(level: Int, enemyClass: Int, back: UIState) {
        enemyCardsReturn = back
        enemyCards.show(level, enemyClass)
        switchUI(UIState.ENEMY_CARDS)
    }

    // The end of the Act 1 demo (after the Pens): thanks, and what's next.
    private fun showDemoEnd() {
        android.app.AlertDialog.Builder(this)
            .setTitle("Act 1 complete: The Collar")
            .setMessage("Thank you for playing the Free Ground demo.\n\n" +
                "Hale was sold to the Deep, and every collar in Eden hangs on two chains. " +
                "Act 2, The Deep, is coming.\n\nYou can keep exploring the steppe, or save and finish here.")
            .setPositiveButton("Keep exploring", null)
            .setNegativeButton("Save and quit") { _, _ -> saveGame(); finishAffinity() }
            .setCancelable(false)
            .show()
    }

    // The locked target's card at the top of the screen; tap it for the full cards.
    private var targetShown = false
    private fun setupTargetCard() {
        val box = hudView.findViewById<View>(R.id.enemy_hud_container)
        val name = hudView.findViewById<TextView>(R.id.text_enemy_name)
        val bar = hudView.findViewById<ProgressBar>(R.id.bar_enemy_health)
        val line = hudView.findViewById<TextView>(R.id.text_wave)
        box.setOnClickListener {
            // Against a boss: call the guild (Simulation::callGuild), once a fight; else the enemy cards.
            if (debugLive("guild?") == "1")
                android.app.AlertDialog.Builder(this)
                    .kitItems(arrayOf("Call the guild", "Enemy cards")) { _, which ->
                        if (which == 0) UiKit.toast(this, debugLive("callguild")) else openEnemyCards(targetLevel, 0, UIState.HUD)
                    }.show()
            else openEnemyCards(targetLevel, 0, UIState.HUD)
        }
        mapUpdateHandler.post(object : Runnable {
            override fun run() {
                val f = getTargetCard().split("|")
                targetShown = f.size >= 7   // (your own name gives way in a fight: it sat behind this card)
                box.visibility = if (f.size >= 7 && currentUIState == UIState.HUD) View.VISIBLE else View.GONE
                if (f.size >= 7) {
                    targetLevel = f[1].toIntOrNull() ?: 1
                    name.text = "${f[0]}  Lv ${f[1]}  (${f[3]} HP)"
                    val rank = f.getOrNull(7)?.toIntOrNull() ?: 0   // its rank's colour, as gear's
                    name.setTextColor(if (rank > 0) InventoryScreen.rankColours[rank.coerceIn(0, 6)] else androidx.core.content.ContextCompat.getColor(this@MainActivity, R.color.rifts_gold))
                    bar.progress = f[2].toIntOrNull() ?: 0
                    val locked = f.getOrNull(8) == "1"
                    hudView.findViewById<Button>(R.id.btn_switch_target)?.background?.mutate()?.colorFilter =
                        if (locked) android.graphics.PorterDuffColorFilter(android.graphics.Color.rgb(150, 215, 255), android.graphics.PorterDuff.Mode.MULTIPLY) else null
                    line.text = (if (locked) "Locked on  ·  " else "") + "You hit ${f[4]}, heavy ${f[5]}  ·  It hits ${f[6]}" +
                        (f.getOrNull(9)?.takeIf { it.isNotEmpty() }?.let { "\n$it" } ?: "")   // a boss's line (Simulation::bossHint)
                }
                if (currentUIState == UIState.HUD && storyDemoEnded() && !testRun) showDemoEnd()   // (test runs start past it: taken, not shown)
                if ((currentUIState == UIState.HUD || currentUIState == UIState.FORGE_CRAFT) && pollAutosave()) saveGame(quiet = true)
                mapUpdateHandler.postDelayed(this, 200)
            }
        })
    }
    private external fun getKnownSpells(): Array<String>?
    private external fun getShopItems(kind: Int): Array<String>?
    private external fun buyShopItem(kind: Int, index: Int): Int
    private external fun getShopHeader(kind: Int): String
    private external fun getMinesInfoText(): String
    private external fun getSettlementSummary(plot: Int): String
    private external fun getSettlementTitle(plot: Int): String
    private external fun getSettlementRows(plot: Int): Array<String>?
    private external fun getCollarRoom(): Array<String>?
    private external fun getBuildingCard(plot: Int): Array<String>?
    private external fun travelToSettlement(): String
    private external fun nearbyTownPlotLabel(): String
    private external fun settlementAction(action: Int, arg: Int): Boolean
    private external fun nearbyTownPlot(): Int
    private external fun setTownView(on: Boolean)
    private external fun turnTownView(quarters: Int)
    private external fun townViewAvailable(): Boolean
    private external fun takeTownPick(): Int
    private external fun getMissionsInfoText(): String
    private external fun hireIronMiner()
    private external fun dispatchFirstMission()
    private external fun getPlayerGold(): Int
    private external fun getRankInfoText(): String
    private external fun getSquadInfoText(): String
    private external fun recruitTestSquadMember()
    private external fun getSkillTreeHeaderText(): String
    private external fun getSkillsInfo(): Array<String>?
    private external fun getTreeInfo(treeId: String): Array<String>?
    private external fun investSkillPoint(skillName: String)
    private external fun getAttributePoints(): Int
    private external fun getAttributesInfo(): Array<String>?
    private external fun investAttributePoint(attrName: String)
    private external fun refundAttributePoint(attrName: String): Boolean
    private external fun refundSkillPoint(skillName: String): Boolean
    // The title tree (TitleTree.h): rows for TitleTreeView, and its three moves.
    private external fun getTitleTree(): Array<String>?
    private external fun titleAdd(fam: String, parent: Int, slot: Int, x: Float, y: Float, ang: Float): String
    private external fun titleTrain(circle: Int, slot: Int): String
    private external fun titleUnlearn(circle: Int): String
    private external fun titleWear(circle: Int): String
    private external fun getNameplate(): String
    private external fun commitPoints()
    private external fun revertPoints()
    private external fun draftPoints(): Int
    private external fun spendFreeXp(skillName: String): Boolean
    private external fun getFreeXp(): Int
    private external fun draftCount(name: String): Int
    private external fun getEquipmentSlotsInfo(): Array<String>?
    private external fun getClassSummaryText(): String
    private external fun getForgeMaterialsInfo(): Array<String>?
    private external fun getForgeStonesInfo(): Array<String>?
    private external fun getForgeWeaponInfo(): String
    private external fun craftWeapon(metalIndex: Int, stoneRankIndex: Int, weaponTypeIndex: Int): Boolean
    private external fun upgradeEquippedWeapon(stoneRankIndex: Int): Boolean
    private external fun temperEquippedWeapon(stoneRankIndex: Int, accuracy: Float): String
    private external fun getSmelterRows(): Array<String>?
    private external fun getRankUpWeapons(): Array<String>?
    private external fun getRankUpBars(): Array<String>?
    private external fun getRankUpSmith(): String
    private external fun getSmithPerks(): Array<String>?
    private external fun getDungeonRows(): Array<String>?
    private external fun startRift(level: Int)
    private external fun fuseRiftSalvage(rank: Int): String
    private external fun debugBandBattle()
    private external fun startDungeonStage(dungeon: Int, stage: Int, tier: Int, band: Boolean)
    private external fun leaveDungeon()
    private external fun isInDungeon(): Boolean
    private external fun takeStageResult(): String
    private external fun getBoardRows(): Array<String>?
    private external fun takeBoardCelebrations(): Array<String>?
    private external fun debugBoardNextDay()
    private external fun setAutoTrack(on: Boolean): Boolean
    private external fun isAutoTracking(): Boolean
    private external fun takeAutoArrived(): Boolean
    private external fun getCounterSellRows(): Array<String>?
    private external fun counterSell(kind: Int, id: Int, count: Int): Int
    private external fun getCounterGoods(): Array<String>?
    private external fun counterTrade(offer: String, wantKind: Int, wantId: Int, wantCount: Int, commit: Boolean): String
    private external fun getRankUpInfo(weaponIndex: Int, stoneRankIndex: Int): String
    private external fun temperWeapon(weaponIndex: Int, stoneRankIndex: Int, accuracy: Float): String
    private external fun equipInventoryItem(index: Int): Boolean

    // Slot ints match GameEnums.h's Slot enum order (see Character::getInventoryItemNames).
    private fun categoryForSlot(slotInt: Int): String = when (slotInt) {
        0 -> "HEAD"
        6 -> "TORSO"
        4, 5, 7, 8, 9, 10 -> "ARMS"
        17, 18, 19, 20, 21, 22, 23 -> "LEGS"
        1, 2, 3, 11, 12, 13, 14, 15, 16 -> "JEWELRY"
        else -> "ALL"
    }

    // The inventory and character screens (InventoryScreen, CharacterScreen).
    private fun setupInventoryTabs() {}
    private fun setupCharacterSheet() {}
    private fun updateInventoryUI() = inventoryScreen.show()
    private fun refreshCharacterSheet() = characterScreen.show()

    // Gold and the forge's materials, for the inventory's header.
    private fun inventoryHeader(): String {
        val metals = (getForgeMaterialsInfo() ?: emptyArray()).map { it.split("|") }
            .filter { (it.getOrNull(1)?.toIntOrNull() ?: 0) > 0 }.joinToString("  ·  ") { "${it[0]} ${it[1]}" }
        val stones = (getForgeStonesInfo() ?: emptyArray()).map { it.split("|") }
            .filter { (it.getOrNull(1)?.toIntOrNull() ?: 0) > 0 }.joinToString("  ·  ") { "${it[0]} stone ${it[1]}" }
        return listOf("${getPlayerGold()} gold", metals, stones).filter { it.isNotEmpty() }.joinToString("  ·  ")
    }

    private fun setupForge() {
        val metalSlots = listOf(R.id.metal_slot_0, R.id.metal_slot_1, R.id.metal_slot_2, R.id.metal_slot_3, R.id.metal_slot_4)
        val stoneSlots = listOf(R.id.stone_slot_0, R.id.stone_slot_1, R.id.stone_slot_2, R.id.stone_slot_3)

        metalSlots.forEachIndexed { index, id ->
            forgeView.findViewById<View>(id).setOnClickListener {
                selectedMetalIndex = index
                refreshForge()
            }
        }
        stoneSlots.forEachIndexed { index, id ->
            forgeView.findViewById<View>(id).setOnClickListener {
                selectedStoneIndex = index
                refreshForge()
            }
        }

        val weaponTypeSlots = listOf(R.id.weapon_type_slot_0, R.id.weapon_type_slot_1, R.id.weapon_type_slot_2)
        weaponTypeSlots.forEachIndexed { index, id ->
            forgeView.findViewById<View>(id).setOnClickListener {
                selectedWeaponTypeIndex = index
                refreshForge()
            }
        }

        val tabUpgrade = forgeView.findViewById<Button>(R.id.btn_forge_tab_upgrade)
        val tabCraft = forgeView.findViewById<Button>(R.id.btn_forge_tab_craft)
        tabUpgrade.setOnClickListener { forgeTabIsCraft = false; refreshForge() }
        tabCraft.setOnClickListener { openForgeCraft() }   // crafting lives in the forge screen (ForgeScreen)

        forgeView.findViewById<Button>(R.id.btn_craft).setOnClickListener {
            if (selectedMetalIndex < 0 || selectedStoneIndex < 0 || selectedWeaponTypeIndex < 0) {
                UiKit.toast(this, "Select a metal, a mana stone, and a weapon type first")
            } else if (craftWeapon(selectedMetalIndex, selectedStoneIndex, selectedWeaponTypeIndex)) {
                UiKit.toast(this, "Weapon forged! Check your inventory to equip it.")
                refreshForge()
            } else {
                UiKit.toast(this, "Not enough materials or gold")
            }
        }

        // One rank-up attempt (WeaponTempering.h): "1|message" or "0|message".
        // By hand, the blows on the anvil move the chance (accuracy 0..1);
        // auto (-1) leaves it to Smithing and Luck alone. -2 only asks
        // whether the attempt can be paid for.
        fun attempt(accuracy: Float) {
            val result = temperEquippedWeapon(selectedStoneIndex, accuracy)
            if (result.startsWith("1")) sfx.play("level_up")
            UiKit.toast(this, result.substringAfter("|"), true)
            refreshForge()
        }
        temperAnvil = ForgeAnvilView(this).apply { visibility = View.GONE; isClickable = true; sound = { sfx.play(it) } }
        forgeView.addView(temperAnvil, FrameLayout.LayoutParams(-1, -1))
        forgeView.findViewById<Button>(R.id.btn_upgrade).setOnClickListener {
            if (selectedStoneIndex < 0) {
                UiKit.toast(this, "Select a mana stone first")
            } else {
                val can = temperEquippedWeapon(selectedStoneIndex, -2f)
                if (!can.startsWith("1")) UiKit.toast(this, can.substringAfter("|"))
                else {
                    val done = { blows: FloatArray -> temperAnvil.visibility = View.GONE; attempt(if (blows.isEmpty()) 0f else blows.average().toFloat()) }
                    val spec = ForgeAnvilView.Spec.parse(temperEquippedWeapon(selectedStoneIndex, -3f))
                    if (spec != null) temperAnvil.start("Rank up", spec, done) else temperAnvil.start("Rank up", 3, 1f, 1.7f, done)
                }
            }
        }
        forgeView.findViewById<Button>(R.id.btn_upgrade_auto).setOnClickListener {
            if (selectedStoneIndex < 0) UiKit.toast(this, "Select a mana stone first")
            else attempt(-1f)
        }

        forgeView.findViewById<Button>(R.id.btn_close_forge).setOnClickListener { leaveForge() }

        refreshForge()
    }

    private fun refreshForge() {
        val tabUpgrade = forgeView.findViewById<Button>(R.id.btn_forge_tab_upgrade)
        val tabCraft = forgeView.findViewById<Button>(R.id.btn_forge_tab_craft)
        tabUpgrade.setBackgroundResource(if (!forgeTabIsCraft) R.drawable.tab_active else R.drawable.tab_inactive)
        tabUpgrade.setTextColor(android.graphics.Color.parseColor(if (!forgeTabIsCraft) "#F4DDA0" else "#F5F0E6"))
        tabCraft.setBackgroundResource(if (forgeTabIsCraft) R.drawable.tab_active else R.drawable.tab_inactive)
        tabCraft.setTextColor(android.graphics.Color.parseColor(if (forgeTabIsCraft) "#F4DDA0" else "#F5F0E6"))

        forgeView.findViewById<LinearLayout>(R.id.forge_craft_panel).visibility = if (forgeTabIsCraft) View.VISIBLE else View.GONE
        forgeView.findViewById<LinearLayout>(R.id.forge_upgrade_panel).visibility = if (forgeTabIsCraft) View.GONE else View.VISIBLE

        val metalIds = listOf(
            Triple(R.id.metal_slot_0, R.id.metal_slot_0_label, R.id.metal_slot_0_count),
            Triple(R.id.metal_slot_1, R.id.metal_slot_1_label, R.id.metal_slot_1_count),
            Triple(R.id.metal_slot_2, R.id.metal_slot_2_label, R.id.metal_slot_2_count),
            Triple(R.id.metal_slot_3, R.id.metal_slot_3_label, R.id.metal_slot_3_count),
            Triple(R.id.metal_slot_4, R.id.metal_slot_4_label, R.id.metal_slot_4_count)
        )
        val metalsRaw = getForgeMaterialsInfo() ?: emptyArray()
        metalIds.forEachIndexed { index, (slotId, labelId, countId) ->
            val parts = metalsRaw.getOrElse(index) { "|0" }.split("|")
            forgeView.findViewById<TextView>(labelId).text = parts.getOrElse(0) { "" }
            forgeView.findViewById<TextView>(countId).text = parts.getOrElse(1) { "0" }
            forgeView.findViewById<View>(slotId)
                .setBackgroundResource(if (index == selectedMetalIndex) R.drawable.slot_selected else R.drawable.slot_filled)
        }

        val stoneIds = listOf(
            Triple(R.id.stone_slot_0, R.id.stone_slot_0_label, R.id.stone_slot_0_count),
            Triple(R.id.stone_slot_1, R.id.stone_slot_1_label, R.id.stone_slot_1_count),
            Triple(R.id.stone_slot_2, R.id.stone_slot_2_label, R.id.stone_slot_2_count),
            Triple(R.id.stone_slot_3, R.id.stone_slot_3_label, R.id.stone_slot_3_count)
        )
        val stonesRaw = getForgeStonesInfo() ?: emptyArray()
        stoneIds.forEachIndexed { index, (slotId, labelId, countId) ->
            val parts = stonesRaw.getOrElse(index) { "|0" }.split("|")
            forgeView.findViewById<TextView>(labelId).text = parts.getOrElse(0) { "" }
            forgeView.findViewById<TextView>(countId).text = parts.getOrElse(1) { "0" }
            forgeView.findViewById<View>(slotId)
                .setBackgroundResource(if (index == selectedStoneIndex) R.drawable.slot_selected else R.drawable.slot_filled)
        }

        val weaponTypeSlotIds = listOf(R.id.weapon_type_slot_0, R.id.weapon_type_slot_1, R.id.weapon_type_slot_2)
        weaponTypeSlotIds.forEachIndexed { index, slotId ->
            forgeView.findViewById<View>(slotId)
                .setBackgroundResource(if (index == selectedWeaponTypeIndex) R.drawable.slot_selected else R.drawable.slot_filled)
        }

        val weaponParts = getForgeWeaponInfo().split("|")
        forgeView.findViewById<TextView>(R.id.text_upgrade_weapon_name).text = weaponParts.getOrElse(0) { "" }
        forgeView.findViewById<TextView>(R.id.text_upgrade_weapon_stats).text =
            "Damage ${weaponParts.getOrElse(1) { "0" }}  ·  Defense ${weaponParts.getOrElse(2) { "0" }}" +
                (weaponParts.getOrNull(3)?.let { "\n" + it } ?: "")

        val goldCost = if (forgeTabIsCraft) 100 * (selectedMetalIndex + 1) else (weaponParts.getOrNull(4)?.toIntOrNull() ?: 0)
        forgeView.findViewById<Button>(R.id.btn_craft).text = if (selectedMetalIndex >= 0) "CRAFT WEAPON — ${goldCost}g" else "CRAFT WEAPON"
        forgeView.findViewById<Button>(R.id.btn_upgrade).text = if (goldCost > 0) "STRIKE THE STEEL — ${goldCost}g an attempt" else "STRIKE THE STEEL"
        forgeView.findViewById<Button>(R.id.btn_upgrade_auto).text = if (goldCost > 0) "AUTO RANK UP — ${goldCost}g an attempt" else "AUTO RANK UP"
    }

    fun updateHUD(
        level: Int, order: String, className: String,
        hpPercent: Int, manaPercent: Int, staminaPercent: Int,
        reputation: Int, canPortal: Boolean, questText: String,
        respect: Int, fear: Int, rank: String, title: String, questStatus: Int
    ) {
        runOnUiThread {
            textLevel.text = "LV. $level ($rank)"
            textOrder.text = "Order: $order (Rep: $reputation)"
            textClass.text = "Class: $className"
            textPersonality.text = "Respect: $respect | Fear: $fear"
            barHealth.progress = hpPercent
            barMana.progress = manaPercent
            barStamina.progress = staminaPercent
            btnPortal.visibility = if (canPortal) View.VISIBLE else View.GONE
            
            val equipped = getEquippedSpells() ?: emptyArray()
            
            for ((i, id) in slotButtonIds.withIndex())
                findViewById<Button>(id)?.let { b -> showSpellInSlot(b, equipped.getOrNull(i)?.takeIf { it.isNotEmpty() }, i) }

            val dialogue = findViewById<TextView>(R.id.text_dialogue)
            val prefix = when(questStatus) {
                1 -> "(!) "
                2 -> "(?) "
                else -> ""
            }
            dialogue.text = prefix + questText
        }
    }

    // GameActivity feeds key events (including the back button) into its native
    // input queue rather than the normal Activity callback chain, so plain
    // onBackPressed() is unreliable here - intercepting at dispatch time is the
    // one place we're guaranteed to see it before that happens.
    override fun dispatchKeyEvent(event: android.view.KeyEvent): Boolean {
        if (event.keyCode == android.view.KeyEvent.KEYCODE_BACK && event.action == android.view.KeyEvent.ACTION_UP) {
            settingsScreen?.takeIf { it.isOpen() }?.let { it.hide(); return true }
            if (::lootWindow.isInitialized && lootWindow.isOpen()) { lootWindow.hide(); return true }
            if (::lionMenu.isInitialized && lionMenu.showing()) { lionMenu.hide(); return true }
            if (::collarRoom.isInitialized && collarRoom.isOpen()) { collarRoom.hide(); return true }
            testScreen?.takeIf { it.view.visibility == View.VISIBLE }?.let { it.back(); return true }
            when (currentUIState) {
                UIState.INVENTORY, UIState.CHARACTER, UIState.FORTRESS_HQ, UIState.SETTLEMENT, UIState.SKILLS, UIState.DIALOGUE -> {
                    switchUI(UIState.HUD); return true
                }
                UIState.FORGE, UIState.SHOP -> { leaveForge(); return true }
                UIState.SMITHY -> { if (!smithy.back()) switchUI(UIState.HUD); return true }
                UIState.RANK_UP -> { if (!rankUp.back()) openForgeCraft(); return true }
                UIState.COUNTER -> { if (!counter.back()) switchUI(counterBack); return true }
                UIState.DUNGEONS -> { switchUI(dungeonBack); return true }
                UIState.BOARD -> { switchUI(boardBack); return true }
                UIState.TERRITORY -> { switchUI(modeBack); return true }
                UIState.RESEARCH -> { switchUI(modeBack); return true }
                UIState.SKILL_CATEGORIES -> { switchUI(UIState.HUD); return true }
                UIState.TREE_VIEW -> { switchUI(treeViewReturnState); return true }
                UIState.SUBTREE_PICKER -> { switchUI(UIState.SKILL_CATEGORIES); return true }
                UIState.CREATOR -> { leaveCreator(); return true }
                // Back during play now opens Pause instead of silently exiting
                // the app (which is what used to happen - HUD covers both the
                // BASE and COMBAT native states, so this catches both).
                UIState.HUD -> { switchUI(UIState.PAUSED); return true }
                UIState.PAUSED -> { switchUI(UIState.HUD); return true }
                UIState.ENEMY_CARDS -> { switchUI(enemyCardsReturn); return true }
                UIState.JOURNAL -> { switchUI(journalReturn); return true }
                UIState.FORGE_CRAFT -> { if (!forgeScreen.back()) leaveForge(); return true }
                else -> {} // START_SCREEN: fall through to default (exits the app)
            }
        }
        return super.dispatchKeyEvent(event)
    }

    // Sound stops with the app (SoundPool would keep the ambience looping).
    override fun onPause() {
        super.onPause()
        if (::sfx.isInitialized) sfx.pause()
        if (::music.isInitialized) music.pause()
    }

    override fun onResume() {
        super.onResume()
        if (::sfx.isInitialized) sfx.resume()
        if (::music.isInitialized) music.resume()
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) hideSystemUi()
    }

    private fun hideSystemUi() {
        window.insetsController?.apply {
            hide(WindowInsets.Type.systemBars())
            systemBarsBehavior = WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        }
    }
}
