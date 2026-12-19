SLOPARENA - Windows build
========================

PLAY
  Double-click deadair.exe. Keep all files of this folder together.
  Windows may show a SmartScreen warning because the game is not signed:
  click "More info" -> "Run anyway".

PLAY WITH A FRIEND (Linux or Windows - they can play together)
  Everyone needs the same version: 1.3.0 cannot join 1.2.0 or older games.
  Joining:  MULTIPLAYER -> JOIN BY ADDRESS -> type the host IP, e.g. 203.0.113.7:27960
  Hosting:  MULTIPLAYER -> HOST A SERVER -> START BROADCAST
            Allow deadair_server.exe through Windows Firewall when asked.
            For internet play forward UDP port 27960 on your router to this PC.
  Same home network: MULTIPLAYER -> SERVER BROWSER finds the game automatically.

DEDICATED SERVER
  run_server.bat (edit config\server.cfg first if you like). Type "help" in its window.

CONTROLS
  Mouse look, WASD move, Space jump (hold to bunny-hop), Left Ctrl crouch,
  Mouse1 fire, Mouse2 aim / scope, 1-5, Q or wheel weapons, Tab scores, T chat, Esc menu,
  F11 fullscreen, F12 screenshot.

FILES
  Settings, screenshots and logs: %APPDATA%\deadair

Source code: https://github.com/karimon1/sloparena
