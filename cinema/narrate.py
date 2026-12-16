"""Render the two original voices and align clips to the released timeline."""
from pathlib import Path

from kokoro_onnx import Kokoro
import numpy as np
import soundfile

from cinema import playlist


def main():
    model = Kokoro("kokoro-v1.0.onnx", "voices-v1.0.bin")
    texts, timing = playlist.parse(), playlist.voices()
    for scene in playlist.ORDER:
        narration = texts[scene][2]
        if not narration:
            continue
        voice = "af_heart" if scene >= 40 else "am_michael"
        samples, rate = model.create(narration, voice=voice, speed=1.02, lang="en-us")
        expected = timing[scene]
        if rate != expected["rate"] or not len(samples):
            raise ValueError(f"Unexpected audio for scene {scene}")
        count = expected["samples"]
        if abs(len(samples)-count) > rate // 2:
            raise ValueError(f"Narration timing drift in scene {scene}; check voice dependencies")
        samples = np.pad(samples[:count], (0, max(0, count - len(samples))))
        soundfile.write(Path(f"voice{scene}.wav"), samples, rate, subtype="PCM_16")


if __name__ == "__main__":
    main()
