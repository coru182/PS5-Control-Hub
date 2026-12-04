PS5 Control Hub v{VERSION}  (antes / formerly PS5 KBM Bridge)
==========================
https://github.com/coru182/PS5-Control-Hub  ·  GPL-3.0-or-later
Built on Ghostcontrol by StonedModder (srbraboo). See CREDITS.md in the repo.

ESPAÑOL
-------
Teclado y mouse, mandos de Xbox y volantes en una PS5 con jailbreak, también en juegos que no
los soportan. Requisitos: PS5 con jailbreak (probado en 11.60 con elfldr + kstuff +
ShadowMountPlus) y tus dispositivos por USB.

1. Instalación con ícono: copiá la carpeta homebrew/PPSA51258 a /data/homebrew/PPSA51258
   por FTP (ps5upload u otro). Reiniciá, cargá tus payloads y abrí el ícono
   "PS5 Control Hub". Sin ShadowMountPlus: mandá ps5-control-hub-v{TAG}.elf a elfldr (puerto 9021).
2. Apagá tu DualSense (botón PS > Accesorios > tu control > Apagar): mientras está prendido,
   el juego le hace caso a él y no al mando virtual.
3. Mové el mouse y tocá una tecla, o apretá un botón del mando o del volante: aparece el
   DualSense virtual. Ajustes: F11 en la PS5 o http://IP-DE-LA-PS5:8099 desde el celular o la PC.
4. Arranque automático (solo etaHEN): copiá etaHEN/payloads/* a /data/etaHEN/payloads/.

¿Venís de PS5 KBM Bridge? Copiá la carpeta del ícono encima de la vieja (podés borrar
ps5-kbm-bridge.elf de /data/homebrew/PPSA51258). Tus ajustes de /data/ps5-kbm se copian solos a
/data/ps5-control-hub la primera vez. Con etaHEN, borrá ps5-kbm-bridge.elf y
ps5-kbm-bridge.elf.auto_start de /data/etaHEN/payloads/ y copiá los nuevos.

¿Primera vez en esta consola, o algo no anda? Probá el ELF de diagnóstico:
ps5-control-hub-diag-v{TAG}.elf a elfldr. No crea el mando virtual y se cierra solo a los
5 minutos. El log queda en /data/ghostpad/gc_status.log.

Teclas: Windows = botón PS · F6 pausa (DualSense real) · F7 modo stick (GTA VI) · F8 activar a mano ·
F9 mouse cursor/cámara · F10 medir zona muerta · F11 ajustes · F12 detener (con "F12 prende y apaga
teclado y mouse": F12 = sí/no, Shift+F12 = detener).

ENGLISH
-------
Keyboard and mouse, Xbox controllers and racing wheels on a jailbroken PS5, even in games that
don't support them. Requirements: jailbroken PS5 (tested on 11.60 with elfldr + kstuff +
ShadowMountPlus) and your devices on USB.

1. Install with the icon: copy the homebrew/PPSA51258 folder to /data/homebrew/PPSA51258
   over FTP (ps5upload or similar). Reboot, load your payloads and open the
   "PS5 Control Hub" icon. Without ShadowMountPlus: send ps5-control-hub-v{TAG}.elf to elfldr (port 9021).
2. Turn your DualSense off (PS button > Accessories > your controller > Turn Off): while it's on,
   the game listens to it and not to the virtual controller.
3. Move the mouse and press a key, or press a button on the controller or wheel: the virtual
   DualSense appears. Settings: F11 on the PS5 or http://PS5-IP:8099 from your phone or PC.
4. Automatic start (etaHEN only): copy etaHEN/payloads/* to /data/etaHEN/payloads/.

Coming from PS5 KBM Bridge? Copy the icon folder over the old one (you can delete
ps5-kbm-bridge.elf from /data/homebrew/PPSA51258). Your settings in /data/ps5-kbm are copied to
/data/ps5-control-hub on the first start. With etaHEN, delete ps5-kbm-bridge.elf and
ps5-kbm-bridge.elf.auto_start from /data/etaHEN/payloads/ and copy the new ones.

First time on this console, or something not working? Try the diagnostics ELF:
ps5-control-hub-diag-v{TAG}.elf to elfldr. It never creates the virtual controller and exits
after 5 minutes. The log is /data/ghostpad/gc_status.log.

Keys: Windows = PS button · F6 pause (real DualSense) · F7 stick mode (GTA VI) · F8 start by hand ·
F9 mouse cursor/camera · F10 measure dead zone · F11 settings · F12 stop (with "F12 turns keyboard
& mouse on and off": F12 = on/off, Shift+F12 = stop).

Experimental. Offline play only: some online games ban keyboard/mouse adapters.
