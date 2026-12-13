# WWHD Auto Zombie Hover

A WUPS/Aroma plugin project for The Legend of Zelda: The Wind Waker HD.

## Current behavior

- Enable or disable the helper in the WUPS configuration menu.
- Hold **L** to repeat **A+B**.
- Release **L** to stop immediately.
- Configure the A+B mash interval from 10 to 1000 ms (default: 100 ms).

Open the WUPS menu with **L + D-pad Down + Minus**. The helper is disabled by default.

## Build

The GitHub Actions workflow builds the plugin and uploads a `.wps` artifact when the build succeeds.

## Notes

This is an experimental input-hook implementation. A successful compile does not prove the input timing works correctly in-game; test it in WWHD before relying on it.
