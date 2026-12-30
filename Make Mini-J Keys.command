#!/bin/bash
# Double-click, once. Makes the two keys that Mini-J's updates are signed with. (docs/UPDATES.md)
# They are made here, on your Mac, and shown to nobody: what is private goes from your clipboard into GitHub's own page.
cd "$(dirname "$0")" || exit 1
D="$HOME/Documents/Mini-J keys"; REPO="https://github.com/wileydavis/sf-000/settings"
clear
if [ -e "$D/stable" ]; then echo "The keys are there already, in Documents / Mini-J keys. They are used again."; else
  mkdir -p "$D" && chmod 700 "$D" || exit 1
  ssh-keygen -q -t ed25519 -N "" -C "Mini-J test builds" -f "$D/test" || exit 1
  ssh-keygen -q -t ed25519 -N "" -C "Mini-J released builds" -f "$D/stable" || exit 1
  printf 'These sign Mini-J updates.\n\nKeep a copy of this folder somewhere safe and private (a USB stick in a drawer).\nWith "stable" anyone could make an update that every Mini-J accepts. Without it you can make none that they accept.\nNever send "test" or "stable" to anyone. "test.pub" and "stable.pub" are public.\n' > "$D/READ ME.txt"
fi
echo; echo "1 of 2   The test key"
echo "  Press Return: it is copied, and GitHub opens. Paste it into the large box, and press Add secret."; read -r
pbcopy < "$D/test"; open "$REPO/secrets/actions/new?name=MINIJ_TEST_KEY"
echo "  (If the name is empty there, it is:  MINIJ_TEST_KEY )"
echo "  Press Return when it is added."; read -r
echo "2 of 2   The key for customers"
echo "  Press Return: it is copied, and GitHub's Environments page opens. There:"
echo "    New environment, named  minij-customers , then Configure"
echo "    tick Required reviewers, choose yourself, and press Save protection rules"
echo "    Add environment secret, named  MINIJ_STABLE_KEY , paste, and press Add secret"; read -r
pbcopy < "$D/stable"; open "$REPO/environments"
echo "  Press Return when it is added."; read -r
printf '' | pbcopy
open "$D"
echo; echo "Last: the folder is open. Give Claude the two files  test.pub  and  stable.pub  (only those two)."
echo "Then copy the folder to a USB stick, and keep that somewhere safe."
