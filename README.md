# Clean 1.0 (VST3)

Plugin VST3 hecho con JUCE para Windows y macOS (probado en FL Studio).

## Controles
- **Compression**: compresor con auto‑makeup.
- **Saturation**: saturación; la curva depende del modo.
- **Fresh**: realce de agudos (shelf a 8 kHz, hasta +9 dB).
- **Soft / Medium / Hard**: cambia ratio, tiempos del compresor y curva de saturación.
- **Botón escondido** (esquina inferior derecha, el "grip"): activa/desactiva todos los efectos. Cuando está desactivado, la interfaz se atenúa para que se note el estado.

## Compilar en tu GitHub
1. Crea un repo vacío en tu cuenta (p. ej. `clean-vst3`).
2. En esta carpeta:
   ```
   git init
   git add .
   git commit -m "Clean 1.0"
   git branch -M main
   git remote add origin https://github.com/TU_USUARIO/clean-vst3.git
   git push -u origin main
   ```
3. En la pestaña **Actions** se ejecuta "Build Clean 1.0". Al terminar, descarga los artefactos `Clean-1.0-Windows-VST3` y `Clean-1.0-macOS-VST3`.

## Instalar
- **Windows**: copia `Clean 1.0.vst3` a `C:\Program Files\Common Files\VST3\`.
- **macOS**: copia a `/Library/Audio/Plug-Ins/VST3/`. Al no estar firmado, ejecuta antes: `xattr -cr "Clean 1.0.vst3"`.
- En FL Studio: *Options > Manage plugins > Find installed plugins*.

## Compilar en local
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```
Cambia `TuNombre` y `Tunm` en `CMakeLists.txt` por tu nombre/código.
