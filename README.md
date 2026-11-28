# Audio 2 MIDI

Plugin **VST3** (y app **Standalone**) hecho con JUCE que convierte un archivo de audio en un archivo **MIDI** para abrirlo en tu DAW y asignarle cualquier instrumento virtual.

> **Estado: MVP (fase 1).** La interfaz, el hilo de análisis y la exportación MIDI ya funcionan. El análisis todavía es un *placeholder* que devuelve un acorde de Do mayor (C4–E4–G4). En la fase 2 se integra el modelo **Basic Pitch** (ONNX) para la transcripción polifónica real.

## Instalar (Windows)

1. Ve a **Releases → latest** del repo y descarga `Audio2Midi-Setup-Windows.exe`.
2. Ábrelo y sigue el asistente. Instala la app con un acceso directo en el escritorio y el plugin VST3 en `C:\Program Files\Common Files\VST3\`.
3. ¿Sin instalar nada? Descarga `Audio2Midi-Portable-Windows.zip`, descomprímelo y abre `Audio 2 MIDI.exe`.
4. Si Windows muestra "Windows protegió su PC", pulsa *Más información → Ejecutar de todas formas* (el instalador no está firmado).

## Cómo se usa

1. Abre la app **Audio 2 MIDI** (el .exe), o cárgala como efecto en una pista de tu DAW.
2. **Arrastra un audio** (WAV, AIFF, MP3, FLAC u OGG) sobre la zona punteada, o haz clic en ella para buscar el archivo.
3. Cuando aparezca *Listo*, puedes:
   - **Arrastrar MIDI al DAW**: arrastra el botón azul a una pista MIDI o al Piano Roll.
   - **Guardar .mid...**: guarda el archivo donde quieras y luego impórtalo en el DAW (Archivo → Importar, o arrástralo desde el explorador).
4. En el DAW, pon un instrumento (piano, sintetizador, etc.) en la pista MIDI para que suene.

El MIDI se escribe a 120 BPM y 960 PPQ, en el canal 1, con el nombre del archivo de audio.

## Cómo funciona por dentro

| Archivo | Función |
|---|---|
| `source/PluginProcessor.*` | Deja pasar el audio sin tocarlo en `processBlock`, lanza el análisis en un hilo aparte y guarda el estado. |
| `source/AudioAnalysisThread.*` | `juce::Thread` que lee el archivo con `AudioFormatManager`, lo pasa a mono, lo remuestrea a **22050 Hz** (filtro anti-aliasing Butterworth de 8º orden + interpolador sinc) y escribe el `.mid` en la carpeta temporal del sistema (`Audio2Midi/`). |
| `source/AudioToMidiAnalyzer.*` | `analyzeAudioToMidi()` (placeholder, aquí irá Basic Pitch) y la exportación a `juce::MidiFile`. |
| `source/PluginEditor.*` | Zona para soltar el audio (`FileDragAndDropTarget`), botón de arrastre externo (`performExternalDragDropOfFiles`) y botón de guardar. |
| `packaging/installer.iss` | Instalador de Windows (Inno Setup) que genera el CI. |
| `tests/` | Tests Catch2: configuración MIDI, soporte MP3, remuestreo, exportación MIDI y análisis de principio a fin en el hilo secundario. |

## Compilar

Requisitos: CMake ≥ 3.25 y un compilador C++17 (Visual Studio 2022 o Xcode). JUCE 9.0.6 y Catch2 se descargan solos con `FetchContent`.

```bash
# Windows
cmake -B build -A x64
cmake --build build --config Release --target Audio2Midi_VST3 Audio2Midi_Standalone

# macOS (universal)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target Audio2Midi_VST3 Audio2Midi_Standalone

# Tests
cmake -B build -DA2M_BUILD_TESTS=ON
cmake --build build --config Release --target Tests
ctest --test-dir build -C Release --output-on-failure
```

Los binarios quedan en `build/Audio2Midi_artefacts/Release/`.

GitHub Actions compila en Windows y macOS, ejecuta los tests y **pluginval** (nivel 10), y publica en la release `latest` el instalador `Audio2Midi-Setup-Windows.exe` y el `.zip` de macOS.

## Notas sobre DAWs

- **Ableton Live** no recibe salida MIDI de un efecto de audio VST3; usa el botón de arrastre o el de guardar. Funciona igual en cualquier DAW.
- Reaper y Cubase sí admiten salida MIDI desde efectos VST3. El plugin ya la declara (`NEEDS_MIDI_OUTPUT TRUE`) para fases futuras, aunque de momento no emite MIDI en tiempo real.

## Licencia

JUCE se usa bajo su licencia (AGPLv3 o comercial); revisa sus condiciones antes de distribuir el plugin.
