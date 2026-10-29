# Launches Rifts fresh and walks the start menus by reading the UI tree,
# tapping each button only once it's on screen.
ADB="${ADB:-/c/Users/camer/AppData/Local/Android/Sdk/platform-tools/adb.exe}${ADB_SERIAL:+ -s $ADB_SERIAL}"
$ADB shell am force-stop com.example.rifts
$ADB logcat -c
$ADB shell monkey -p com.example.rifts -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1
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
# PLAY opens the character creator; its defaults (a Warden with a random
# name) are fine for tests - set CREATOR_ONLY=1 to stop there.
tap_text "PLAY" && sleep 2 && { [ -n "${CREATOR_ONLY:-}" ] && echo "in creator" || { tap_text "(Begin|BEGIN)" && sleep 3 && echo "in game"; }; }
