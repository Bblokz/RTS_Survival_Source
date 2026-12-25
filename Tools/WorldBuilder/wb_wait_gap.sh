# Sourced by the test scripts before they start a game. While another session replaces a file that this worktree shares with the
# main project, its marker file exists; a game started then would hold the file open. Waits at most 30 minutes.
GAP=${WB_GAP:-D:/UE5Projects/RTS_Survival/Saved/Warsaw/main/gap/open.txt}
GAP_WAITED=0
while [ -f "$GAP" ] && [ "$GAP_WAITED" -lt 1800 ]; do
  [ "$GAP_WAITED" -eq 0 ] && echo "waiting for $GAP" >&2
  sleep 10; GAP_WAITED=$((GAP_WAITED + 10))
done
