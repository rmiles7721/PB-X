# PB-X in Docker

The image runs the Linux version of PB-X. Your board (the folder with
CONFIG.PRO, menus, messages, files) stays outside, mounted at `/pb`.

```
docker build -t pbx .

docker run -d --name pbx --restart unless-stopped \
  -v /srv/PB:/pb -p 23:2323 -p 513:2513 -p 22:5022 pbx
```

* Use a **copy** of a board, not one that another PB-X is running.
* The right-hand port numbers are the ones in that board's `DATA\PBX.INI`;
  change them there or here so they match. Ports under 1024 can't be used
  *inside* the container (PB-X doesn't run as root).
* The folder must be writable by user 1000: `chown -R 1000 /srv/PB`.
* Rlogin callers reach PB-X from Docker's own address (`172.17.0.1` as a rule), so a
  `TrustedHosts` of `127.0.0.1` isn't enough there. With `--network host` addresses
  stay as they are.
* The clock is UTC; add `-e TZ=America/New_York` for yours.
* `pbxd` finds the board as `C:\PB`, so paths under `C:\PB` in the settings
  work. Other drives (`D:\FILES`) need their own mount and a change of path.

```
docker exec -it pbx pbxcfg -D/pb         the settings
docker logs pbx                          pbxd's messages
docker stop pbx                          ends calls and stops
docker run --rm -v /srv/PB:/pb pbx pbxmail users      any other PB-X program
```

What doesn't work in it: DOS doors (they need the Windows programs PB-X starts),
Windows doors, `.DLL` add-ons (the Linux ones are in `/opt/pbx/ADDONS`; copy the
ones you use to the board's `ADDONS`), and anything in batch files. Python doors,
JavaScript, PEX files, `pbxz` and rlogin doors work. File names: upper and lower
case don't matter to PB-X, but they do to scripts.

ClamAV: run `clamav/clamav` on the same Docker network and set `[Uploads] ClamAV =
clamav:3310`.
