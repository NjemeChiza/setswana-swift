# Setswana Whisper Large v3 Turbo for the Samsung Galaxy S26 Ultra NPU

[Release assets](https://github.com/NjemeChiza/setswana-swift/releases) · [File manifest](../s26-manifest.json) · [Device benchmarks](../EVALUATION.md#phone-replay) · [Model catalogue](../MODELS.md)

**What this is.** A device-specific speech recognition pack for Setswana Swift. It turns 16 kHz mono speech into source-language tokens and alignment data. A compatible Android host must turn those outputs into captions. The pack alone cannot run as an Android application or load through Hugging Face Transformers.

**Who built what.** [DSFSI](https://huggingface.co/dsfsi-anv/whisper-large-v3-turbo-anv-tsn) fine-tuned [OpenAI Whisper Large v3 Turbo](https://huggingface.co/openai/whisper-large-v3-turbo) on South African Next Voices speech. Setswana Swift adapted that recognizer for Qualcomm QNN, tested compiler configurations, and integrated the selected encoder and cached decoder into the phone caption pipeline. This conversion did not train a new checkpoint. The upstream card lists MIT terms. See the [Whisper notice](../third-party/WHISPER-LICENSE.txt).

## Compatibility

| Requirement | Tested configuration |
| --- | --- |
| Handset | Samsung Galaxy S26 Ultra, SM-S948B |
| Hardware | Qualcomm SM8850, Hexagon HTP v81 |
| Graph compiler | Qualcomm AI Runtime 2.51.0.260929 |
| Host | Setswana Swift for Android 2.0.20–2.0.22 with the Large worker and compatible QNN libraries |
| Runtime checks | Android API 31 or later, matching chip, no low-memory warning and at least 2,200 MiB available at load |
| Input | Signed 16-bit mono PCM at 16 kHz, up to 30 seconds per model window |

The app, Qualcomm SDK, vendor runtime libraries and English translator are separate dependencies. A chip name alone does not guarantee compatibility. For other devices or further training, start from the upstream checkpoint.

## Download and verify

Choose **setswana-swift-s26-npu-v1.zip** from Releases. GitHub’s automatic source archives contain the documentation and code only.

- Archive length in bytes — 1,022,418,305
- SHA-256 — `2ca5e3442cabd6271f13ecc66ae1d2b72f2ee756bac4bef3649d330d89f5908c`

From the repository root, run the following with Python 3.8 or newer, replacing the final argument with your download path.

```sh
python verify_s26.py setswana-swift-s26-npu-v1.zip
```

The verifier reads the ZIP without extracting it. It checks the entire archive and the six individual runtime files against the repository manifest.

## Using the pack with an existing Swift installation

1. Extract the verified archive. Keep the six runtime files together in `large-dsfsi-30s-v1`.
2. Close Swift. Copy that folder into the app's external files directory. On a standard primary Android profile, the resulting path is `/sdcard/Android/data/org.setswana.meeting.swift/files/large-dsfsi-30s-v1/`. If a pack is already present, preserve it before replacing files.
3. Reopen Swift, open **Recording models** and select **Whisper Large v3 Turbo**. If the option is missing, check the chip, folder nesting and file lengths. Swift checks the six hashes at load.
4. Try a short recording you have permission to use. Inspect the source caption before judging the English translation. Translation runs separately on the CPU.

## How the optimization works

The [reference implementation](../s26/README.md) includes the C++ inference worker, feature extraction, Java windowing and token alignment. It documents the host protocol and compiler settings.

Swift detects speech and passes audio to a separate native process. The frontend prepares a 30-second model input. The NPU runs the encoder once per window and reuses cached attention state as the decoder predicts tokens. The decoder stops at the end token or its 199-call limit. Swift aligns tokens to speech and removes overlap between adjacent captions.

| File | Function |
| --- | --- |
| enc38.bin | Compiled QNN encoder context |
| dec38.bin | Compiled QNN decoder context |
| frontend.bin | Audio feature extraction constants |
| alignment.bin | Token and alignment data used by the host |
| languages.i32 | Language token candidates |
| bridge.txt | Quantization parameters for transferring encoder outputs to the decoder |

## What was measured

On one 525-second Botswana address replayed at normal speed, Swift 2.0.21 made 214 edits in 1,378 verified words (15.53% WER). On 48 development recordings using saved-audio timing it made 320 edits in 1,802 words (17.76%). The two tests use different audio and timing. The [complete comparison](../EVALUATION.md#phone-replay) includes the earlier build.

Speech boundaries can lose words, and the model can repeat phrases or change numbers. Review critical passages against audio. These tests do not establish microphone performance, battery endurance, or accuracy across Botswana dialects and naturally mixed meetings.
