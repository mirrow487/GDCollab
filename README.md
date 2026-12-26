# GD Collab Inspector

A two-person, read-only editor mod targeting Windows x64, Geometry Dash 2.2091 and [Geode 6.2.0](https://github.com/geode-sdk/geode/releases/tag/v6.2.0). This is a source prototype awaiting a Windows build and in-game testing.

## Install on both PCs

Push the project to GitHub with Actions enabled. Open the **Windows mod** workflow, download the **GDCollab-Windows** artifact from a successful run and unzip it. Put the .geode file in each game's geode/mods directory and restart the game.

For a local build, install the matching Geode SDK, Geode CLI, CMake, Ninja and Visual Studio C++ tools with Clang. Set GEODE_SDK to the SDK directory. From a Developer PowerShell run

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build
```

## Inspect together

1. Share the same editable level copy with your friend before joining. The mod does not transfer levels or synchronize edits.
2. On one PC with Python 3.10 or later, run the following with that PC's actual private LAN or VPN address in place of the example.
   ```
   python relay.py --bind 192.168.1.20
   ```
3. On both PCs open Geode → GD Collab Inspector → Settings. Enter the same relay URL (for example `http://192.168.1.20:8765`) and a private random room code of 8–64 letters, digits, underscores or hyphens. Generate one with `python -c "import secrets; print(secrets.token_urlsafe(18))"`.
4. Open each copy in the editor and click **Collab** at the top. Select one object. Your friend should see its ID, position, rotation, X/Y scale, editor layers, Z layer/order, base and detail color modes and up to six groups. Multiple selections show a count. Both players can inspect at once.
5. Click **Collab** again to stop. Allow six seconds before rejoining so the old slot can expire. Stop the relay with Ctrl+C.

The layout check compares object IDs and positions rounded to tenths at join time. Copies with different colors or trigger settings can still match. If layouts differ, reopen identical copies and reconnect. Polling runs every half second while the editor is active, with one request at a time.

## Privacy and testing

Use a trusted private network. Restrict inbound TCP 8765 to your friend. Do not expose this development server to the public internet. HTTP is unencrypted and anyone with the code and network access can join. The relay receives the code, a random session ID, layout fingerprint and selection text. It stores them in memory and drops expired entries on the next valid request.

Run `python -m unittest -v` for relay tests. In game, check both directions, deselection, multi-selection, mismatched copies, editor exit during a request and reconnection after a relay restart.
