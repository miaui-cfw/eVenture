eVenture Studio for Linux
=========================

Run ./eventure-studio (optionally with a book: ./eventure-studio "My Book.cyoa").

It needs SDL2 and SDL2_image, which most distributions have installed or one command away:
  Debian / Ubuntu:  sudo apt install libsdl2-2.0-0 libsdl2-image-2.0-0
  Fedora:           sudo dnf install SDL2 SDL2_image
  Arch:             sudo pacman -S sdl2 sdl2_image

File dialogs use zenity (GNOME and most desktops) or kdialog (KDE).
The fonts built into the program are under the SIL Open Font License (the OFL files here).
