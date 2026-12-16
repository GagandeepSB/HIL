# Rebuild One Bit

The checked-in scene scripts, narration, timing and pinned asset manifest rebuild the 1080p film. The build uses the published benchmark snapshot so the on-screen experiment stays comparable. It replays the RTL and verifies the captured signals before rendering.

Use Linux x86-64 with an NVIDIA GPU that supports OptiX and H.264 NVENC, a working EGL driver, FFmpeg with NVENC, Zig 0.14.1 and Icarus Verilog 13.0. Put zig, iverilog, vvp and ffmpeg on PATH. The original build used Blender 4.5.3. From the repository root, install the pinned Python dependencies with uv.

```sh
uv venv --python 3.11 build/film-render
uv pip sync --python build/film-render/bin/python cinema/render-requirements.txt
uv venv --python 3.12 build/film-voice
uv pip sync --python build/film-voice/bin/python cinema/voice-requirements.txt
build/film-render/bin/python -m cinema --voice-python build/film-voice/bin/python
```

The first build downloads and checks about 510 MB of photographs and voice weights. The digests and credits are in [assets.json](assets.json). To populate the cache from verified local copies with their original filenames, run `python -m cinema.fetch --source /path/to/assets`. To use a local PicoRV32 checkout, pass `--rtl-source /path/to/picorv32` to the build. Specify an empty output directory with `--out` for a new build. The default output is `build/one-bit-rebuild/one-bit.mp4`, beside the generated captions and chapters.

The renderer regenerates the artwork, narration, score and multiplexed video. Chapter times, captions and RTL replay data are checked against the release inputs. GPU rendering, audio synthesis and encoding can produce different media bytes across hosts and versions. The checked-in release remains the reference for the original media.

Run `python -m cinema.capture --check` to reproduce the RTL capture on its own. Run `python -m unittest cinema.test_playlist` to compare the derived timing with the published captions and chapter markers without installing the render dependencies.
