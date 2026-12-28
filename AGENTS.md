# Back on Stage

This repository contains the current public implementation. Keep the README
focused on players; put build and maintenance instructions in CONTRIBUTING.md.
The public script package must contain original project code only.

Never launch the game/launcher, attach to a live game, automate Windows or game
input, alter devices/drivers, or run live tests. Only the user does live testing.
Standalone tests may load our own DLL and the installed SDL2, never GHWTDE.dll.
Publish only when the user authorizes it. Preserve stock files, saves, bindings and other
mods. Ordinary reconnection/discovery must not persist controller settings.

Use C: for builds and scratch. Keep extracted proprietary game material outside
the repository/release. Keep planned, built, installed and user-gameplay-verified
status separate. Tests must exercise production code for concrete risks.

Subagent implementation and independent review are authorized as part of the
user-requested reviewed implementation plan. Keep edits within assigned files.

Write plainly: explain purpose before details. Temporary cleanup is optional;
never work around a rejected deletion. Do not delete user or rollback data.
