# News in the main menu

OBNG shows every player a text of ours once, in a message box over the main menu, for example that OBNG for another game is
out. It needs no new release: the text is the file `news.txt` at the top of the branch `main` on GitHub. Players have this
from OBNG 0.1.6 on; older versions ask for nothing.

## To say something

1. Write `news.txt` on `main`, in English and plain ASCII, and push it:

   ```
   OBNG news 1
   OBNG for Viblivion is out!

   You can find it on Nexus Mods or GitHub.
   ```

2. The first line is `OBNG news` and a number, 1 for the first news and **one more for each new one**. A player who has
   closed news 1 sees nothing until there is a news 2, so a corrected typo keeps the number, a new text never does.
3. Everything after it is the box's text, at most 600 characters; a longer one is cut. A character outside ASCII becomes a
   question mark, so write `'` and `-` instead of the typographic ones.
4. Look at it before pushing: `[Updates] PretendNews=<file>` in `OBNG.ini` reads a file beside `Oblivion.exe` instead of
   GitHub (`tools/hand-scripts/obng-news.txt` in the harness).

To stop it, empty the file or delete it. Whoever installs OBNG while it stands there sees it once too. Everyone who plays
gets this box, so keep it for the few things worth it. Whoever can push to `main` can write into it.

## What the player gets

- One box a start, over the main menu alone. OK closes the news for good; `OBNG-news-seen.txt` beside `Oblivion.exe` keeps
  the number.
- With an update out as well, the update comes first and the news at the next start.
- `CheckForUpdates=0` under `[Updates]` turns off both. No network, no file or a file without the first line: nothing.

The rules are in `plugin/src/NewsLogic.h`, the box in `plugin/src/UpdateNotice.cpp`.

## A release of something else in this repository

The update notice asks for this repository's **latest** release. Another product's release here must not be marked as the
latest: a tag like `v1.0.0` would tell every player that OBNG 1.0.0 is out, and one that is no x.y.z version would hide real
updates. A repository of its own avoids that.
