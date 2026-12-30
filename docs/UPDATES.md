# Setting up a Mini-J, and keeping it up to date

Nothing here needs a terminal, except where it says so.

## Out of the box

1. Plug it in. After about a minute it has a Wi-Fi network of its own, **Mini-J** and four letters.
2. Join it with a phone: point the camera at the code on the label, or type the name and password from it. The setup page opens by itself. (If it does not, open **http://10.42.0.1**.)
3. Choose your Wi-Fi and type its password. Mini-J leaves its own network and joins yours; put the phone on yours too, and open **http://minij.local**. Or stay on Mini-J's own network: everything but updates works there.
4. Choose where the sound goes. Done.

If your network cannot be joined, Mini-J's own is back within a minute, and the page says why.

## Wi-Fi

On the page: the module's name at the top, then **Wi-Fi**. Another network, looking again, forgetting one, Mini-J's own network for playing where there is no Wi-Fi, and the country. The music has to be stopped.

| | |
|---|---|
| It has moved house | It looks for the networks it knows for half a minute, then puts up its own. Join that, and choose the new one |
| The router was only off | Nobody on Mini-J's own network: every five minutes, with the music stopped, it looks for the ones it knows |
| The label is lost | With the power off, put the card in a computer: **Mini-J Wi-Fi.txt** has the name and password. Or connect it to the router with a cable and look on the page |
| The network has a sign-in page, or a user name | Mini-J cannot do that. Use its own network, or a phone's hotspot |

A Wi-Fi password goes from the phone to the Mini-J and is kept there for root alone. It is not in any log and never sent back to a page. The page is not encrypted: on Mini-J's own network the Wi-Fi is, with the label's password. Everyone who is on the page can see Mini-J's own network's name and password, so that a friend can be let in.

## Updates, for whoever has one

On the page: the module's name, then **Updates**. With the Wi-Fi on the internet, Mini-J looks four times a day while the music is stopped. A new version is offered there with what is new in it; **Install** takes about a minute. It can also be told to do it by itself, once the music has been stopped for ten minutes. It never looks, fetches or installs while it plays.

Without the internet: the `.minij` file on a USB stick, or sent from the phone with **Send an update file**.

If a new version does not start as it should, the one before is put back by itself within a couple of minutes, with the session as it was. **Go back** does it by hand. The power going at any moment leaves one version or the other whole.

Nothing about the unit or whoever has it is sent. It fetches a public file; GitHub, whose server that is, sees an internet address, as with any page.

What updates cover: Mini-J's own program, its updater and its Wi-Fi part. Not Raspberry Pi OS underneath: that comes with a new card image. The control board's firmware is in every update, but goes to the board only when the release says so (`"board": "install"` in `box/update/release.json`), because the board's last step of writing itself has not yet been tried on a real one.

## Releasing, for the maker

**Once.** On the Mac, double-click **Make Mini-J Keys.command** and do what it says. It makes two keys, helps put the private halves into GitHub, and leaves the public halves to be committed as `box/update/keys/test.pem` and `stable.pem`. Keep a copy of the folder it makes on a USB stick, somewhere safe: whoever has `stable` can make an update every Mini-J accepts, and if it is lost, units already sold can only be updated with a new card.

**Every push to `mini-j`** that changes the program builds it, checks it, and offers it to the units that take test builds. They install it by themselves once the music has been stopped for ten minutes. Such a unit is made by putting an empty file named **Mini-J builder.txt** on its card (any computer opens the card's small partition), or with `./put-on-pi.sh you@minij.local --builder`; or on any unit, `sudo /opt/mini-j/updater/minij-update channel test` and `auto on`.

**To customers.** When a test build has been played and is good:

1. Say what is new in `box/update/release.json` (`notes`; the first part of the version is there too), and push it.
2. Put the test build's number in `box/update/let-out.json`, with `"customers": true`, and push that. GitHub makes a card image with it, then waits. (Claude does 1 and 2 when asked to release a build.)
3. GitHub asks Wiley: **Review deployments, Approve**. Only then is the customers' key used. The same bytes that were tested are signed again and offered.

`rollout` in `release.json` lets it out to a part of the units first (10: one in ten). Anyone who presses **Look for a new version** gets it at once. To stop one that turns out bad, let an earlier build out again: nobody new is offered the bad one. A unit never goes to an older version by itself, so those that have it need a newer build.

**A new unit.** Take `MiniJ_card.img.xz` from the release (to try one before it is released: `"customers": false`, and it is kept with the run on GitHub's Actions page), write it with Raspberry Pi Imager (**Use custom**; no settings), and put it in. At its first start each unit makes up its own network name and password. Join it by cable: the page's Wi-Fi settings show them, with the code, for the label. A unit that gets a new card later can keep its label: write the label's name and password into **Mini-J Wi-Fi.txt** on the card before its first start.

The image has no user that can sign in, and SSH is off.

## How it is made safe

| | |
|---|---|
| Whose it is | Every package and list is signed (Ed25519). A unit takes only what a key already on it has signed. Being able to publish on GitHub is not enough |
| Two keys | A unit that was bought refuses test builds. The customers' key is only in the environment `minij-customers`, which needs Wiley's yes each time |
| What is inside | Checked whole before anything is unpacked; no links, nothing outside its folder; for this machine; newer than what is there |
| Putting in | Beside the old one, then one link is changed. The session is copied first |
| Whether it is well | The new version has to say so within 90 seconds: running, its modules loaded, sound being asked for. Three failed starts, or the 90 seconds, and the old one is back. That version is not offered again |
| The instrument itself | runs as an ordinary user. It can only leave a wish; `minij-update` and `minij-net` decide |

| Part | Where |
|---|---|
| Updates, on the unit | `box/update/minij-update` |
| Wi-Fi, on the unit | `box/update/minij-net` |
| Making and signing packages | `box/update/pack.py` |
| Their checks | `python3 box/update/test.py` |
| The workflows | `.github/workflows/mini-j-pi.yml` (build, test units), `mini-j-let-out.yml` (card image, customers) |
| The card image | `box/pi/make-image.sh` |
| On the unit | `/opt/mini-j/versions/N`, `current`, `previous`; `/etc/mini-j`; `/var/lib/mini-j/update/log.txt` |
