# GD Collab Inspector

Experimental two-player live editing for Windows x64, Geometry Dash 2.2091 and Geode 6.2.0. Work on duplicates with a trusted friend. Remote replacements and deletions clear undo and redo history.

## Install on both PCs

Sign in to GitHub. Open the **Windows mod** workflow, download the **GDCollab-Windows** artifact from a successful run and unzip it. Put the .geode file in each game's geode/mods directory and restart the game.

For a local build, install the matching Geode SDK, Geode CLI, CMake, Ninja and Visual Studio C++ tools with Clang. Set GEODE_SDK to the SDK directory. From a Developer PowerShell run

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build
```

## Edit together with Globed

1. Both players install Globed 2.3 or newer and GDCollab 0.5.0. Restart Geometry Dash. Older GDCollab versions cannot pair with this build.
2. Either player can host. The host creates a private Globed room, invites the guest using Globed and opens an editable level. The guest stays in the room menu.
3. In the editor the room owner clicks **Collab → Host Level**. The guest clicks **Join Level** next to **Leave Room** and confirms. These controls authorize this session without changing persistent settings.
4. When the request appears, the host clicks **Collab**, checks the guest account ID and clicks **Share**. The mod creates a separate local **Backup** level before sending the current editor snapshot, including unsaved objects.
5. The guest stays in Globed while the green progress bar advances. Click **Join Level** again to cancel. When complete the mod opens a new local **Collab** level in the editor. Wait for **Friend** on both screens before editing. Try placing one block first.
6. The host saves the main level with normal editor controls. The guest can save their own local level or use **Collab → Save a Copy** for an additional copy. Verify that both players see the same changes before saving. Use **Collab** to disconnect.

### Transfer limits

The transfer includes editor settings, objects and song and sound IDs. Music and sound files are not included. Changes to global settings or songs after joining stay local. Each transfer has a five-minute timeout, a 1 MiB compressed limit, a 16 MiB uncompressed limit and a 200,000-object limit. Transfers use requested 4 KiB chunks and validate the completed snapshot before opening. Use only trusted rooms and review the guest ID. A backup is a separate local level, subject to the game's normal save behavior. Keep an external backup for important work.

If both players already have identical copies, enable **Use Globed rooms** and **Allow live edits on trusted copies** in the mod settings. Open the copies and click **Collab** in both editors. The owner chooses **Same Copy**. Only this fallback and the private Python relay require matching starting copies.

The mod sends targeted [Globed central server events](https://github.com/GlobedGD/globed2/blob/v2.3.1/docs/server-events.md) for level transfers, pairing, cursor positions, selection details and edits. The initial handshake includes a layout fingerprint. The guest trusts the current room owner. A lost acknowledgment triggers a retry and duplicate frames are ignored. Use only with people you trust. The mod checks local room state and the sender ID. The server does not validate level contents. No external relay setup is needed in this mode.

Globed frames are capped at 12 KiB. Large pastes can stop sync. If the request times out, check the room, level size and mod versions. Changing owner or leaving the room stops syncing. Global settings, color channel definitions and song changes stay local.

## Optional private relay

Turn off **Use Globed rooms** on both computers to use the Python relay instead.


1. Both players need version 0.5.0 and identical editable copies. Duplicate the level first. Keep an untouched backup.
2. One player runs the updated relay.py with Python 3.10+ on a private LAN or VPN. Substitute the host’s actual private address.

   ```
   python relay.py --bind 192.168.1.20
   ```

3. In Geode → GD Collab Inspector → Settings, enable live edits and enter the same URL (e.g. http://192.168.1.20:8765) and a private room code on both PCs. Generate one with `python -c "import secrets; print(secrets.token_urlsafe(18))"`. Codes allow 8–64 letters, digits, underscores or hyphens.
4. Open the copies in the editor and click Collab. Wait for Friend on both screens. Place, move, rotate, scale or delete objects in separate areas. Object records include group assignments, color channel references and trigger parameters. Global settings, channel definitions and song changes stay local. A cyan marker shows the last reported cursor. Select one object to share its properties.
5. Deselect objects when prompted. If both players edit the same object concurrently, sync stops. Keep both copies and reconcile manually. On a network error stop editing, compare copies and rejoin with identical copies and a fresh code.
6. Before leaving, stop editing and verify both screens agree after several polls. Each player saves locally using the normal editor controls. Collab toggles off. Stop the relay with Ctrl+C. Use a fresh room code each session.

## Limits and trust

This build has no in-game verification yet. Start with a small disposable level. Each active poll scans all objects and can cause lag on large levels. Sync pauses during playtesting. Avoid long pauses and playtesting while connected. Sessions time out after 30 seconds of inactivity. In relay mode, object records are limited to 16 KiB and requests and queued edits to 256 KiB each.

For the Python relay, use a trusted private network and restrict inbound TCP 8765 to your friend. Never expose this development server to the public internet. HTTP is unencrypted. Anyone with access and the code can submit game data to the editor. The relay holds the code, session IDs, baseline fingerprint, cursors, selection text and unacknowledged object records in memory. Expired rooms are removed on subsequent requests. The relay is not a backup.

Run `python -m unittest -v` for protocol tests. In game check simultaneous placement, transforms, group and trigger changes, deletion, conflicts, disconnects and save/reopen on two disposable copies.
