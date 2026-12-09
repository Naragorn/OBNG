# A comment for the Modern Engine Fixes page (for Nadi to post)

Measured 2026-12-09, Modern Engine Fixes 29, see `knowledge/cell-change-hitches.md` ("88.9 s is a wait for the save
game lock"). Linux under Proton; Windows not measured.

> Hi, thanks for Modern Engine Fixes. I found a stutter that comes from its log and wanted to pass it on.
>
> While I play, version 29 writes lines like this to Modern Engine Fixes.log:
>
> leaving AVCollection save count unclamped because no tracked range exists owner=18F45FEC
>
> There are about 17 of them in 90 seconds of travelling, also for "MiddleHighProcess FormID list" and "Actor
> relationship/disposition second list". After each line the plugin calls FlushFileBuffers, so the file is written
> through to the disk every time. Here that takes 5 to 7 ms a line, and several lines come in a row.
>
> The lines are written from the game's save code while the game holds its save game lock
> (TESSaveLoadGame's critical section, 0x00B33B80 in 1.2.0.416). When the main thread unloads a cell at the same
> moment, it waits for that lock in TESSaveLoadGame::UnloadForm. I measured 15 to 20 ms of waiting in one frame,
> which is a visible hitch at 90 Hz in VR. A stack sample of the thread that holds the lock shows it in
> NtFlushBuffersFile, called from Modern Engine Fixes.dll+0x121D, in 12 of 12 samples.
>
> Two things would fix it:
> 1. Do not flush after every line. The data is safe from a game crash once it is written; a flush only helps
>    against a power cut.
> 2. Write that message once for each owner, or not at all in normal play. It seems to say only that nothing was
>    changed.
>
> Measured on Linux with Proton, where a flush is slow. I have not measured Windows, but a flush goes to the disk
> there too. Happy to send the samples or test a build.
