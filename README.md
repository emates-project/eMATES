# eMATES

eMATES is a simulation and analysis toolkit for integrated energy and mobility systems.

eMATES is based on the ADVENTURE_Mates / AdvMates codebase. Some executable
names, source paths, and documents may still use `ADVENTURE_Mates`, `AdvMates`,
or `advmates` for compatibility.

## Build

Calculation-only build without AutoGL / GUI dependencies:

```bash
cmake -S . -B build -DPLATFORM=novis -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

Main executable:

```bash
./build/solver/advmates-calc
```

## License

The original eMATES source code developed by the eMATES project is released
under the MIT License. See `LICENSE`.

This repository also contains third-party or derived components, including
ADVENTURE_Mates / AdvMates and AutoGL / ADVENTURE_Auto. These components are
not licensed under the MIT License. See `NOTICE` and `THIRD_PARTY_LICENSES.md`.
