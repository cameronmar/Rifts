# Launches Rifts fresh and walks the start menus by reading the UI tree,
# tapping each button only once it's on screen.
ADB="${ADB:-/c/Users/camer/AppData/Local/Android/Sdk/platform-tools/adb.exe}${ADB_SERIAL:+ -s $ADB_SERIAL}"
$ADB shell am force-stop com.example.rifts
$ADB logcat -c
# no_save: the game autosaves, and a test character must never write over a
# real save (debug builds only honour it).
MSYS_NO_PATHCONV=1 $ADB shell am start -n com.example.rifts/.MainActivity --ez no_save true >/dev/null
tap_text() {   # tap the centre of the first node whose text matches $1
  for i in $(seq 1 40); do
    xml=$($ADB exec-out uiautomator dump /dev/tty 2>/dev/null)
    b=$(echo "$xml" | grep -aoE "text=\"$1\"[^>]*bounds=\"\[[0-9]+,[0-9]+\]\[[0-9]+,[0-9]+\]\"" | head -1 | grep -oE "\[[0-9]+,[0-9]+\]\[[0-9]+,[0-9]+\]")
    if [ -n "$b" ]; then
      nums=$(echo "$b" | grep -oE "[0-9]+" | tr '\n' ' '); set -- $nums
      $ADB shell input tap $(( ($1 + $3) / 2 )) $(( ($2 + $4) / 2 )); return 0
    fi
    sleep 0.5
  done
  echo "start_game: '$1' never appeared" >&2; return 1
}
# Then the character creator; its defaults (a Warden with a random
# name) are fine for tests - set CREATOR_ONLY=1 to stop there.
# PLAY asks for a save slot first: an empty one, else slot 3 and Replace
# (nothing is written on a no_save run).
pick_slot() {
  xml=$($ADB exec-out uiautomator dump /dev/tty 2>/dev/null)
  if echo "$xml" | grep -q "Slot [0-9][^\"]*Empty"; then tap_text "Slot [0-9][^\"]*Empty"
  else tap_text "Slot 3[^\"]*" && sleep 1 && tap_text "(Replace|REPLACE)"; fi
}
tap_text "PLAY" && sleep 2 && pick_slot && sleep 2 && { [ -n "${CREATOR_ONLY:-}" ] && echo "in creator" || { tap_text "(Begin|BEGIN)" && sleep 3 && echo "in game"; }; }
