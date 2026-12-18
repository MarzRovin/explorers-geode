# Explorers (Geode)

A Geometry Dash Geode mod targeting **GD 2.2081** and **Geode 5.11.2**.

The goal is to present MathisCreator's online level **Explorers** (level ID `104138684`) as a main-level-style experience while retaining the original online level identity.

## Current status

This repository now contains the initial Geode project scaffold:

- CMake project and Geode metadata
- C++ mod entry point
- GitHub Actions iOS cross-build workflow

**The mod is not playable yet.** The current C++ entry point only logs that the mod loaded. The level registration, native online download/cache path, level-info integration, and menu artwork are still being implemented.

## Planned behavior

- Fetch the real online level by ID `104138684` using Geometry Dash's native level-download flow.
- Keep a durable copy in this mod's own save directory.
- Present it through the game's normal level-info UI, without a comments section.
- Use the original online level identity and share progress only where the game's save model safely supports it.
- Add a custom purple/blue menu presentation, separate from the gameplay background.
- Include accurate music attribution in a Credits view.

## Important technical boundaries

A local mod can save local completion data, but it cannot independently grant stars on RobTop's servers. Server-side credit must come from the game's legitimate online completion flow. Progress sharing and the native info-screen integration need in-game testing before they can be promised.

The project deliberately does not bundle a `.gdlvl` copy of Explorers; it is intended to retrieve the online level by its ID.

## Build

Requires CMake 3.21+, a C++20 toolchain, and Geode SDK 5.11.2 with `GEODE_SDK` pointing to the SDK directory.

```sh
cmake -B build
cmake --build build --config RelWithDebInfo
```

The GitHub Actions workflow currently attempts an iOS cross-build and uploads a `.geode` artifact if successful.

## Target

- Level: [Explorers](https://www.gdladder.com/level/104138684) (ID `104138684`)
- Creator: MathisCreator
- Geometry Dash: 2.2081
- Geode: 5.11.2
