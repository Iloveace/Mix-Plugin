Model binaries are downloaded locally and excluded from Git.

- Keep `htdemucs.onnx` and its matching `htdemucs.json` together for the main
  song separator. The existing files are preserved.
- Download the drum model from the repository root with
  `cmake --build StemHandler/build --target stem-models`.
- Drum source: https://huggingface.co/scragnog/HOT-Step-CPP-SuperSep
  at revision `440487b8300dcd61453cc52ec244a38150b03456`.
- File: `mdx23c_drumsep.onnx`, 437702626 bytes, SHA-256
  `dd94f6605e1ff42b11b6d7232117fb25ae24870613d25d8a6d083e2fd868b01d`.
- Verified graph input: float32 `[1,4,1024,256]`; output:
  `[1,6,4,1024,256]`, predicted spectra ordered kick, snare, toms, hi-hat,
  ride, crash. This differs from the model card's five-stem description.
- Audio convention follows the aufr33/jarredou six-stem MDX23C checkpoint:
  stereo 44100 Hz, FFT 2048, hop 512, periodic Hann, reflected center padding,
  130560 samples per inference window. The Nyquist bin is dropped.

Attribution: MDX23C architecture from KUIELab/ZFTurbo, DrumSep checkpoint by
aufr33 and jarredou, ONNX distribution by scragnog. The publisher states that
conversion/packaging is MIT and original model-weight terms apply separately.
See the model card for attribution and terms. No Python is needed at runtime.
