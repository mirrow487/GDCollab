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

1. Both players install Globed 2.3 or newer and GDCollab 0.4.0. Restart Geometry Dash. Older GDCollab versions cannot pair with this build.
2. Join the same private Globed room. Click **Collab** beside **Leave Room**. The owner chooses **Host** and the other player chooses **Join**. This authorizes live editing for the next editor opening without changing the persistent mod settings.
3. The first guest recognized as a Geometry Dash friend pairs automatically. Otherwise the host clicks **Collab** again to check the guest account ID and accept or decline. Only pair with someone you trust.
4. Wait for **Paired** on both PCs. Within three minutes, both open identical editable copies. The mod connects automatically. Open them within 90 seconds of each other. Do not click the editor Collab button while connecting, as this disconnects.
5. Wait for **Friend** on both screens. Place one object and confirm it appears on the other PC. Try moving and deleting it. Deselect when prompted. Work in separate areas and keep edits small.
6. Before saving, verify the changes on both screens. Each player saves locally. Click **Collab** in the editor to disconnect. If sync stops, compare copies and reconcile any differences before reconnecting.

If the Globed button is missing, enable **Use Globed rooms** and **Allow live edits on trusted copies** in the mod settings. Open identical copies and click **Collab** inside both editors. Guests who are not recognized friends require host confirmation.

The mod sends targeted [Globed central server events](https://github.com/GlobedGD/globed2/blob/v2.3.1/docs/server-events.md) for pairing, cursor positions, selection details and edits. The initial handshake includes a layout fingerprint. The guest trusts the current room owner. A lost acknowledgment triggers a retry and duplicate frames are ignored. Use only with people you trust. The mod checks local room state and the sender ID. The server does not validate level contents. No external relay setup is needed in this mode.

Globed frames are capped at 12 KiB. Large pastes can stop sync. If the request times out, check both players have identical copies, the correct room and compatible mod versions. Changing owner or leaving the room stops syncing. Global settings, color channel definitions and song changes stay local.

## Optional private relay

Turn off **Use Globed rooms** on both computers to use the Python relay instead.


1. Both players need version 0.4.0 and identical editable copies. Duplicate the level first. Keep an untouched backup.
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
