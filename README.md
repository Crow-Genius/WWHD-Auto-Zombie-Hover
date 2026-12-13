# WWHD Auto Zombie Hover

An Aroma/WUPS plugin project for The Legend of Zelda: The Wind Waker HD.

## Initial implementation

- WUPS configuration menu, opened in Aroma with L + D-Pad Down + Minus.
- Persistent Enable Auto Zombie Hover setting, default OFF.
- Persistent A+B mash delay, default 100 ms, range 10–1000 ms.
- GitHub Actions Docker build that uploads a WPS artifact.

**Status:** This first version establishes the plugin and configuration UI. It does not yet synthesize controller input. The WWHD-specific input hook and exact A/B press-release cycle need verification before automation is connected. The toggle and delay are configuration values at this stage.

## Build-system reference

The Docker toolchain and WUPS Makefile structure are adapted from Crow-Genius/TCPGeckoAroma:
https://github.com/Crow-Genius/TCPGeckoAroma

This is a separate project and does not include TCPGecko code.
